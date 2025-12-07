#include "Investment.hpp"
#include "Bank.hpp"
#include "Logger.hpp"
#include "Timing.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <sstream>

void* investmentThreadFunc(void* arg) {
    InvestmentData* data = static_cast<InvestmentData*>(arg);

    // Sleep for the investment duration
    usleep(data->time_seconds * INVEST_SLEEP_MULT);

    // Calculate return amount with compound interest
    int return_amount = (int)(data->amount * pow(INTEREST_RATE, data->time_seconds));

    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    // Check if rollback occurred - if so, investment is invalidated
    if (bank->getGeneration() != data->generation) {
        // Rollback happened - money is lost (was rolled back)
        delete data;
        return nullptr;
    }

    // Try to deposit return amount to account
    bank->getAccountsLock().readLock();
    Account* acc = bank->getAccount(data->account_id);

    if (acc != nullptr) {
        acc->lock.writeLock();
        bank->getAccountsLock().readUnlock();

        // Verify this is the same account (password matches)
        // If password doesn't match, account was closed and recreated - don't deposit
        if (acc->password != data->password) {
            acc->lock.writeUnlock();
            delete data;
            return nullptr;
        }

        // Double-check generation after acquiring lock (in case rollback just happened)
        if (bank->getGeneration() != data->generation) {
            acc->lock.writeUnlock();
            delete data;
            return nullptr;
        }

        if (data->is_ils) {
            acc->balance_ils += return_amount;
        } else {
            acc->balance_usd += return_amount;
        }

        // Log investment completion
        std::ostringstream oss;
        oss << "Investment account " << data->account_id << " completed, "
            << return_amount << " " << (data->is_ils ? "ILS" : "USD") << " was returned";
        logger->log(oss.str());

        acc->lock.writeUnlock();
    } else {
        bank->getAccountsLock().readUnlock();
        // Account was closed during investment - money is lost
    }

    delete data;
    return nullptr;
}

void spawnInvestmentThread(int account_id, int amount, bool is_ils, int time_seconds,
                           const std::string& password, int generation) {
    InvestmentData* data = new InvestmentData();
    data->account_id = account_id;
    data->amount = amount;
    data->is_ils = is_ils;
    data->time_seconds = time_seconds;
    data->password = password;
    data->generation = generation;

    pthread_t thread;
    if (pthread_create(&thread, nullptr, investmentThreadFunc, data) != 0) {
        perror("Bank error: pthread_create failed");
        delete data;
        exit(1);
    }

    // Register thread with Bank for proper cleanup at shutdown
    Bank::getInstance()->registerInvestmentThread(thread);
}
