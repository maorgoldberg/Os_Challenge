#ifndef COMMAND_HPP
#define COMMAND_HPP

#include <string>

enum CommandType {
    CMD_OPEN,       // O - Open account
    CMD_DEPOSIT,    // D - Deposit
    CMD_WITHDRAW,   // W - Withdraw
    CMD_BALANCE,    // B - Balance check
    CMD_CLOSE_ACC,  // Q - Close account
    CMD_TRANSFER,   // T - Transfer
    CMD_EXCHANGE,   // X - Exchange currency
    CMD_INVEST,     // L - Investment
    CMD_CLOSE_ATM,  // C - Close ATM
    CMD_ROLLBACK,   // R - Rollback
    CMD_INVALID     // Invalid command
};

struct Command {
    CommandType type;
    int atm_id;             // ATM that issued the command

    // Account info
    int account_id;
    std::string password;

    // Amounts
    int amount;
    int initial_ils;
    int initial_usd;

    // Currency
    std::string currency;
    std::string src_currency;
    std::string dst_currency;

    // Transfer
    int target_account_id;

    // Close ATM
    int target_atm_id;

    // Rollback / Investment
    int iterations;     // For rollback
    int time_seconds;   // For investment

    // Modifiers
    bool is_persistent;
    bool is_vip;
    int vip_priority;   // 1-100, higher = more priority

    Command();
};

// Parse a single line into a Command struct
Command parseCommand(const std::string& line, int atm_id);

#endif // COMMAND_HPP
