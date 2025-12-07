#include "Command.hpp"
#include <sstream>
#include <vector>

Command::Command() :
    type(CMD_INVALID),
    atm_id(0),
    account_id(0),
    password(""),
    amount(0),
    initial_ils(0),
    initial_usd(0),
    currency(""),
    src_currency(""),
    dst_currency(""),
    target_account_id(0),
    target_atm_id(0),
    iterations(0),
    time_seconds(0),
    is_persistent(false),
    is_vip(false),
    vip_priority(0)
{}

Command parseCommand(const std::string& line, int atm_id) {
    Command cmd;
    cmd.atm_id = atm_id;

    if (line.empty()) {
        return cmd;
    }

    // Tokenize the line
    std::istringstream iss(line);
    std::vector<std::string> tokens;
    std::string token;
    while (iss >> token) {
        tokens.push_back(token);
    }

    if (tokens.empty()) {
        return cmd;
    }

    // Check for modifiers at the end
    while (!tokens.empty()) {
        const std::string& last = tokens.back();
        if (last == "PERSISTENT") {
            cmd.is_persistent = true;
            tokens.pop_back();
        } else if (last.substr(0, 4) == "VIP=") {
            cmd.is_vip = true;
            cmd.vip_priority = std::stoi(last.substr(4));
            tokens.pop_back();
        } else {
            break;
        }
    }

    if (tokens.empty()) {
        return cmd;
    }

    char cmdChar = tokens[0][0];

    switch (cmdChar) {
        case 'O':  // Open account: O <id> <pass> <ils> <usd>
            if (tokens.size() >= 5) {
                cmd.type = CMD_OPEN;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
                cmd.initial_ils = std::stoi(tokens[3]);
                cmd.initial_usd = std::stoi(tokens[4]);
            }
            break;

        case 'D':  // Deposit: D <id> <pass> <amt> <curr>
            if (tokens.size() >= 5) {
                cmd.type = CMD_DEPOSIT;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
                cmd.amount = std::stoi(tokens[3]);
                cmd.currency = tokens[4];
            }
            break;

        case 'W':  // Withdraw: W <id> <pass> <amt> <curr>
            if (tokens.size() >= 5) {
                cmd.type = CMD_WITHDRAW;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
                cmd.amount = std::stoi(tokens[3]);
                cmd.currency = tokens[4];
            }
            break;

        case 'B':  // Balance: B <id> <pass>
            if (tokens.size() >= 3) {
                cmd.type = CMD_BALANCE;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
            }
            break;

        case 'Q':  // Close account: Q <id> <pass>
            if (tokens.size() >= 3) {
                cmd.type = CMD_CLOSE_ACC;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
            }
            break;

        case 'T':  // Transfer: T <src> <pass> <dst> <amt> <curr>
            if (tokens.size() >= 6) {
                cmd.type = CMD_TRANSFER;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
                cmd.target_account_id = std::stoi(tokens[3]);
                cmd.amount = std::stoi(tokens[4]);
                cmd.currency = tokens[5];
            }
            break;

        case 'X':  // Exchange: X <id> <pass> <src_curr> to <dst_curr> <amt>
            if (tokens.size() >= 7 && tokens[4] == "to") {
                cmd.type = CMD_EXCHANGE;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
                cmd.src_currency = tokens[3];
                // tokens[4] is "to" - skip it
                cmd.dst_currency = tokens[5];
                cmd.amount = std::stoi(tokens[6]);
            }
            break;

        case 'I':  // Investment: I <id> <pass> <amt> <curr> <seconds>
            if (tokens.size() >= 6) {
                cmd.type = CMD_INVEST;
                cmd.account_id = std::stoi(tokens[1]);
                cmd.password = tokens[2];
                cmd.amount = std::stoi(tokens[3]);
                cmd.currency = tokens[4];
                cmd.time_seconds = std::stoi(tokens[5]);
            }
            break;

        case 'C':  // Close ATM: C <target_atm_id>
            if (tokens.size() >= 2) {
                cmd.type = CMD_CLOSE_ATM;
                cmd.target_atm_id = std::stoi(tokens[1]);
            }
            break;

        case 'R':  // Rollback: R <iterations>
            if (tokens.size() >= 2) {
                cmd.type = CMD_ROLLBACK;
                cmd.iterations = std::stoi(tokens[1]);
            }
            break;

        default:
            cmd.type = CMD_INVALID;
            break;
    }

    return cmd;
}
