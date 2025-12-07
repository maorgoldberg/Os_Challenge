#include "RWLock.hpp"
#include <cstdio>
#include <cstdlib>

RWLock::RWLock() : active_readers(0), waiting_readers(0),
                   active_writers(0), waiting_writers(0) {
    if (pthread_mutex_init(&mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    if (pthread_cond_init(&readers_cond, nullptr) != 0) {
        perror("Bank error: pthread_cond_init failed");
        exit(1);
    }
    if (pthread_cond_init(&writers_cond, nullptr) != 0) {
        perror("Bank error: pthread_cond_init failed");
        exit(1);
    }
}

RWLock::~RWLock() {
    pthread_mutex_destroy(&mutex);
    pthread_cond_destroy(&readers_cond);
    pthread_cond_destroy(&writers_cond);
}

void RWLock::readLock() {
    pthread_mutex_lock(&mutex);
    waiting_readers++;
    // Readers wait if there's an active writer OR waiting writers (writer priority)
    while (active_writers > 0 || waiting_writers > 0) {
        pthread_cond_wait(&readers_cond, &mutex);
    }
    waiting_readers--;
    active_readers++;
    pthread_mutex_unlock(&mutex);
}

void RWLock::readUnlock() {
    pthread_mutex_lock(&mutex);
    active_readers--;
    // If no more readers, signal waiting writers
    if (active_readers == 0 && waiting_writers > 0) {
        pthread_cond_signal(&writers_cond);
    }
    pthread_mutex_unlock(&mutex);
}

void RWLock::writeLock() {
    pthread_mutex_lock(&mutex);
    waiting_writers++;
    // Writers wait if there are active readers OR an active writer
    while (active_readers > 0 || active_writers > 0) {
        pthread_cond_wait(&writers_cond, &mutex);
    }
    waiting_writers--;
    active_writers++;
    pthread_mutex_unlock(&mutex);
}

void RWLock::writeUnlock() {
    pthread_mutex_lock(&mutex);
    active_writers--;
    // Signal waiting writers first (writer priority), else broadcast to readers
    if (waiting_writers > 0) {
        pthread_cond_signal(&writers_cond);
    } else if (waiting_readers > 0) {
        pthread_cond_broadcast(&readers_cond);
    }
    pthread_mutex_unlock(&mutex);
}
