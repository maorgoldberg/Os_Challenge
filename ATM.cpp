#include "ATM.hpp"
#include "Bank.hpp"
#include "Logger.hpp"
#include "VIPQueue.hpp"
#include "Investment.hpp"
#include "Timing.hpp"
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>

void* atmThreadFunc(void* arg) {
    ATMData* data = static_cast<ATMData*>(arg);
    int atm_id = data->atm_id;
    std::string filename = data->filename;

    Bank* bank = Bank::getInstance();
    VIPQueue* vipQueue = VIPQueue::getInstance();

    std::ifstream file(filename);
    std::string line;

    while (std::getline(file, line)) {
        // Check if this ATM has been closed
        if (bank->isATMClosed(atm_id)) {
            break;
        }

        if (line.empty()) {
            continue;
        }

        Command cmd = parseCommand(line, atm_id);
        if (cmd.type == CMD_INVALID) {
            continue;
        }

        // VIP commands go to the VIP queue
        if (cmd.is_vip) {
            vipQueue->push(cmd);
            continue;
        }

        // Non-VIP command execution with timing cycle
        // Sleep before command
        usleep(ATM_SLEEP_BEFORE_US);

        // Check again if ATM was closed during sleep
        if (bank->isATMClosed(atm_id)) {
            break;
        }

        // Execute command
        bool success = executeCommand(cmd, !cmd.is_persistent);

        // If PERSISTENT and failed, wait and retry
        if (!success && cmd.is_persistent) {
            // Wait the rest of the timing cycle
            if (ATM_SLEEP_AFTER_S > 0) sleep(ATM_SLEEP_AFTER_S);
            usleep(ATM_SLEEP_AFTER_US);

            // Retry with error logging enabled
            executeCommand(cmd, true);

            // Continue to next command (timing cycle completed)
            continue;
        }

        // Sleep after command
        if (ATM_SLEEP_AFTER_S > 0) sleep(ATM_SLEEP_AFTER_S);
        usleep(ATM_SLEEP_AFTER_US);
    }

    file.close();
    delete data;
    return nullptr;
}

bool executeCommand(const Command& cmd, bool log_errors) {
    switch (cmd.type) {
        case CMD_OPEN:
            return handleOpen(cmd, log_errors);
        case CMD_DEPOSIT:
            return handleDeposit(cmd, log_errors);
        case CMD_WITHDRAW:
            return handleWithdraw(cmd, log_errors);
        case CMD_BALANCE:
            return handleBalance(cmd, log_errors);
        case CMD_CLOSE_ACC:
            return handleCloseAccount(cmd, log_errors);
        case CMD_TRANSFER:
            return handleTransfer(cmd, log_errors);
        case CMD_EXCHANGE:
            return handleExchange(cmd, log_errors);
        case CMD_INVEST:
            return handleInvest(cmd, log_errors);
        case CMD_CLOSE_ATM:
            return handleCloseATM(cmd, log_errors);
        case CMD_ROLLBACK:
            return handleRollback(cmd, log_errors);
        default:
            return false;
    }
}

bool handleOpen(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().writeLock();

    if (bank->accountExists(cmd.account_id)) {
        bank->getAccountsLock().writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account with the same id exists";
            logger->log(oss.str());
        }
        return false;
    }

    bank->createAccount(cmd.account_id, cmd.password, cmd.initial_ils, cmd.initial_usd);
    bank->getAccountsLock().writeUnlock();

    std::ostringstream oss;
    oss << cmd.atm_id << ": New account id is " << cmd.account_id
        << " with password " << cmd.password
        << " and initial balance " << cmd.initial_ils << " ILS and " << cmd.initial_usd << " USD";
    logger->log(oss.str());

    return true;
}

