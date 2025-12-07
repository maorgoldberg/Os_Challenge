#include "Bank.hpp"
#include <cstdio>
#include <cstdlib>

Bank* Bank::instance = nullptr;

Bank::Bank() : bank_ils(0), bank_usd(0), has_pending_rollback(false),
               rollback_atm_id(0), rollback_iterations(0), generation(0) {
    if (pthread_mutex_init(&bank_balance_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_mutex_init(&snapshots_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_mutex_init(&pending_close_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_mutex_init(&pending_rollback_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_mutex_init(&atm_status_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_mutex_init(&generation_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_mutex_init(&investment_threads_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
}

Bank::~Bank() {
    // Delete all accounts
    for (auto& pair : accounts) {
        delete pair.second;
    }
    accounts.clear();

    pthread_mutex_destroy(&bank_balance_mutex);
    pthread_mutex_destroy(&snapshots_mutex);
    pthread_mutex_destroy(&pending_close_mutex);
    pthread_mutex_destroy(&pending_rollback_mutex);
    pthread_mutex_destroy(&atm_status_mutex);
    pthread_mutex_destroy(&generation_mutex);
    pthread_mutex_destroy(&investment_threads_mutex);
}

Bank* Bank::getInstance() {
    if (instance == nullptr) {
        instance = new Bank();
    }
    return instance;
}

void Bank::destroyInstance() {
    if (instance != nullptr) {
        delete instance;
        instance = nullptr;
    }
}

RWLock& Bank::getAccountsLock() {
    return accounts_lock;
}

Account* Bank::getAccount(int id) {
    auto it = accounts.find(id);
    if (it != accounts.end()) {
        return it->second;
    }
    return nullptr;
}

bool Bank::accountExists(int id) {
    return accounts.find(id) != accounts.end();
}

bool Bank::createAccount(int id, const std::string& password, int ils, int usd) {
    if (accounts.find(id) != accounts.end()) {
        return false;
    }
    accounts[id] = new Account(id, password, ils, usd);
    return true;
}

bool Bank::deleteAccount(int id) {
    auto it = accounts.find(id);
    if (it == accounts.end()) {
        return false;
    }
    delete it->second;
    accounts.erase(it);
    return true;
}

std::vector<int> Bank::getAccountIds() {
    std::vector<int> ids;
    for (const auto& pair : accounts) {
        ids.push_back(pair.first);
    }
    return ids;
}

std::vector<AccountSnapshot> Bank::getAccountSnapshots() {
    std::vector<AccountSnapshot> snapshots;

    // Lock accounts map to prevent creation/deletion during snapshot
    accounts_lock.readLock();

    // First pass: acquire read locks on ALL accounts
    // This creates a consistent point-in-time snapshot
    for (auto& pair : accounts) {
        pair.second->lock.readLock();
    }

    // Second pass: copy all data while holding all locks
    // This guarantees consistency - no transfers can be in-flight
    for (auto& pair : accounts) {
        Account* acc = pair.second;
        AccountSnapshot snap;
        snap.id = acc->id;
        snap.password = acc->password;
        snap.balance_ils = acc->balance_ils;
        snap.balance_usd = acc->balance_usd;
        snapshots.push_back(snap);
    }

    // Third pass: release all account locks
    for (auto& pair : accounts) {
        pair.second->lock.readUnlock();
    }

    accounts_lock.readUnlock();

    return snapshots;
}

void Bank::addCommission(int ils, int usd) {
    pthread_mutex_lock(&bank_balance_mutex);
    bank_ils += ils;
    bank_usd += usd;
    pthread_mutex_unlock(&bank_balance_mutex);
}

void Bank::getBankBalance(int& ils, int& usd) {
    pthread_mutex_lock(&bank_balance_mutex);
    ils = bank_ils;
    usd = bank_usd;
    pthread_mutex_unlock(&bank_balance_mutex);
}

void Bank::saveSnapshot() {
    pthread_mutex_lock(&snapshots_mutex);

    Snapshot snapshot;
    // We need read lock on accounts to take snapshot
    // This should be called while holding read lock on accounts_lock

    for (const auto& pair : accounts) {
        Account* acc = pair.second;
        // Account should be read-locked by caller during status print
        snapshot.accounts[pair.first] = {{acc->balance_ils, acc->balance_usd}, acc->password};
    }

    snapshots.push_back(snapshot);
    if (snapshots.size() > MAX_SNAPSHOTS) {
        snapshots.pop_front();
    }

    pthread_mutex_unlock(&snapshots_mutex);
}

void Bank::saveSnapshot(const std::vector<AccountSnapshot>& accountSnapshots) {
    pthread_mutex_lock(&snapshots_mutex);

    Snapshot snapshot;
    for (const auto& acc : accountSnapshots) {
        snapshot.accounts[acc.id] = {{acc.balance_ils, acc.balance_usd}, acc.password};
    }

    snapshots.push_back(snapshot);
    if (snapshots.size() > MAX_SNAPSHOTS) {
        snapshots.pop_front();
    }

    pthread_mutex_unlock(&snapshots_mutex);
}

bool Bank::rollback(int iterations) {
    pthread_mutex_lock(&snapshots_mutex);

    if (iterations <= 0 || iterations > (int)snapshots.size()) {
        pthread_mutex_unlock(&snapshots_mutex);
        return false;
    }

    // Get the snapshot from iterations ago
    int index = snapshots.size() - iterations - 1;
    if (index < 0) {
        pthread_mutex_unlock(&snapshots_mutex);
        return false;
    }

    Snapshot& snapshot = snapshots[index];

    // Need write lock on accounts_lock - caller should have it
    // Delete current accounts
    for (auto& pair : accounts) {
        delete pair.second;
    }
    accounts.clear();

    // Restore from snapshot
    for (const auto& pair : snapshot.accounts) {
        int id = pair.first;
        int ils = pair.second.first.first;
        int usd = pair.second.first.second;
        std::string pass = pair.second.second;
        accounts[id] = new Account(id, pass, ils, usd);
    }

    // Remove snapshots after the restored point
    while (snapshots.size() > (size_t)(index + 1)) {
        snapshots.pop_back();
    }

    pthread_mutex_unlock(&snapshots_mutex);

    // Increment generation to invalidate pending investments
    pthread_mutex_lock(&generation_mutex);
    generation++;
    pthread_mutex_unlock(&generation_mutex);

    return true;
}

void Bank::requestCloseATM(int source_atm_id, int target_atm_id) {
    pthread_mutex_lock(&pending_close_mutex);
    pending_close_atm.push_back({source_atm_id, target_atm_id});
    pthread_mutex_unlock(&pending_close_mutex);
}

std::vector<std::pair<int, int>> Bank::getPendingCloseATM() {
    pthread_mutex_lock(&pending_close_mutex);
    std::vector<std::pair<int, int>> result = pending_close_atm;
    pthread_mutex_unlock(&pending_close_mutex);
    return result;
}

void Bank::clearPendingCloseATM() {
    pthread_mutex_lock(&pending_close_mutex);
    pending_close_atm.clear();
    pthread_mutex_unlock(&pending_close_mutex);
}

void Bank::requestRollback(int atm_id, int iterations) {
    pthread_mutex_lock(&pending_rollback_mutex);
    has_pending_rollback = true;
    rollback_atm_id = atm_id;
    rollback_iterations = iterations;
    pthread_mutex_unlock(&pending_rollback_mutex);
}

bool Bank::hasPendingRollback() {
    pthread_mutex_lock(&pending_rollback_mutex);
    bool result = has_pending_rollback;
    pthread_mutex_unlock(&pending_rollback_mutex);
    return result;
}

void Bank::getPendingRollback(int& atm_id, int& iterations) {
    pthread_mutex_lock(&pending_rollback_mutex);
    atm_id = rollback_atm_id;
    iterations = rollback_iterations;
    pthread_mutex_unlock(&pending_rollback_mutex);
}

void Bank::clearPendingRollback() {
    pthread_mutex_lock(&pending_rollback_mutex);
    has_pending_rollback = false;
    pthread_mutex_unlock(&pending_rollback_mutex);
}

void Bank::setATMClosed(int atm_id, bool closed) {
    pthread_mutex_lock(&atm_status_mutex);
    atm_closed[atm_id] = closed;
    pthread_mutex_unlock(&atm_status_mutex);
}

bool Bank::isATMClosed(int atm_id) {
    pthread_mutex_lock(&atm_status_mutex);
    auto it = atm_closed.find(atm_id);
    bool result = (it != atm_closed.end()) && it->second;
    pthread_mutex_unlock(&atm_status_mutex);
    return result;
}

bool Bank::atmExists(int atm_id) {
    pthread_mutex_lock(&atm_status_mutex);
    auto it = atm_closed.find(atm_id);
    bool result = (it != atm_closed.end());
    pthread_mutex_unlock(&atm_status_mutex);
    return result;
}

void Bank::initATM(int atm_id) {
    pthread_mutex_lock(&atm_status_mutex);
    atm_closed[atm_id] = false;
    pthread_mutex_unlock(&atm_status_mutex);
}

int Bank::getGeneration() {
    pthread_mutex_lock(&generation_mutex);
    int result = generation;
    pthread_mutex_unlock(&generation_mutex);
    return result;
}

void Bank::registerInvestmentThread(pthread_t thread) {
    pthread_mutex_lock(&investment_threads_mutex);
    investment_threads.push_back(thread);
    pthread_mutex_unlock(&investment_threads_mutex);
}

void Bank::waitForInvestments() {
    pthread_mutex_lock(&investment_threads_mutex);
    std::vector<pthread_t> threads_to_join = investment_threads;
    investment_threads.clear();
    pthread_mutex_unlock(&investment_threads_mutex);

    for (pthread_t thread : threads_to_join) {
        pthread_join(thread, nullptr);
    }
}
