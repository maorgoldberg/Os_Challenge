#include "Bank.hpp"
#include "Logger.hpp"
#include "ATM.hpp"
#include "VIPQueue.hpp"
#include "Command.hpp"
#include "Timing.hpp"
#include <iostream>
#include <sstream>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <unistd.h>
#include <pthread.h>

// Global shutdown flag for background threads
static bool shutdown_requested = false;
static pthread_mutex_t shutdown_mutex = PTHREAD_MUTEX_INITIALIZER;

bool isShutdownRequested() {
    pthread_mutex_lock(&shutdown_mutex);
    bool result = shutdown_requested;
    pthread_mutex_unlock(&shutdown_mutex);
    return result;
}

void requestShutdown() {
    pthread_mutex_lock(&shutdown_mutex);
    shutdown_requested = true;
    pthread_mutex_unlock(&shutdown_mutex);
}

// VIP thread function
void* vipThreadFunc(void* arg) {
    VIPQueue* queue = VIPQueue::getInstance();

    while (true) {
        Command cmd = queue->pop();

        if (cmd.type == CMD_INVALID) {
            // Check if shutdown and queue is empty
            if (queue->isShutdown() && queue->isEmpty()) {
                break;
            }
            continue;
        }

        // Execute VIP command immediately (no timing)
        executeCommand(cmd, true);
    }

    return nullptr;
}

// Commission thread function
void* commissionThreadFunc(void* arg) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    srand(time(nullptr));

    while (!isShutdownRequested()) {
        if (COMMISSION_SLEEP_S > 0) sleep(COMMISSION_SLEEP_S);
        if (COMMISSION_SLEEP_US > 0) usleep(COMMISSION_SLEEP_US);

        if (isShutdownRequested()) {
            break;
        }

        // Get all account IDs
        bank->getAccountsLock().readLock();
        std::vector<int> ids = bank->getAccountIds();
        bank->getAccountsLock().readUnlock();

        // Charge commission on each account
        for (int id : ids) {
            bank->getAccountsLock().readLock();
            Account* acc = bank->getAccount(id);

            if (acc == nullptr) {
                bank->getAccountsLock().readUnlock();
                continue;
            }

            acc->lock.writeLock();
            bank->getAccountsLock().readUnlock();

            // Random percentage 1-5%
            int pct = (rand() % 5) + 1;
            int fee_ils = acc->balance_ils * pct / 100;
            int fee_usd = acc->balance_usd * pct / 100;

            acc->balance_ils -= fee_ils;
            acc->balance_usd -= fee_usd;

            acc->lock.writeUnlock();

            // Add to bank's commission
            bank->addCommission(fee_ils, fee_usd);

            // Log commission
            std::ostringstream oss;
            oss << "Bank: commissions of " << pct << " % were charged, bank gained "
                << fee_ils << " ILS and " << fee_usd << " USD from account " << id;
            logger->log(oss.str());
        }
    }

    return nullptr;
}

// Status printer thread function
void* statusPrinterThreadFunc(void* arg) {
    Bank* bank = Bank::getInstance();
    Logger* logger = Logger::getInstance();

    while (!isShutdownRequested()) {
        usleep(STATUS_SLEEP_US);

        if (isShutdownRequested()) {
            break;
        }

        // Get atomic snapshots - NO locks held during printing!
        std::vector<AccountSnapshot> snapshots = bank->getAccountSnapshots();

        // Clear screen and print
        printf("\033[2J");
        printf("\033[1;1H");
        printf("Current Bank Status\n");

        for (const auto& snap : snapshots) {
            printf("Account %d: Balance %d ILS %d USD, Account Password - %s\n",
                   snap.id, snap.balance_ils, snap.balance_usd, snap.password.c_str());
        }

        int bank_ils, bank_usd;
        bank->getBankBalance(bank_ils, bank_usd);
        printf("The Bank has %d ILS %d USD\n", bank_ils, bank_usd);

        // Save snapshot using captured data
        bank->saveSnapshot(snapshots);

        // Process pending Close ATM requests
        std::vector<std::pair<int, int>> closeRequests = bank->getPendingCloseATM();
        bank->clearPendingCloseATM();

        for (const auto& req : closeRequests) {
            int source_atm = req.first;
            int target_atm = req.second;

            if (!bank->isATMClosed(target_atm)) {
                bank->setATMClosed(target_atm, true);
                std::ostringstream oss;
                oss << "Bank: ATM " << source_atm << " closed " << target_atm << " successfully";
                logger->log(oss.str());
            }
        }

        // Process pending Rollback request
        if (bank->hasPendingRollback()) {
            int atm_id, iterations;
            bank->getPendingRollback(atm_id, iterations);
            bank->clearPendingRollback();

            bank->getAccountsLock().writeLock();
            bool success = bank->rollback(iterations);
            bank->getAccountsLock().writeUnlock();

            if (success) {
                std::ostringstream oss;
                oss << atm_id << ": Rollback to " << iterations << " bank iterations ago was completed successfully";
                logger->log(oss.str());
            }
        }
    }

    return nullptr;
}

