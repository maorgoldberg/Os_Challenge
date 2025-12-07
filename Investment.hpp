#ifndef INVESTMENT_HPP
#define INVESTMENT_HPP

#include <pthread.h>
#include <string>

// Interest rate: 3% per second compound
const double INTEREST_RATE = 1.03;

// Investment thread data
struct InvestmentData {
    int account_id;
    int amount;
    bool is_ils;  // true for ILS, false for USD
    int time_seconds;
    std::string password;  // To verify account identity
    int generation;        // To detect rollback
};

// Function to spawn investment thread (joinable, tracked by Bank)
void spawnInvestmentThread(int account_id, int amount, bool is_ils, int time_seconds,
                           const std::string& password, int generation);

// Thread function for investment
void* investmentThreadFunc(void* arg);

#endif // INVESTMENT_HPP
