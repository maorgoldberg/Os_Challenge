#include "Account.hpp"

Account::Account(int id, const std::string& password, int ils, int usd)
    : id(id), password(password), balance_ils(ils), balance_usd(usd) {
}

Account::~Account() {
}
