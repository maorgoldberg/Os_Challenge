#ifndef TIMING_HPP
#define TIMING_HPP

// When FAST_TEST is defined, all sleeps are reduced to 1ms
// This allows tests to run quickly while maintaining proper ordering

#ifdef FAST_TEST
    #define ATM_SLEEP_BEFORE_US     1000    // 1ms
    #define ATM_SLEEP_AFTER_S       0       // 0s
    #define ATM_SLEEP_AFTER_US      1000    // 1ms per command
    #define COMMISSION_SLEEP_S      0       // 0s
    #define COMMISSION_SLEEP_US     100000  // 100ms between commissions (rarely fires, only for long tests)
    #define STATUS_SLEEP_US         5000    // 5ms
    #define INVEST_SLEEP_MULT       1000    // 1ms per "second"
#else
    #define ATM_SLEEP_BEFORE_US     100000  // 100ms
    #define ATM_SLEEP_AFTER_S       1       // 1s
    #define ATM_SLEEP_AFTER_US      100000  // 100ms
    #define COMMISSION_SLEEP_S      3       // 3s
    #define COMMISSION_SLEEP_US     0       // 0
    #define STATUS_SLEEP_US         500000  // 500ms
    #define INVEST_SLEEP_MULT       1000000 // 1s per second
#endif

#endif // TIMING_HPP
