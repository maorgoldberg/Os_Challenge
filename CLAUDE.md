# CLAUDE.md - Multi-Threaded Bank Implementation Guide

## ⚠️ TOP CRITICAL PITFALLS - READ FIRST! ⚠️

1. **PERSISTENT modifier**: First failure must NOT log! Only retry failure logs. Use `log_errors` parameter.

2. **Withdraw vs Transfer error format**: DIFFERENT FORMATS!
   - Withdraw: `balance is <ils> ILS and <usd> USD is lower than <amt> <curr>`
   - Transfer: `balance is lower than <amt> <curr>` (NO balance values!)

3. **Exchange command**: HAS "to" keyword! Format: `X <id> <pass> <src_curr> to <dst_curr> <amt>`

4. **Investment command**: Uses `I`. Format: `I <id> <pass> <amt> <curr> <seconds>`

5. **Status print format**: `Account X: Balance Y ILS Z USD, Account Password - PPPP`
   - Note: " - " before password (with spaces), NOT ": "

6. **Self-transfer**: Spec says "You may assume source and target will not be the same" but we handle it defensively.

7. **Close ATM errors**: TWO different messages!
   - ATM doesn't exist: `Your transaction failed – ATM ID <id> does not exist`
   - ATM already closed: `Your close operation failed – ATM ID <id> is already in a closed state`

8. **Close ATM / Rollback success**: Logged by Bank thread, store `(source_atm_id, target_atm_id)` pairs

---

## CRITICAL CONSTRAINTS

### FORBIDDEN LIBRARIES (Will fail grading)
- `std::thread`
- `std::mutex`
- `std::semaphore`
- `pthread_rwlock_t` - YOU MUST IMPLEMENT YOUR OWN RWLock!

### ALLOWED
- `pthread_mutex_t`
- `pthread_cond_t`
- `pthread_create`, `pthread_join`, `pthread_detach`
- Standard C++ containers (map, vector, deque, priority_queue)

---

## ARCHITECTURE OVERVIEW

### File Structure (10 source files)
```
Makefile
bank.cpp           - Main entry, thread coordination
Bank.hpp/cpp       - Singleton: accounts map, snapshots, pending C/R requests
Account.hpp/cpp    - Account class with per-account RWLock
RWLock.hpp/cpp     - Custom readers-writers lock (WRITER PRIORITY)
ATM.hpp/cpp        - ATM thread logic + command handlers + background threads
VIPQueue.hpp/cpp   - Thread-safe priority queue for VIP commands
Logger.hpp/cpp     - Thread-safe logging to log.txt
Command.hpp/cpp    - Command parsing including VIP= and PERSISTENT modifiers
Investment.hpp/cpp - Investment timer threads with compound interest
```

### Thread Types
| Thread | Count | Timing | Purpose |
|--------|-------|--------|---------|
| ATM | N (one per input file) | 100ms before, 1s after, 100ms after | Execute commands from files |
| VIP | M (from CLI arg) | None - immediate | Execute from priority queue |
| Commission | 1 | Every 3 seconds | Take 1-5% from all accounts |
| Status Printer | 1 | Every 500ms | Print status, save snapshots, process C/R |
| Investment | Dynamic (detached) | Sleep N seconds | Return funds with compound interest |

---

## CUSTOM RWLOCK IMPLEMENTATION

Must implement using only `pthread_mutex_t` and `pthread_cond_t`.

### Design: Writer Priority
- Readers wait if there's an active writer OR waiting writers
- Writers wait if there's active readers OR an active writer
- On write unlock: signal waiting writers first, else broadcast to readers

### Required State
- `active_readers`, `waiting_readers`
- `active_writers`, `waiting_writers`
- One mutex, two condition variables (readers_cond, writers_cond)

---

## LOCK ORDERING (Deadlock Prevention)

