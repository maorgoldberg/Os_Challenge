**Technion - Israel Institute of Technology** 

## 1\. Introduction & Overview

In this exercise, you will implement a **Bank** system that manages accounts and a number of **ATMs** (Automated Teller Machines) that perform operations on these accounts. 

The ATMs will perform operations concurrently. The primary goal is to write a parallel program using **threads** via the `pthreads` library. 

### 1.1 Strict Library Limitations

* **Allowed:** You must use the `pthreads` library (C/C++). 
* **Forbidden:** You **cannot** use any external libraries or C++ wrappers such as `std::thread`, `std::mutex`, or `std::semaphore`. 
* **Specific Ban:** You are explicitly forbidden from using `pthread_rwlock_t`. You must implement any necessary readers-writers synchronization mechanisms manually. 

-----

## 2\. Program Structure & Entities

### 2.1 Data Structures

1.  **Bank Account:** Must store an Account Number (ID), Password (4 digits), and Current Balance. 
    * **Constraint:** Account IDs are integers within `int` limits and you may assume they **do not start with 0**. 
2.  **Bank:** Contains all existing accounts. The Bank also has its own internal account (inaccessible to ATMs) to store collected commissions. 
3.  **ATMs:** Perform operations on the Bank's accounts. 

### 2.2 Program Initialization

The program is run with a list of input files. Each input file corresponds to one ATM. You must initialize one ATM thread per input file. 

* **Mapping:** File 1 $\rightarrow$ ATM 1, File 2 $\rightarrow$ ATM 2, etc. 
* **Validation:** You can assume all file paths are valid; no input validation is needed for file existence. 

### 2.3 Command Line Arguments

Run the program as follows:
`./bank <number of VIP threads> <ATM input file 1> <ATM input file 2> ...` 

* **\<number of VIP threads\>**: Integer (0-N). Explained in the VIP section. 

### 2.4 Termination Conditions

* **Program Termination:** The program ends when **all** ATMs have finished executing all their commands, or if an unrecoverable error occurs. 
* **Bank Thread Termination:** The Bank thread continues to operate **as long as there are pending commands in the ATMs**. 

-----

## 3\. ATM Operational Timeline

Each ATM runs in its own thread. Operations take time to simulate real-world latency. 

* **Action Duration:** Every operation (successful or failed) takes **1 second**. 
* **Sleep Cycle:** An ATM wakes up every 100 milliseconds, checks for work, performs an action (if any), and sleeps. 

**The Timeline Cycle:** 

1.  $t=0$: Sleep for 100 msec.
2.  $t=0.1s$: Wake up. Perform transaction (Takes 1 second).
3.  $t=1.1s$: Transaction finished. Sleep for 100 msec.
4.  $t=1.2s$: Wake up. Perform next transaction (Takes 1 second).

-----

## 4\. Supported Commands

The input files contain a sequence of commands.
**Format:** `<Command> <Args>`.
**Note:** Do not print the angle brackets `< >`. Replace them with actual values. 

### 1\. Open Account (O)

**Syntax:** `O <account> <password> <initial_amount_ILS> <initial_amount_USD>` 

* **Constraint:** Initial balance will be non-negative. 
* **Success Log:**
  `<ATM ID>: New account id is <id> with password <password> and initial balance <balance ILS> ILS and <balance USD> USD` 
* **Error (Account exists):**
  `Error <ATM ID>: Your transaction failed - account with the same id exists` 

### 2\. Deposit (D)

**Syntax:** `D <account> <password> <amount> <currency>` 

* **Success Log:**
  `<ATM ID>: Account <id> new balance is <balance ILS> ILS and <balance USD> USD after <amount> <currency> was deposited` 
* **Error (Wrong Password):**
  `Error <ATM ID>: Your transaction failed - password for account id <id> is incorrect` 

### 3\. Withdraw (W)

**Syntax:** `W <account> <password> <amount> <currency>` 

