#ifndef ATM_HPP
#define ATM_HPP

#include "Command.hpp"
#include <string>
#include <vector>
#include <pthread.h>

// ATM thread data
struct ATMData {
    int atm_id;
    std::string filename;
};

// ATM thread function
void* atmThreadFunc(void* arg);

// Execute a single command, returns true on success
// log_errors: if false, don't log errors (for first PERSISTENT attempt)
bool executeCommand(const Command& cmd, bool log_errors);

// Command handlers (return true on success)
bool handleOpen(const Command& cmd, bool log_errors);
bool handleDeposit(const Command& cmd, bool log_errors);
bool handleWithdraw(const Command& cmd, bool log_errors);
bool handleBalance(const Command& cmd, bool log_errors);
bool handleCloseAccount(const Command& cmd, bool log_errors);
bool handleTransfer(const Command& cmd, bool log_errors);
bool handleExchange(const Command& cmd, bool log_errors);
bool handleInvest(const Command& cmd, bool log_errors);
bool handleCloseATM(const Command& cmd, bool log_errors);
bool handleRollback(const Command& cmd, bool log_errors);

#endif // ATM_HPP
