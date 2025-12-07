#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <pthread.h>
#include <fstream>
#include <string>

// Thread-safe Logger singleton for writing to log.txt
class Logger {
private:
    static Logger* instance;
    std::ofstream logFile;
    pthread_mutex_t log_mutex;

    Logger();

public:
    ~Logger();

    static Logger* getInstance();
    static void destroyInstance();

    void log(const std::string& message);

    // Prevent copying
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
};

#endif // LOGGER_HPP
