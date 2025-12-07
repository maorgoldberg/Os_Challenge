#ifndef BANK_HPP
#define BANK_HPP

#include "RWLock.hpp"
#include "Account.hpp"
#include <map>
#include <vector>
#include <deque>
#include <pthread.h>
#include <utility>

// Maximum snapshots to keep (1 minute at 500ms intervals = 120)
const int MAX_SNAPSHOTS = 120;

// Exchange rate: 1 USD = 5 ILS
const int USD_TO_ILS = 5;

// Snapshot structure for rollback
struct Snapshot {
    std::map<int, std::pair<std::pair<int, int>, std::string>> accounts;
    // accounts[id] = {{balance_ils, balance_usd}, password}
};

// Individual account snapshot for concurrent reading
struct AccountSnapshot {
    int id;
    std::string password;
    int balance_ils;
    int balance_usd;
};

// Bank singleton class
class Bank {
private:
    static Bank* instance;

    // Accounts map protected by RWLock
    std::map<int, Account*> accounts;
    RWLock accounts_lock;

    // Bank's own balance (commissions)
    int bank_ils;
    int bank_usd;
    pthread_mutex_t bank_balance_mutex;

    // Snapshots for rollback
    std::deque<Snapshot> snapshots;
    pthread_mutex_t snapshots_mutex;

    // Pending Close ATM requests: (source_atm_id, target_atm_id)
    std::vector<std::pair<int, int>> pending_close_atm;
    pthread_mutex_t pending_close_mutex;

    // Pending Rollback request: (atm_id, iterations) - only one at a time
    bool has_pending_rollback;
    int rollback_atm_id;
    int rollback_iterations;
    pthread_mutex_t pending_rollback_mutex;

    // ATM status tracking
    std::map<int, bool> atm_closed;
    pthread_mutex_t atm_status_mutex;

    // Generation counter for rollback invalidation
    int generation;
    pthread_mutex_t generation_mutex;

    // Investment thread tracking
    std::vector<pthread_t> investment_threads;
    pthread_mutex_t investment_threads_mutex;

    Bank();

public:
    ~Bank();

    static Bank* getInstance();
    static void destroyInstance();

    // Account operations
    RWLock& getAccountsLock();
    Account* getAccount(int id);
    bool accountExists(int id);
    bool createAccount(int id, const std::string& password, int ils, int usd);
    bool deleteAccount(int id);
    std::vector<int> getAccountIds();

    // Bank balance operations
    void addCommission(int ils, int usd);
    void getBankBalance(int& ils, int& usd);

    // Snapshot operations
    void saveSnapshot();
    void saveSnapshot(const std::vector<AccountSnapshot>& accountSnapshots);
    std::vector<AccountSnapshot> getAccountSnapshots();
    bool rollback(int iterations);

    // Close ATM operations
    void requestCloseATM(int source_atm_id, int target_atm_id);
    std::vector<std::pair<int, int>> getPendingCloseATM();
    void clearPendingCloseATM();

    // Rollback request operations
    void requestRollback(int atm_id, int iterations);
    bool hasPendingRollback();
    void getPendingRollback(int& atm_id, int& iterations);
    void clearPendingRollback();

    // ATM status
    void setATMClosed(int atm_id, bool closed);
    bool isATMClosed(int atm_id);
    bool atmExists(int atm_id);
    void initATM(int atm_id);

    // Generation counter (for rollback invalidation)
    int getGeneration();

    // Investment thread management
    void registerInvestmentThread(pthread_t thread);
    void waitForInvestments();

    // Prevent copying
    Bank(const Bank&) = delete;
    Bank& operator=(const Bank&) = delete;
};

#endif // BANK_HPP