int main(int argc, char* argv[]) {
    // Validate arguments
    if (argc < 3) {
        fprintf(stderr, "Bank error: illegal arguments\n");
        return 1;
    }

    int num_vip_threads = atoi(argv[1]);
    if (num_vip_threads < 0) {
        fprintf(stderr, "Bank error: illegal arguments\n");
        return 1;
    }

    int num_atms = argc - 2;

    // Initialize singletons
    Bank* bank = Bank::getInstance();
    Logger::getInstance();
    VIPQueue* vipQueue = VIPQueue::getInstance();

    // Initialize ATM status
    for (int i = 1; i <= num_atms; i++) {
        bank->initATM(i);
    }

    // Create ATM threads
    std::vector<pthread_t> atm_threads(num_atms);
    for (int i = 0; i < num_atms; i++) {
        ATMData* data = new ATMData();
        data->atm_id = i + 1;
        data->filename = argv[i + 2];

        if (pthread_create(&atm_threads[i], nullptr, atmThreadFunc, data) != 0) {
            perror("Bank error: pthread_create failed");
            exit(1);
        }
    }

    // Create VIP threads
    std::vector<pthread_t> vip_threads(num_vip_threads);
    for (int i = 0; i < num_vip_threads; i++) {
        if (pthread_create(&vip_threads[i], nullptr, vipThreadFunc, nullptr) != 0) {
            perror("Bank error: pthread_create failed");
            exit(1);
        }
    }

    // Create commission thread
    pthread_t commission_thread;
    if (pthread_create(&commission_thread, nullptr, commissionThreadFunc, nullptr) != 0) {
        perror("Bank error: pthread_create failed");
        exit(1);
    }

    // Create status printer thread
    pthread_t status_printer_thread;
    if (pthread_create(&status_printer_thread, nullptr, statusPrinterThreadFunc, nullptr) != 0) {
        perror("Bank error: pthread_create failed");
        exit(1);
    }

    // Wait for all ATM threads to finish
    for (int i = 0; i < num_atms; i++) {
        pthread_join(atm_threads[i], nullptr);
    }

    // Give background threads (especially commission) time to complete at least one cycle
    // This is needed in FAST_TEST mode where ATMs finish very quickly
#ifdef FAST_TEST
    usleep(COMMISSION_SLEEP_US + 10000);  // Wait slightly longer than commission interval
#endif

    // Signal VIP queue shutdown
    vipQueue->signalShutdown();

    // Wait for VIP threads to finish
    for (int i = 0; i < num_vip_threads; i++) {
        pthread_join(vip_threads[i], nullptr);
    }

    // Signal background threads to shutdown
    requestShutdown();

    // Wait for background threads
    pthread_join(commission_thread, nullptr);
    pthread_join(status_printer_thread, nullptr);

    // Wait for all investment threads to complete
    bank->waitForInvestments();

    // Print final status using atomic snapshots
    std::vector<AccountSnapshot> finalSnapshots = bank->getAccountSnapshots();

    printf("\033[2J");
    printf("\033[1;1H");
    printf("Current Bank Status\n");

    for (const auto& snap : finalSnapshots) {
        printf("Account %d: Balance %d ILS %d USD, Account Password - %s\n",
               snap.id, snap.balance_ils, snap.balance_usd, snap.password.c_str());
    }

    int bank_ils, bank_usd;
    bank->getBankBalance(bank_ils, bank_usd);
    printf("The Bank has %d ILS %d USD\n", bank_ils, bank_usd);

    // Cleanup
    VIPQueue::destroyInstance();
    Logger::destroyInstance();
    Bank::destroyInstance();

    return 0;
}
