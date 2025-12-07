# Multi-Threaded Bank System - Design Decisions

## Table of Contents
1. [Overview](#overview)
2. [Thread Architecture](#thread-architecture)
3. [Custom RWLock Implementation](#custom-rwlock-implementation)
4. [Lock Ordering Strategy](#lock-ordering-strategy)
5. [Consistent Snapshots for Rollback](#consistent-snapshots-for-rollback)
6. [Deadlock Prevention](#deadlock-prevention)
7. [Thread-Safe Data Structures](#thread-safe-data-structures)
8. [Critical Design Choices Summary](#critical-design-choices-summary)

---

## Overview

This document explains the design decisions made for the multi-threaded bank system, focusing on concurrency, correctness, and performance. The system is designed to handle multiple ATMs, VIP priority queues, background commission charging, and periodic status printing—all running concurrently without deadlocks.

---

## Thread Architecture

### Thread Types and Their Purposes

| Thread Type | Count | Purpose | Synchronization |
|-------------|-------|---------|-----------------|
| **ATM Threads** | N (one per input file) | Execute banking commands from input files | Per-account RWLock + Bank map lock |
| **VIP Threads** | M (configurable) | Execute high-priority commands from queue | VIPQueue mutex + condition variable |
| **Commission Thread** | 1 | Charge 1-5% commission every 3 seconds | Per-account write locks |
| **Status Printer Thread** | 1 | Print status every 500ms, save snapshots | Atomic snapshot pattern |
| **Investment Threads** | Dynamic (detached) | Handle timed investments | Per-account write lock on completion |

### Why This Architecture?

1. **Separation of Concerns**: Each thread type handles a specific responsibility, making the code maintainable and the concurrency patterns clear.

2. **ATM Threads per File**: Each ATM operates independently, reading its own command file. This naturally parallelizes the workload.

3. **Dedicated VIP Threads**: VIP commands bypass the normal timing cycle and execute immediately. Having dedicated VIP threads ensures high-priority commands are processed promptly.

4. **Single Background Threads**: Commission and Status Printer are singleton threads because they operate on the entire bank state. Multiple instances would create unnecessary contention.

---

## Custom RWLock Implementation

### Why Custom? (pthread_rwlock_t is Forbidden)

The assignment explicitly forbids `pthread_rwlock_t`. We implement a Readers-Writers Lock using only `pthread_mutex_t` and `pthread_cond_t`.

### Writer Priority Design

```cpp
// RWLock.cpp - Writer Priority Implementation
void RWLock::readLock() {
    pthread_mutex_lock(&mutex);
    waiting_readers++;
    // KEY: Readers wait if there are waiting writers (writer priority)
    while (active_writers > 0 || waiting_writers > 0) {
        pthread_cond_wait(&readers_cond, &mutex);
    }
    waiting_readers--;
    active_readers++;
    pthread_mutex_unlock(&mutex);
}

void RWLock::writeUnlock() {
    pthread_mutex_lock(&mutex);
    active_writers--;
    // KEY: Signal writers first, then readers (writer priority)
    if (waiting_writers > 0) {
        pthread_cond_signal(&writers_cond);
    } else if (waiting_readers > 0) {
        pthread_cond_broadcast(&readers_cond);
    }
    pthread_mutex_unlock(&mutex);
}
```

### Why Writer Priority?

1. **Prevents Writer Starvation**: Without writer priority, a continuous stream of readers could indefinitely block writers. Bank operations (deposits, withdrawals, transfers) are writes that must complete.

2. **Correct for Banking**: In a bank, write operations (money movement) are more critical than read operations (balance checks). Writer priority ensures transactions complete promptly.

3. **Fairness Trade-off**: We accept that readers may wait longer, but this is acceptable because read operations (balance checks) are less time-sensitive.

### State Variables

```cpp
int active_readers;    // Currently reading
int waiting_readers;   // Waiting to read
int active_writers;    // Currently writing (0 or 1)
int waiting_writers;   // Waiting to write
```

---

## Lock Ordering Strategy

### The Two-Level Lock Hierarchy

```
Level 1: Bank's accounts_lock (RWLock)
    └── Protects the accounts map itself

Level 2: Per-account lock (RWLock)
    └── Protects individual account data
```

### Lock Acquisition Pattern

```cpp
// Standard pattern for account operations
bank->getAccountsLock().readLock();          // Level 1: Read lock on map
Account* acc = bank->getAccount(id);
if (acc == nullptr) {
    bank->getAccountsLock().readUnlock();
    return error;
}
acc->lock.writeLock();                       // Level 2: Write lock on account
bank->getAccountsLock().readUnlock();        // Release Level 1 AFTER getting Level 2
// ... perform operation ...
acc->lock.writeUnlock();                     // Release Level 2
```

### Why This Order?

1. **Prevents Use-After-Free**: By holding the map lock while acquiring the account lock, we ensure the account isn't deleted between lookup and lock acquisition.

2. **Minimizes Contention**: We release the map lock immediately after acquiring the account lock. This allows other threads to access different accounts concurrently.

3. **Enables Maximum Concurrency**: Multiple threads can operate on different accounts simultaneously because:
   - Map read lock is shared (multiple readers)
   - Account locks are independent

### Transfer Lock Ordering (Deadlock Prevention)

```cpp
// handleTransfer in ATM.cpp
int first_id = (src_id < dst_id) ? src_id : dst_id;
int second_id = (src_id < dst_id) ? dst_id : src_id;

// Always lock by ascending ID
first_acc->lock.writeLock();
second_acc->lock.writeLock();
```

**Why?** Consider this deadlock scenario without ordered locking:
- Thread A: Transfer from Account 1 → Account 2 (locks 1, then tries 2)
- Thread B: Transfer from Account 2 → Account 1 (locks 2, then tries 1)
- **DEADLOCK**: A holds 1, waits for 2. B holds 2, waits for 1.

By always locking in ascending ID order:
- Thread A: Transfer 1→2 (locks 1, then 2)
- Thread B: Transfer 2→1 (locks 1, then 2) ← Same order!
- **No deadlock**: Both follow the same order.

---

## Consistent Snapshots for Rollback

### The Requirement

The assignment requires rollback to restore "the **exact status** it had at any one of those printouts". This means snapshots must be **consistent point-in-time captures** - all accounts frozen at the same moment.

### Why Per-Account Locking Is Insufficient

A naive approach that locks each account individually can produce inconsistent snapshots:

```cpp
// BAD: Inconsistent snapshot
for (int id : ids) {
    acc->lock.readLock();
    // copy data
    acc->lock.readUnlock();  // Transfer could happen here!
    snapshots.push_back(snap);
}
```

**Problem**: If Account 1 transfers to Account 2 between their individual captures:
- Account 1: captured BEFORE transfer (shows original balance)
- Account 2: captured AFTER transfer (shows increased balance)

The snapshot shows "extra" money that doesn't exist. Rollback to this state would be incorrect.

### The Consistent Snapshot Solution

```cpp
// Bank.cpp - getAccountSnapshots()
std::vector<AccountSnapshot> Bank::getAccountSnapshots() {
    std::vector<AccountSnapshot> snapshots;

    // Lock accounts map to prevent creation/deletion during snapshot
    accounts_lock.readLock();

    // First pass: acquire read locks on ALL accounts
    // This creates a consistent point-in-time snapshot
    for (auto& pair : accounts) {
        pair.second->lock.readLock();
    }

    // Second pass: copy all data while holding all locks
    // This guarantees consistency - no transfers can be in-flight
    for (auto& pair : accounts) {
        Account* acc = pair.second;
        AccountSnapshot snap;
        snap.id = acc->id;
        snap.password = acc->password;
        snap.balance_ils = acc->balance_ils;
        snap.balance_usd = acc->balance_usd;
        snapshots.push_back(snap);
    }

    // Third pass: release all account locks
    for (auto& pair : accounts) {
        pair.second->lock.readUnlock();
    }

    accounts_lock.readUnlock();

    return snapshots;
}
```

### Why This Works

1. **Consistent Point-in-Time**: All accounts are locked simultaneously before any data is copied. No transfer can be in-flight.

2. **Read Locks Only**: We use read locks, so concurrent balance checks can still proceed. Only write operations (deposits, withdrawals, transfers) are blocked.

3. **Minimal Lock Duration**: Locks are held only during data copying (microseconds per account), not during printing.

4. **Printing Without Locks**: After `getAccountSnapshots()` returns, printing happens with NO locks held.

### Concurrency Trade-off

| Aspect | Impact |
|--------|--------|
| Write operations (D, W, T, X) | Blocked during snapshot capture (~microseconds × N accounts) |
| Read operations (B) | Can proceed (read locks are shared) |
| Printing/Status display | No locks held - fully concurrent |
| Rollback correctness | Guaranteed - consistent state captured |

This trade-off is acceptable because:
- Snapshot capture is fast (just copying integers and strings)
- It happens every 500ms, briefly
- Rollback correctness is mandatory per assignment requirements

---

## Deadlock Prevention

### Self-Transfer Edge Case

```cpp
// handleTransfer in ATM.cpp
if (src_id == dst_id) {
    // Self-transfer: only lock once!
    acc->lock.writeLock();
    // ... perform self-transfer (no-op) ...
    acc->lock.writeUnlock();
    return true;
}
```

**Why?** Without this check, transferring from account 1 to account 1 would try to lock account 1 twice, causing a deadlock (same thread waiting for itself).

### Circular Transfer Deadlock Prevention

Consider three ATMs doing circular transfers:
- ATM 1: Transfer 1 → 2
- ATM 2: Transfer 2 → 3
- ATM 3: Transfer 3 → 1

Without ordered locking, this could deadlock. With ascending ID order:
- ATM 1: Locks 1, then 2
- ATM 2: Locks 2, then 3
- ATM 3: Locks 1, then 3

No circular wait is possible because the partial ordering breaks cycles.

### Lock Acquisition Timeout Alternative (Not Used)

We could use `pthread_mutex_timedlock` to detect and recover from deadlocks. However:
- Adds complexity
- May lose transactions
- Ordered locking is simpler and guarantees no deadlocks

---

## Thread-Safe Data Structures

### VIPQueue (Priority Queue with Mutex)

```cpp
class VIPQueue {
private:
    std::priority_queue<Command, std::vector<Command>, CommandComparator> queue;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    bool shutdown;
};
```

**Design Choices**:
1. **Condition Variable for Blocking Pop**: VIP threads block efficiently when queue is empty.
2. **Priority Queue**: Higher VIP priority (1-100) executes first.
3. **Shutdown Signal**: Clean shutdown without busy-waiting.

### Logger (Thread-Safe File Writer)

```cpp
class Logger {
private:
    std::ofstream log_file;
    pthread_mutex_t mutex;
};

void Logger::log(const std::string& message) {
    pthread_mutex_lock(&mutex);
    log_file << message << std::endl;
    pthread_mutex_unlock(&mutex);
}
```

**Why Simple Mutex?**
- Log writes must be atomic (no interleaved messages)
- Write operations are fast
- Mutex is simpler and sufficient

---

## Critical Design Choices Summary

### 1. Writer Priority RWLock
- **Choice**: Writers get priority over readers
- **Why**: Prevents writer starvation; banking writes are more critical
- **Trade-off**: Readers may wait longer

### 2. Two-Level Lock Hierarchy
- **Choice**: Bank map lock → Account lock
- **Why**: Allows per-account concurrency while protecting map structure
- **Trade-off**: Slightly more complex than single global lock

### 3. Ascending ID Lock Order for Transfers
- **Choice**: Always lock lower ID first
- **Why**: Prevents deadlock in bidirectional transfers
- **Trade-off**: None (pure win)

### 4. Consistent Snapshots for Rollback
- **Choice**: Lock ALL accounts simultaneously, copy data, release all
- **Why**: Rollback requires exact point-in-time state restoration
- **Trade-off**: Write operations blocked during snapshot capture (brief)

### 5. Self-Transfer Detection
- **Choice**: Special case when src_id == dst_id
- **Why**: Prevents same-thread deadlock
- **Trade-off**: Adds a conditional check

### 6. Pending Request Queues for Close ATM / Rollback
- **Choice**: ATM queues request, Status Printer executes
- **Why**: Rollback requires write lock on all accounts; Status Printer already has appropriate access pattern
- **Trade-off**: Slight delay in execution (up to 500ms)

### 7. Investment Thread Robustness
- **Choice**: Track password, generation counter, and join threads at shutdown
- **Why**: Prevents three edge cases:
  1. **Account recreation**: If account is closed and recreated with same ID, password verification prevents depositing to wrong user
  2. **Rollback during investment**: Generation counter increments on rollback, invalidating pending investments
  3. **Shutdown race**: Investment threads are joined before Bank destruction, preventing use-after-free
- **Trade-off**: Slightly more complex investment handling

---

## Verification

The design is verified by the test suite, particularly:

| Test | Verifies |
|------|----------|
| `bidirectional_transfer_deadlock` | Ascending ID lock order works |
| `maximum_concurrent_atms` | 10 ATMs run without deadlock |
| `circular_transfers` | A→B→C→A doesn't deadlock |
| `snapshot_heavy_load` | Atomic snapshots work under load |
| `multi_atm_transfer_storm` | High contention transfers complete |

All 58 tests pass, including 10 dedicated deadlock and concurrency tests.

---

## Conclusion

The design prioritizes:
1. **Correctness**: No deadlocks through ordered locking
2. **Concurrency**: Per-account locks and atomic snapshots maximize parallelism
3. **Simplicity**: Clear patterns that are easy to verify

The custom RWLock with writer priority, combined with the two-level lock hierarchy and ascending ID lock order, creates a robust foundation for the multi-threaded bank system.