* **Success Log:**
  `<ATM ID>: Account <id> new balance is <balance ILS> ILS and <balance USD> USD after <amount> <currency> was withdrawn` 
* **Error (Wrong Password):**
  `Error <ATM ID>: Your transaction failed - password for account id <id> is incorrect` 
* **Error (Insufficient Funds):**
  `Error <ATM ID>: Your transaction failed - account id <id> balance is <balance ILS> ILS and <balance USD> USD is lower than <amount> <currency>` 

### 4\. Balance Check (B)

**Syntax:** `B <account> <password>` 

* **Success Log:**
  `<ATM ID>: Account <id> balance is <balance ILS> ILS and <balance USD> USD` 
* **Error (Wrong Password):**
  `Error <ATM ID>: Your transaction failed - password for account id <id> is incorrect` 

### 5\. Close Account (Q)

**Syntax:** `Q <account> <password>` 

* **Success Log:**
  `<ATM ID>: Account <id> is now closed. Balance was <balance ILS> ILS and <balance USD> USD` 
* **Error (Wrong Password):**
  `Error <ATM ID>: Your transaction failed - password for account id <id> is incorrect` 
* *Note:* A closed account is deleted from the bank. 

### 6\. Transfer (T)

**Syntax:** `T <source_account> <password> <target_account> <amount> <currency>` 

* **Validation:** Check source existence first, then target existence. If either is missing, fail. 
* **Success Log:**
  `<ATM ID>: Transfer <amount> <currency> from account <source account> to account <target account> new account balance is <source balance ILS> ILS and <source balance USD> USD new target account balance is <target balance ILS> ILS and <target balance USD> USD` 
* **Error (Wrong Password):** Standard password error. 
* **Error (Insufficient Funds):**
  `Error <ATM ID>: Your transaction failed - account id <id> balance is lower than <amount> <currency>` 

### 7\. Close ATM (C)

**Syntax:** `C <target_ATM_ID>` 
An ATM can request the shutdown of another ATM.

* **Process:** The ATM requests the Bank to close the target ATM. The Bank checks for these requests during its status print cycle. 
* **Target Behavior:** The target ATM completes its current command, releases resources, and stops accepting new commands. 
* **Success Log (Written by Bank):**
  `Bank: ATM <source ATM ID> closed <target ATM ID> successfully` 
* **Error (Target already closed/invalid):**
  `Error <source ATM ID>: Your close operation failed - ATM ID <ATM ID> is already in a closed state` 

### 8\. Rollback (R)

**Syntax:** `R <iterations>` 
The Bank must support reverting to a previous state (Snapshot).

* **Mechanism:** The Bank prints its status every 0.5 seconds. It must save a "snapshot" of the system state at these moments. 
* **History:** You must keep history for **1 minute** (approx. 120 snapshots). 
* **Operation:** `R 1` reverts 1 snapshot back. `R 32` reverts 32 snapshots back. 
* **Success Log:**
  `<ATM ID>: Rollback to <iterations> bank iterations ago was completed successfully` 

### 9\. Exchange Currency (X)

**Syntax:** `X <account> <password> <source_currency> <target_currency> <amount_in_source>` 

* **Exchange Rate:** 1 USD = 5 ILS. 
* **Success Log:**
  `<ATM ID>: Account <id> new balance is <balance ILS> ILS and <balance USD> USD after <amount> <currency> was exchanged` 

### 10\. Investment (I)

**Syntax:** `L <account> <password> <amount> <currency> <time_in_sec>` 

* **Constraint:** The `time` parameter **must be a multiple of 5**. 
* **Logic:** The money is removed from the current balance (cannot be used). After `time` seconds, the money returns with **3% compound interest per second**. 
    * Formula: $Final Amount = Amount \times 1.03^{time}$ 
* **Success Log:**
  `<ATM ID>: Account <id> new balance is <balance ILS> ILS and <balance USD> USD after <amount> <currency> was invested for <time> sec` 

-----

## 5\. Advanced Features

### 5.1 Persistent Commands

