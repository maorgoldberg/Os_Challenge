#include "Logger.hpp"
#include <cstdio>
#include <cstdlib>

Logger* Logger::instance = nullptr;

Logger::Logger() {
    if (pthread_mutex_init(&log_mutex, nullptr) != 0) {
        perror("Bank error: pthread_mutex_init failed");
        exit(1);
    }
    logFile.open("log.txt", std::ios::out | std::ios::trunc);
    if (!logFile.is_open()) {
        perror("Bank error: open failed");
        exit(1);
    }
}

Logger::~Logger() {
    if (logFile.is_open()) {
        logFile.close();
    }
    pthread_mutex_destroy(&log_mutex);
}

Logger* Logger::getInstance() {
    if (instance == nullptr) {
        instance = new Logger();
    }
    return instance;
}

void Logger::destroyInstance() {
    if (instance != nullptr) {
        delete instance;
        instance = nullptr;
    }
}

void Logger::log(const std::string& message) {
    pthread_mutex_lock(&log_mutex);
    logFile << message << std::endl;
    logFile.flush();
    pthread_mutex_unlock(&log_mutex);
}
