#include "VIPQueue.hpp"
#include <cstdio>
#include <cstdlib>

VIPQueue* VIPQueue::instance = nullptr;

VIPQueue::VIPQueue() : shutdown(false) {
    if (pthread_mutex_init(&mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_cond_init(&cond, nullptr) != 0) {
        perror("Bank error: pthread_cond_init failed");
        exit(1);
    }
}

VIPQueue::~VIPQueue() {
    pthread_mutex_destroy(&mutex);
    pthread_cond_destroy(&cond);
}

VIPQueue* VIPQueue::getInstance() {
    if (instance == nullptr) {
        instance = new VIPQueue();
    }
    return instance;
}

void VIPQueue::destroyInstance() {
    if (instance != nullptr) {
        delete instance;
        instance = nullptr;
    }
}

void VIPQueue::push(const Command& cmd) {
    pthread_mutex_lock(&mutex);
    queue.push(cmd);
    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);
}

Command VIPQueue::pop() {
    pthread_mutex_lock(&mutex);

    while (queue.empty() && !shutdown) {
        pthread_cond_wait(&cond, &mutex);
    }

    if (queue.empty()) {
        // Shutdown signaled and queue is empty
        pthread_mutex_unlock(&mutex);
        Command invalid;
        invalid.type = CMD_INVALID;
        return invalid;
    }

    Command cmd = queue.top();
    queue.pop();
    pthread_mutex_unlock(&mutex);
    return cmd;
}

bool VIPQueue::isShutdown() {
    pthread_mutex_lock(&mutex);
    bool result = shutdown;
    pthread_mutex_unlock(&mutex);
    return result;
}

void VIPQueue::signalShutdown() {
    pthread_mutex_lock(&mutex);
    shutdown = true;
    pthread_cond_broadcast(&cond);
    pthread_mutex_unlock(&mutex);
}

bool VIPQueue::isEmpty() {
    pthread_mutex_lock(&mutex);
    bool result = queue.empty();
    pthread_mutex_unlock(&mutex);
    return result;
}