**Always acquire in this order:**
1. `accounts_lock` (Bank's map RWLock)
2. Account locks (by account ID ascending for transfers)
3. Other mutexes (commission, snapshots, pending)
4. `log_mutex`

### Pattern for Account Operations
```
bank->getAccountsLock().readLock();
Account* acc = bank->getAccount(id);
if (!acc) { bank->getAccountsLock().readUnlock(); return error; }
acc->lock.writeLock();
bank->getAccountsLock().readUnlock();  // Release map lock AFTER getting account lock
// ... do operation ...
acc->lock.writeUnlock();
```

---

## CRITICAL BUGS TO AVOID

### Bug 1: Self-Transfer Deadlock
**Scenario:** Transfer command where source == destination
**Problem:** Code tries to lock the same account twice, causing deadlock
**Solution:** Check if `src_id == dst_id` before locking. If self-transfer, only lock once.

### Bug 2: VIP Queue Not Draining
**Scenario:** VIP threads exit when shutdown is signaled
**Problem:** Commands remain in queue unprocessed
**Solution:** VIP thread loop must continue processing until queue is BOTH shutdown AND empty:
```
while (true) {
    Command cmd = queue->pop();
    if (cmd.type == INVALID) {
        if (queue->isShutdown()) break;  // Only exit here
        continue;
    }
    // process command...
}
```

### Bug 3: Transfer Lock Ordering
**Scenario:** ATM1 transfers A->B, ATM2 transfers B->A simultaneously
**Problem:** Deadlock if each locks their source first
**Solution:** Always lock by ascending account ID, regardless of source/destination

### Bug 4: PERSISTENT First Failure Logging
**Scenario:** PERSISTENT command fails on first attempt
**Problem:** Code logs error on first failure, then logs again on retry = 2 errors
**Solution:** Add `log_errors` parameter to executeCommand and handlers. Pass `false` for first PERSISTENT attempt, `true` for retry:
```cpp
bool success = executeCommand(cmd, !cmd.is_persistent);  // Don't log if PERSISTENT
if (!success && cmd.is_persistent) {
    // ... timing cycle ...
    executeCommand(cmd, true);  // NOW log errors on retry
}
```

### Bug 5: Withdraw vs Transfer Error Format
**CRITICAL:** These have DIFFERENT formats!
- **Withdraw error** includes actual balance: `balance is <ils> ILS and <usd> USD is lower than`
- **Transfer error** does NOT include balance: `balance is lower than <amt> <curr>`

You need TWO separate error logging functions!

### Bug 6: Close ATM and Rollback Success Logging
**Problem:** These are logged by Bank (status printer thread), NOT by the ATM that requested them
**Solution:**
- Store `(source_atm_id, target_atm_id)` pairs for Close ATM requests
- Store `(atm_id, iterations)` for Rollback requests
- Status printer processes and logs the success messages

---

## COMMAND PARSING

### Commands
| Cmd | Format | Notes |
|-----|--------|-------|
| O | `O <id> <pass> <ils> <usd>` | Open account |
| D | `D <id> <pass> <amt> <ILS\|USD>` | Deposit |
| W | `W <id> <pass> <amt> <ILS\|USD>` | Withdraw |
| B | `B <id> <pass>` | Balance (read lock only) |
| Q | `Q <id> <pass>` | Close account |
| T | `T <src> <pass> <dst> <amt> <ILS\|USD>` | Transfer |
| X | `X <id> <pass> <src_curr> to <dst_curr> <amt>` | Exchange (HAS "to" keyword!) |
| I | `I <id> <pass> <amt> <ILS\|USD> <seconds>` | Investment (time must be multiple of 5) |
| C | `C <target_atm_id>` | Close ATM (queued for status printer) |
| R | `R <iterations>` | Rollback (queued for status printer) |

### Modifiers (appear at end of line)
- `VIP=<1-100>` - Push to VIP queue with priority (higher = first)
- `PERSISTENT` - Retry once on logical failure (don't log first failure)

---

## KEY CONSTANTS
```cpp
const int USD_TO_ILS = 5;           // Exchange rate
const int MAX_SNAPSHOTS = 120;      // Maximum snapshots to keep (1 minute)
const double INTEREST_RATE = 1.03;  // 3% per second compound
```

---

## ATM TIMING CYCLE

For non-VIP commands:
1. `usleep(100000)` - 100ms before command
2. Execute command (takes 1 second conceptually)
3. `sleep(1)` - 1 second after
4. `usleep(100000)` - 100ms after

For PERSISTENT modifier on failure:
1. Do NOT log the first failure
2. Wait the normal cycle
3. Retry command
4. If retry fails, NOW log the error

VIP commands: Push to queue immediately, no timing

---

## INVESTMENT IMPLEMENTATION

1. Withdraw amount from account immediately
2. Spawn detached thread that sleeps for N seconds (N must be multiple of 5)
3. Thread calculates: `return_amount = (int)(amount * pow(1.03, seconds))`
4. Thread deposits return_amount back to account
5. Thread must handle case where account was closed during investment

---

## COMMISSION THREAD

Every 3 seconds:
1. Get list of all accounts
2. For each account:
   - Generate random percentage 1-5%
   - Calculate fees: `fee_ils = balance_ils * pct / 100`, same for USD
   - Withdraw fees from account
   - Add to bank's commission totals
   - Log the commission

---

## STATUS PRINTER THREAD

Every 500ms:
1. Clear screen (`\033[2J\033[1;1H`)
2. Print "Current Bank Status"
3. For each account (sorted by ID): print using format below
4. Save snapshot (for rollback)
5. Process pending Close ATM requests
6. Process pending Rollback request

---

## LOG MESSAGE FORMATS (MUST MATCH EXACTLY!)

### Success Messages
```
<ATM>: New account id is <id> with password <pass> and initial balance <ils> ILS and <usd> USD

<ATM>: Account <id> new balance is <ils> ILS and <usd> USD after <amt> <curr> was deposited

<ATM>: Account <id> new balance is <ils> ILS and <usd> USD after <amt> <curr> was withdrawn

<ATM>: Account <id> balance is <ils> ILS and <usd> USD

<ATM>: Account <id> is now closed. Balance was <ils> ILS and <usd> USD

<ATM>: Transfer <amt> <curr> from account <src> to account <dst> new account balance is <src_ils> ILS and <src_usd> USD new target account balance is <dst_ils> ILS and <dst_usd> USD

<ATM>: Account <id> new balance is <ils> ILS and <usd> USD after <amt> <curr> was exchanged

<ATM>: Account <id> new balance is <ils> ILS and <usd> USD after <amt> <curr> was invested for <time> sec

Investment account <id> completed, <amt> <curr> was returned

<ATM>: Rollback to <iterations> bank iterations ago was completed successfully

Bank: ATM <source_atm> closed <target_atm> successfully

Bank: commissions of <pct> % were charged, bank gained <ils> ILS and <usd> USD from account <id>
```

### Error Messages
```
Error <ATM>: Your transaction failed - account with the same id exists

Error <ATM>: Your transaction failed - account id <id> does not exist

Error <ATM>: Your transaction failed - password for account id <id> is incorrect

# WITHDRAW insufficient funds (includes current balance):
Error <ATM>: Your transaction failed - account id <id> balance is <ils> ILS and <usd> USD is lower than <amt> <curr>

# TRANSFER insufficient funds (NO balance, simpler format):
Error <ATM>: Your transaction failed - account id <id> balance is lower than <amt> <curr>

Error <ATM>: Your close operation failed - ATM ID <id> is already in a closed state
```

### Status Print Format (to stdout, NOT log file)
```
Current Bank Status
Account <id1>: Balance <ils1> ILS <usd1> USD, Account Password - <pass1>
Account <id2>: Balance <ils2> ILS <usd2> USD, Account Password - <pass2>
...
The Bank has <ils> ILS <usd> USD
```
**NOTE:** Password uses " - " separator (with spaces), NOT ": "

---

## COMPILER FLAGS

```makefile
g++ -std=c++11 -g -Wall -Werror -pedantic-errors -DNDEBUG -pthread
```

---

## MAIN FUNCTION FLOW

1. Parse CLI: `./bank <num_vip_threads> <atm_file1> [atm_file2] ...`
2. Validate arguments (print `Bank error: illegal arguments` on failure)
3. Initialize singletons (Bank, Logger, VIPQueue, InvestmentTracker)
4. Create and start ATM threads
5. Create and start VIP threads
6. Create and start Commission thread
7. Create and start Status Printer thread
8. Join all ATM threads
9. Signal VIP queue shutdown, join VIP threads
10. Signal background threads shutdown, join them
11. Print final status
12. Cleanup

---

## TESTING

Run: `python3 tests/run_tests.py`

Tests cover:
- Basic commands (open, deposit, withdraw, balance, close)
- Transfers (including self-transfer edge case)
- Exchange (USD to ILS and vice versa)
- Investment with compound interest
- VIP priority ordering
- Commission charging
- Concurrent operations
- Error handling
- Edge cases

---

## QUICK IMPLEMENTATION ORDER

1. RWLock - foundation for everything
2. Logger - needed for debugging
3. Command - parsing logic
4. Account - simple data + lock
5. Bank singleton - accounts map + basic operations
6. ATM - command execution (test single-threaded first)
7. Add threading to ATM
8. VIPQueue + VIP threads
9. Commission + Status Printer threads
10. Investment threads
11. Rollback + Close ATM features
