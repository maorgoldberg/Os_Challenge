# Bank Test Suite

Comprehensive test suite for the multi-threaded bank system (Wet2).

**Total: 48 tests**

## Running Tests

### Prerequisites
1. Build the bank executable first:
   ```bash
   cd ..
   make
   ```

### Run All Tests
```bash
python3 run_tests.py
```

### Run Valgrind Memory Check
```bash
./valgrind_tests.sh
```

## Test Categories

### Basic Commands (12 tests)
- Open account (O)
- Deposit (D) - ILS and USD
- Withdraw (W)
- Withdraw error format (exact balance in error message)
- Balance check (B)
- Close account (Q)
- Error cases: duplicate account, wrong password, nonexistent account, insufficient funds

### Transfer Tests (7 tests)
- Basic transfer
- Transfer in USD
- Insufficient funds
- Transfer error format (NO balance in error - different from withdraw!)
- Source/destination account not found
- Wrong password

### Exchange Tests (3 tests)
- USD to ILS conversion
- ILS to USD conversion
- Insufficient funds

### Investment Tests (3 tests)
- Basic investment with compound interest (3%/sec)
- Investment in USD (uses L command, time must be multiple of 5)
- Insufficient funds

### VIP Tests (2 tests)
- VIP command execution
- VIP priority ordering

### Commission Tests (1 test)
- Commission charging (1-5% every 3 seconds)

### Concurrent Tests (3 tests)
- Multiple ATMs accessing different accounts
- Multiple ATMs accessing same account
- Concurrent transfers (deadlock prevention)

### Error Handling Tests (1 test)
- Invalid command-line arguments

### Edge Case Tests (6 tests)
- Zero balance operations
- Large balance values
- Many accounts (50+)
- Rapid operations on same account
- Self-transfer (deadlock prevention)
- Close and reopen same account ID

### Stress Tests (3 tests)
- Many ATMs concurrent
- High concurrency operations
- VIP queue under load

### Persistent Modifier Tests (2 tests)
- PERSISTENT modifier retry on failure
- PERSISTENT doesn't log first failure

### Rollback Tests (2 tests)
- Basic rollback functionality
- Rollback success log format

### Close ATM Tests (2 tests)
- Close ATM success (Bank logs success)
- Close ATM error (target doesn't exist)

### Miscellaneous Tests (1 test)
- Status printing to stdout

## Critical Log Format Differences

**IMPORTANT:** The withdraw and transfer insufficient funds errors have DIFFERENT formats:

- **Withdraw error** includes balance: `account id 1 balance is 100 ILS and 10 USD is lower than 500 ILS`
- **Transfer error** is simpler: `account id 1 balance is lower than 500 ILS` (NO balance)

## Test Output

- **[PASS]** - Test passed
- **[FAIL]** - Test failed (shows expected vs actual)

## Notes

- Each test creates temporary ATM input files that are cleaned up after the test
- Tests have timeouts to detect deadlocks
- Log file (`log.txt`) is cleaned up between tests
- Multi-ATM tests may have timing-dependent behavior
- Investment command uses `L` (not `>`)
- Exchange command has NO "to" keyword: `X id pass USD ILS 20`