Any command can have the keyword `PERSISTENT` appended to it. 

* **Behavior:** If the command fails (e.g., insufficient funds), the ATM thread waits for the remainder of the command time (1s), then **retries the exact same command exactly once**. 
* **Logging:**
    * First failure: Do **not** log the error. 
    * Second failure (Retry failed): Log the error and proceed to the next command. 

### 5.2 VIP Threads

To handle VIP clients, commands can have `VIP=X` appended, where $X$ is priority (1-100). 

* **Mechanism:** The ATM thread puts this command into a special priority queue. 
* **VIP Threads:** The Bank spawns dedicated VIP threads (count determined by CLI arg). These threads pull commands from the priority queue and execute them **immediately** (no sleep cycle). 
* **Priority:** Higher $X$ = Higher Priority. A command with $VIP=90$ runs before $VIP=10$. 

-----

## 6\. Bank Background Operations

### 6.1 Commission Collection

Every **3 seconds**, the Bank takes a commission from **all** accounts. 

* **Rate:** A random percentage between **1% and 5%**. 
* **Log Entry:**
  `Bank: commissions of <percentage> % were charged, bank gained <commission ILS> ILS and <commission USD> USD from account <account id>` 

### 6.2 Status Printing

Every **0.5 seconds**, the Bank must print the status of all accounts to the **Screen** (stdout), NOT the log file. 

* **Format:**
  ```text
  Current Bank Status
  Account <id1>: Balance <bal1 ILS> ILS <bal1 USD> USD, Account Password - <pass1>
  Account <id2>: Balance <bal2 ILS> ILS <bal2 USD> USD, Account Password - <pass2>
  ...
  ```
  
* **Ordering:** Sorted by Account ID. 
* **Animation:** Use `printf("\033[2J");` (Clear) and `printf("\033[1;1H");` (Move cursor to top-left). 

### 6.3 State Management (Snapshots)

At every status print (0.5s), the Bank performs maintenance:

1.  Check for "Close ATM" requests. 
2.  Check for "Rollback" requests. 
3.  **Save State:** The Bank must remember the last 120 states (1 minute history). 

-----

## 7\. Technical Implementation Guidelines

### 7.1 Concurrency & Locking

* **Granularity:** Maximize parallelism. Do not lock the entire bank for every operation. Lock individual accounts where possible. 
* **Readers-Writers:** The Bank status print *reads* all accounts. Transfers/Deposits *write* to accounts. You must implement a Readers-Writers solution manually. 
* **Snapshot Accuracy:** The status print must be an exact snapshot of time. If Account 1 is printed, then Account 100 is printed, Account 1 must not have changed in that micro-interval. 

### 7.2 Logging Rules

* **File:** `log.txt`. 
* **Atomic Writes:** Ensure log lines are not interleaved. Use a mutex/lock for writing to the file. 
* **Order:**
    * **Same Account:** Operations on the same account must appear in the log in the order they were performed. 
    * **Different Accounts:** The order between unrelated accounts does not matter. 

### 7.3 Error Handling

* **System Errors:** If a system call (like `pthread_create`) fails, print to `stderr`: `Bank error: <syscall name> failed` using `perror` and `exit`. 
* **Arguments:** If CLI args are missing/file cannot open: `Bank error: illegal arguments`. 

-----

## 8\. Compilation & Submission

### 8.1 Compilation

You must provide a `Makefile`. 

* **Compiler Flags (C++):** `g++ -std=c++11 -g -Wall -Werror -pedantic-errors -DNDEBUG -pthread *.cpp -o bank` 
* **Compiler Flags (C):** `gcc -std=c99 -g -Wall -Werror -pedantic-errors -DNDEBUG -pthread *.c -o bank` 
* **Warnings:** Must compile with no warnings (treated as errors). 

### 8.2 Deliverables

* Source code (`.c`, `.cpp`, `.h`).
* `Makefile` (Rules: `bank`, `clean`, object files). 
* `README` (standard format). 