#ifndef RWLOCK_HPP
#define RWLOCK_HPP

#include <pthread.h>

// Custom Readers-Writers Lock with Writer Priority
// Implements using only pthread_mutex_t and pthread_cond_t (pthread_rwlock_t is forbidden)
class RWLock {
private:
    pthread_mutex_t mutex;
    pthread_cond_t readers_cond;
    pthread_cond_t writers_cond;

    int active_readers;
    int waiting_readers;
    int active_writers;
    int waiting_writers;

public:
    RWLock();
    ~RWLock();

    void readLock();
    void readUnlock();
    void writeLock();
    void writeUnlock();

    // Prevent copying
    RWLock(const RWLock&) = delete;
    RWLock& operator=(const RWLock&) = delete;
};

#endif // RWLOCK_HPP
