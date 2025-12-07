#ifndef VIPQUEUE_HPP
#define VIPQUEUE_HPP

#include "Command.hpp"
#include <queue>
#include <vector>
#include <pthread.h>

// Comparator for priority queue - higher priority first
struct CommandComparator {
    bool operator()(const Command& a, const Command& b) const {
        return a.vip_priority < b.vip_priority;  // Higher priority should come first
    }
};

// Thread-safe priority queue for VIP commands
class VIPQueue {
private:
    static VIPQueue* instance;

    std::priority_queue<Command, std::vector<Command>, CommandComparator> queue;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    bool shutdown;

    VIPQueue();

public:
    ~VIPQueue();

    static VIPQueue* getInstance();
    static void destroyInstance();

    void push(const Command& cmd);
    Command pop();  // Blocks until command available or shutdown
    bool isShutdown();
    void signalShutdown();
    bool isEmpty();

    // Prevent copying
    VIPQueue(const VIPQueue&) = delete;
    VIPQueue& operator=(const VIPQueue&) = delete;
};

#endif // VIPQUEUE_HPP