bool handleDeposit(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().readLock();
    Account* acc = bank->getAccount(cmd.account_id);

    if (acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    acc->lock.writeLock();
    bank->getAccountsLock().readUnlock();

    // Check password
    if (acc->password != cmd.password) {
        acc->lock.writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << cmd.account_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    // Deposit
    if (cmd.currency == "ILS") {
        acc->balance_ils += cmd.amount;
    } else {
        acc->balance_usd += cmd.amount;
    }

    std::ostringstream oss;
    oss << cmd.atm_id << ": Account " << cmd.account_id
        << " new balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
        << " after " << cmd.amount << " " << cmd.currency << " was deposited";
    logger->log(oss.str());

    acc->lock.writeUnlock();
    return true;
}

bool handleWithdraw(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().readLock();
    Account* acc = bank->getAccount(cmd.account_id);

    if (acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    acc->lock.writeLock();
    bank->getAccountsLock().readUnlock();

    // Check password
    if (acc->password != cmd.password) {
        acc->lock.writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << cmd.account_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    // Check sufficient funds
    int balance = (cmd.currency == "ILS") ? acc->balance_ils : acc->balance_usd;
    if (balance < cmd.amount) {
        // WITHDRAW error format: includes actual balance
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id
                << " balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
                << " is lower than " << cmd.amount << " " << cmd.currency;
            logger->log(oss.str());
        }
        acc->lock.writeUnlock();
        return false;
    }

    // Withdraw
    if (cmd.currency == "ILS") {
        acc->balance_ils -= cmd.amount;
    } else {
        acc->balance_usd -= cmd.amount;
    }

    std::ostringstream oss;
    oss << cmd.atm_id << ": Account " << cmd.account_id
        << " new balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
        << " after " << cmd.amount << " " << cmd.currency << " was withdrawn";
    logger->log(oss.str());

    acc->lock.writeUnlock();
    return true;
}

bool handleBalance(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().readLock();
    Account* acc = bank->getAccount(cmd.account_id);

    if (acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    acc->lock.readLock();
    bank->getAccountsLock().readUnlock();

    // Check password
    if (acc->password != cmd.password) {
        acc->lock.readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << cmd.account_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    std::ostringstream oss;
    oss << cmd.atm_id << ": Account " << cmd.account_id
        << " balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD";
    logger->log(oss.str());

    acc->lock.readUnlock();
    return true;
}

bool handleCloseAccount(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().writeLock();
    Account* acc = bank->getAccount(cmd.account_id);

    if (acc == nullptr) {
        bank->getAccountsLock().writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    acc->lock.writeLock();

    // Check password
    if (acc->password != cmd.password) {
        acc->lock.writeUnlock();
        bank->getAccountsLock().writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << cmd.account_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    int final_ils = acc->balance_ils;
    int final_usd = acc->balance_usd;

    acc->lock.writeUnlock();
    bank->deleteAccount(cmd.account_id);
    bank->getAccountsLock().writeUnlock();

    std::ostringstream oss;
    oss << cmd.atm_id << ": Account " << cmd.account_id
        << " is now closed. Balance was " << final_ils << " ILS and " << final_usd << " USD";
    logger->log(oss.str());

    return true;
}

bool handleTransfer(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    int src_id = cmd.account_id;
    int dst_id = cmd.target_account_id;

    // Handle self-transfer (avoid deadlock)
    if (src_id == dst_id) {
        bank->getAccountsLock().readLock();
        Account* acc = bank->getAccount(src_id);

        if (acc == nullptr) {
            bank->getAccountsLock().readUnlock();
            if (log_errors) {
                std::ostringstream oss;
                oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << src_id << " does not exist";
                logger->log(oss.str());
            }
            return false;
        }

        acc->lock.writeLock();
        bank->getAccountsLock().readUnlock();

        // Check password
        if (acc->password != cmd.password) {
            acc->lock.writeUnlock();
            if (log_errors) {
                std::ostringstream oss;
                oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << src_id << " is incorrect";
                logger->log(oss.str());
            }
            return false;
        }

        // Self-transfer is a no-op, just log success
        std::ostringstream oss;
        oss << cmd.atm_id << ": Transfer " << cmd.amount << " " << cmd.currency
            << " from account " << src_id << " to account " << dst_id
            << " new account balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
            << " new target account balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD";
        logger->log(oss.str());

        acc->lock.writeUnlock();
        return true;
    }

    // Lock accounts in ascending ID order to prevent deadlock
    int first_id = (src_id < dst_id) ? src_id : dst_id;

    bank->getAccountsLock().readLock();

    Account* src_acc = bank->getAccount(src_id);
    if (src_acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << src_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    Account* dst_acc = bank->getAccount(dst_id);
    if (dst_acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << dst_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    Account* first_acc = (first_id == src_id) ? src_acc : dst_acc;
    Account* second_acc = (first_id == src_id) ? dst_acc : src_acc;

    first_acc->lock.writeLock();
    second_acc->lock.writeLock();
    bank->getAccountsLock().readUnlock();

    // Check password
    if (src_acc->password != cmd.password) {
        second_acc->lock.writeUnlock();
        first_acc->lock.writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << src_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    // Check sufficient funds
    int balance = (cmd.currency == "ILS") ? src_acc->balance_ils : src_acc->balance_usd;
    if (balance < cmd.amount) {
        // TRANSFER error format: NO balance values
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << src_id
                << " balance is lower than " << cmd.amount << " " << cmd.currency;
            logger->log(oss.str());
        }
        second_acc->lock.writeUnlock();
        first_acc->lock.writeUnlock();
        return false;
    }

    // Transfer
    if (cmd.currency == "ILS") {
        src_acc->balance_ils -= cmd.amount;
        dst_acc->balance_ils += cmd.amount;
    } else {
        src_acc->balance_usd -= cmd.amount;
        dst_acc->balance_usd += cmd.amount;
    }

    std::ostringstream oss;
    oss << cmd.atm_id << ": Transfer " << cmd.amount << " " << cmd.currency
        << " from account " << src_id << " to account " << dst_id
        << " new account balance is " << src_acc->balance_ils << " ILS and " << src_acc->balance_usd << " USD"
        << " new target account balance is " << dst_acc->balance_ils << " ILS and " << dst_acc->balance_usd << " USD";
    logger->log(oss.str());

    second_acc->lock.writeUnlock();
    first_acc->lock.writeUnlock();
    return true;
}

bool handleExchange(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().readLock();
    Account* acc = bank->getAccount(cmd.account_id);

    if (acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    acc->lock.writeLock();
    bank->getAccountsLock().readUnlock();

    // Check password
    if (acc->password != cmd.password) {
        acc->lock.writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << cmd.account_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    // Check sufficient funds in source currency
    int src_balance = (cmd.src_currency == "ILS") ? acc->balance_ils : acc->balance_usd;
    if (src_balance < cmd.amount) {
        // Use withdraw-style error (with balance) for exchange
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id
                << " balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
                << " is lower than " << cmd.amount << " " << cmd.src_currency;
            logger->log(oss.str());
        }
        acc->lock.writeUnlock();
        return false;
    }

    // Exchange: 1 USD = 5 ILS
    int converted;
    if (cmd.src_currency == "ILS" && cmd.dst_currency == "USD") {
        // ILS to USD: divide by 5
        converted = cmd.amount / USD_TO_ILS;
        acc->balance_ils -= cmd.amount;
        acc->balance_usd += converted;
    } else if (cmd.src_currency == "USD" && cmd.dst_currency == "ILS") {
        // USD to ILS: multiply by 5
        converted = cmd.amount * USD_TO_ILS;
        acc->balance_usd -= cmd.amount;
        acc->balance_ils += converted;
    } else {
        // Same currency exchange - no-op
        acc->lock.writeUnlock();
        return true;
    }

    std::ostringstream oss;
    oss << cmd.atm_id << ": Account " << cmd.account_id
        << " new balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
        << " after " << cmd.amount << " " << cmd.src_currency << " was exchanged";
    logger->log(oss.str());

    acc->lock.writeUnlock();
    return true;
}

bool handleInvest(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    bank->getAccountsLock().readLock();
    Account* acc = bank->getAccount(cmd.account_id);

    if (acc == nullptr) {
        bank->getAccountsLock().readUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    acc->lock.writeLock();
    bank->getAccountsLock().readUnlock();

    // Check password
    if (acc->password != cmd.password) {
        acc->lock.writeUnlock();
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - password for account id " << cmd.account_id << " is incorrect";
            logger->log(oss.str());
        }
        return false;
    }

    // Check sufficient funds
    bool is_ils = (cmd.currency == "ILS");
    int balance = is_ils ? acc->balance_ils : acc->balance_usd;
    if (balance < cmd.amount) {
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - account id " << cmd.account_id
                << " balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
                << " is lower than " << cmd.amount << " " << cmd.currency;
            logger->log(oss.str());
        }
        acc->lock.writeUnlock();
        return false;
    }

    // Withdraw the investment amount
    if (is_ils) {
        acc->balance_ils -= cmd.amount;
    } else {
        acc->balance_usd -= cmd.amount;
    }

    // Capture password and generation for investment thread verification
    std::string password = acc->password;
    int generation = bank->getGeneration();

    std::ostringstream oss;
    oss << cmd.atm_id << ": Account " << cmd.account_id
        << " new balance is " << acc->balance_ils << " ILS and " << acc->balance_usd << " USD"
        << " after " << cmd.amount << " " << cmd.currency << " was invested for " << cmd.time_seconds << " sec";
    logger->log(oss.str());

    acc->lock.writeUnlock();

    // Spawn investment thread with password and generation for validation
    spawnInvestmentThread(cmd.account_id, cmd.amount, is_ils, cmd.time_seconds, password, generation);

    return true;
}

bool handleCloseATM(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    // Check if target ATM exists
    if (!bank->atmExists(cmd.target_atm_id)) {
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your transaction failed - ATM ID " << cmd.target_atm_id << " does not exist";
            logger->log(oss.str());
        }
        return false;
    }

    // Check if target ATM is already closed
    if (bank->isATMClosed(cmd.target_atm_id)) {
        if (log_errors) {
            std::ostringstream oss;
            oss << "Error " << cmd.atm_id << ": Your close operation failed - ATM ID " << cmd.target_atm_id << " is already in a closed state";
            logger->log(oss.str());
        }
        return false;
    }

    // Queue the close request for the Bank to process
    bank->requestCloseATM(cmd.atm_id, cmd.target_atm_id);
    return true;
}

bool handleRollback(const Command& cmd, bool log_errors) {
    Bank* bank = Bank::getInstance();

    // Queue the rollback request for the Bank to process
    bank->requestRollback(cmd.atm_id, cmd.iterations);
    return true;
}
