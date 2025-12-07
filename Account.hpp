#ifndef ACCOUNT_HPP
#define ACCOUNT_HPP

#include "RWLock.hpp"
#include <string>

class Account {
public:
    int id;
    std::string password;
    int balance_ils;
    int balance_usd;
    RWLock lock;

    Account(int id, const std::string& password, int ils, int usd);
    ~Account();

    // Prevent copying (RWLock is not copyable)
    Account(const Account&) = delete;
    Account& operator=(const Account&) = delete;
};

#endif // ACCOUNT_HPP
