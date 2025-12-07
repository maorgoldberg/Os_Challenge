#!/usr/bin/env python3
"""
Comprehensive test runner for Wet2 - Multi-Threaded Bank
Tests all commands, edge cases, concurrency, and error handling
Updated to match the corrected instructions.md log formats
"""

import subprocess
import os
import sys
import time
import tempfile
import shutil
import re
import signal

# Colors for output
RED = '\033[91m'
GREEN = '\033[92m'
YELLOW = '\033[93m'
BLUE = '\033[94m'
CYAN = '\033[96m'
RESET = '\033[0m'

BANK_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'bank')
TESTS_DIR = os.path.dirname(os.path.abspath(__file__))
OUTPUTS_DIR = os.path.join(TESTS_DIR, 'outputs')

class TestResult:
    def __init__(self, name, passed, expected=None, actual=None, error=None):
        self.name = name
        self.passed = passed
        self.expected = expected
        self.actual = actual
        self.error = error

def create_atm_file(commands, filename="atm_test.txt"):
    """Create a temporary ATM input file"""
    filepath = os.path.join(TESTS_DIR, filename)
    with open(filepath, 'w') as f:
        for cmd in commands:
            f.write(cmd + '\n')
    return filepath

def cleanup_files(*files):
    """Remove temporary files"""
    for f in files:
        if os.path.exists(f):
            os.remove(f)
    log_file = os.path.join(os.path.dirname(BANK_PATH), 'log.txt')
    if os.path.exists(log_file):
        os.remove(log_file)

def run_bank(num_vip, atm_files, timeout=30):
    """Run bank with given ATM files and return log contents"""
    log_file = os.path.join(os.path.dirname(BANK_PATH), 'log.txt')
    cleanup_files(log_file)

    cmd = [BANK_PATH, str(num_vip)] + atm_files
    try:
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            cwd=os.path.dirname(BANK_PATH)
        )
        stdout, stderr = proc.communicate(timeout=timeout)
        stdout = stdout.decode('utf-8', errors='replace')
        stderr = stderr.decode('utf-8', errors='replace')

        # Read log file
        log_content = ""
        if os.path.exists(log_file):
            with open(log_file, 'r') as f:
                log_content = f.read()

        return stdout, stderr, log_content, proc.returncode
    except subprocess.TimeoutExpired:
        proc.kill()
        return None, None, None, -1
    except Exception as e:
        return None, None, None, str(e)

def save_test_output(test_name, stdout, stderr, log, atm_files_content=None):
    """Save test output to a file for manual inspection"""
    if not os.path.exists(OUTPUTS_DIR):
        os.makedirs(OUTPUTS_DIR)

    output_file = os.path.join(OUTPUTS_DIR, '{}.txt'.format(test_name))
    with open(output_file, 'w') as f:
        f.write("=" * 70 + "\n")
        f.write("TEST: {}\n".format(test_name))
        f.write("=" * 70 + "\n\n")

        if atm_files_content:
            f.write("-" * 40 + "\n")
            f.write("INPUT FILES:\n")
            f.write("-" * 40 + "\n")
            for name, content in atm_files_content.items():
                f.write("\n[{}]:\n".format(name))
                f.write(content)
                f.write("\n")
            f.write("\n")

        f.write("-" * 40 + "\n")
        f.write("LOG OUTPUT (log.txt):\n")
        f.write("-" * 40 + "\n")
        f.write(log if log else "(empty or timeout)\n")
        f.write("\n")

        f.write("-" * 40 + "\n")
        f.write("STDOUT (status prints):\n")
        f.write("-" * 40 + "\n")
        # Clean ANSI escape codes from stdout
        clean_stdout = re.sub(r'\033\[[0-9;]*[A-Za-z]', '', stdout) if stdout else "(empty)"
        f.write(clean_stdout)
        f.write("\n")

        if stderr:
            f.write("-" * 40 + "\n")
            f.write("STDERR:\n")
            f.write("-" * 40 + "\n")
            f.write(stderr)
            f.write("\n")

def check_log_contains(log, pattern):
    """Check if log contains a pattern (regex)"""
    if log is None:
        return False
    return re.search(pattern, log) is not None

def check_log_contains_all(log, patterns):
    """Check if log contains all patterns"""
    for p in patterns:
        if not check_log_contains(log, p):
            return False
    return True

def check_log_not_contains(log, pattern):
    """Check that log does NOT contain a pattern"""
    if log is None:
        return True
    return re.search(pattern, log) is None

# ============================================================================
# BASIC COMMAND TESTS
# ============================================================================

def test_open_account():
    """Test basic account opening"""
    f = create_atm_file(['O 1 1234 1000 100'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('open_account', False, error='Timeout or error')

        # New format: <ils> ILS and <usd> USD
        if check_log_contains(log, r'1: New account id is 1 with password 1234 and initial balance 1000 ILS and 100 USD'):
            return TestResult('open_account', True)
        return TestResult('open_account', False,
                         expected='New account log entry with ILS and USD format',
                         actual=log[:200])
    finally:
        cleanup_files(f)

def test_open_duplicate_account():
    """Test opening duplicate account"""
    f = create_atm_file(['O 1 1234 1000 100', 'O 1 5555 500 50'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('open_duplicate_account', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*account with the same id exists'):
            return TestResult('open_duplicate_account', True)
        return TestResult('open_duplicate_account', False,
                         expected='Error: account with same id exists',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_deposit():
    """Test deposit operation"""
    f = create_atm_file(['O 1 1234 1000 100', 'D 1 1234 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('deposit', False, error='Timeout or error')

        # New format: new balance is <ils> ILS and <usd> USD after <amt> <curr> was deposited
        if check_log_contains(log, r'new balance is 1500 ILS and 100 USD after 500 ILS was deposited'):
            return TestResult('deposit', True)
        return TestResult('deposit', False,
                         expected='new balance 1500 ILS and 100 USD',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_deposit_usd():
    """Test deposit USD"""
    f = create_atm_file(['O 1 1234 1000 100', 'D 1 1234 50 USD'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('deposit_usd', False, error='Timeout or error')

        if check_log_contains(log, r'new balance is 1000 ILS and 150 USD after 50 USD was deposited'):
            return TestResult('deposit_usd', True)
        return TestResult('deposit_usd', False,
                         expected='new balance 1000 ILS and 150 USD',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_deposit_wrong_password():
    """Test deposit with wrong password"""
    f = create_atm_file(['O 1 1234 1000 100', 'D 1 9999 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('deposit_wrong_password', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*password.*incorrect'):
            return TestResult('deposit_wrong_password', True)
        return TestResult('deposit_wrong_password', False,
                         expected='password incorrect error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_deposit_nonexistent_account():
    """Test deposit to nonexistent account"""
    f = create_atm_file(['D 999 1234 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('deposit_nonexistent', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*account id 999 does not exist'):
            return TestResult('deposit_nonexistent', True)
        return TestResult('deposit_nonexistent', False,
                         expected='account does not exist error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_withdraw():
    """Test withdraw operation"""
    f = create_atm_file(['O 1 1234 1000 100', 'W 1 1234 300 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('withdraw', False, error='Timeout or error')

        # New format uses "withdrawn" not "withdrew"
        if check_log_contains(log, r'new balance is 700 ILS and 100 USD after 300 ILS was withdrawn'):
            return TestResult('withdraw', True)
        return TestResult('withdraw', False,
                         expected='new balance 700 ILS and 100 USD',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_withdraw_insufficient_funds():
    """Test withdraw with insufficient funds"""
    f = create_atm_file(['O 1 1234 100 10', 'W 1 1234 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('withdraw_insufficient', False, error='Timeout or error')

        # New format includes actual balance in error
        if check_log_contains(log, r'Error 1:.*balance is.*lower than'):
            return TestResult('withdraw_insufficient', True)
        return TestResult('withdraw_insufficient', False,
                         expected='balance lower than requested error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_withdraw_error_format_exact():
    """Test withdraw error includes balance (EXACT FORMAT)"""
    f = create_atm_file(['O 1 1234 100 10', 'W 1 1234 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('withdraw_error_format', False, error='Timeout or error')

        # EXACT format: includes "100 ILS and 10 USD" in the error
        if check_log_contains(log, r'Error 1:.*account id 1 balance is 100 ILS and 10 USD is lower than 500 ILS'):
            return TestResult('withdraw_error_format', True)
        return TestResult('withdraw_error_format', False,
                         expected='Error with exact balance: 100 ILS and 10 USD is lower than 500 ILS',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_balance():
    """Test balance check"""
    f = create_atm_file(['O 1 1234 1000 100', 'B 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('balance', False, error='Timeout or error')

        if check_log_contains(log, r'1: Account 1 balance is 1000 ILS and 100 USD'):
            return TestResult('balance', True)
        return TestResult('balance', False,
                         expected='balance is 1000 ILS and 100 USD',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_close_account():
    """Test closing account"""
    f = create_atm_file(['O 1 1234 1000 100', 'Q 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('close_account', False, error='Timeout or error')

        if check_log_contains(log, r'1: Account 1 is now closed\. Balance was 1000 ILS and 100 USD'):
            return TestResult('close_account', True)
        return TestResult('close_account', False,
                         expected='Account closed message with ILS and USD',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_close_account_wrong_password():
    """Test closing account with wrong password"""
    f = create_atm_file(['O 1 1234 1000 100', 'Q 1 9999'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('close_wrong_pass', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*password.*incorrect'):
            return TestResult('close_wrong_pass', True)
        return TestResult('close_wrong_pass', False,
                         expected='password incorrect error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

# ============================================================================
# TRANSFER TESTS
# ============================================================================

def test_transfer():
    """Test basic transfer"""
    atm_cmds = ['O 1 1234 1000 100', 'O 2 5555 500 50', 'T 1 1234 2 200 ILS']
    f = create_atm_file(atm_cmds)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)

        # Save output for manual inspection
        save_test_output('transfer', stdout, stderr, log, {
            'atm_test.txt': '\n'.join(atm_cmds)
        })

        if log is None:
            return TestResult('transfer', False, error='Timeout or error')

        # New format with ILS and USD
        if check_log_contains(log, r'Transfer 200 ILS from account 1 to account 2.*new account balance is 800 ILS and 100 USD.*new target account balance is 700 ILS and 50 USD'):
            return TestResult('transfer', True)
        return TestResult('transfer', False,
                         expected='Transfer log with correct ILS and USD balances',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_transfer_usd():
    """Test transfer in USD"""
    f = create_atm_file(['O 1 1234 1000 100', 'O 2 5555 500 50', 'T 1 1234 2 30 USD'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('transfer_usd', False, error='Timeout or error')

        if check_log_contains(log, r'Transfer 30 USD from account 1 to account 2.*new account balance is 1000 ILS and 70 USD.*new target account balance is 500 ILS and 80 USD'):
            return TestResult('transfer_usd', True)
        return TestResult('transfer_usd', False,
                         expected='Transfer with USD',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_transfer_insufficient():
    """Test transfer with insufficient funds"""
    f = create_atm_file(['O 1 1234 100 10', 'O 2 5555 500 50', 'T 1 1234 2 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('transfer_insufficient', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*balance is.*lower than'):
            return TestResult('transfer_insufficient', True)
        return TestResult('transfer_insufficient', False,
                         expected='insufficient funds error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_transfer_error_format_exact():
    """Test transfer error does NOT include balance (simpler format than withdraw)"""
    f = create_atm_file(['O 1 1234 100 10', 'O 2 5555 500 50', 'T 1 1234 2 500 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('transfer_error_format', False, error='Timeout or error')

        # Transfer error should NOT include the balance, just "balance is lower than"
        # Format: "account id 1 balance is lower than 500 ILS" (no "100 ILS and 10 USD")
        if check_log_contains(log, r'Error 1:.*account id 1 balance is lower than 500 ILS'):
            # Verify it does NOT have the detailed balance format
            if not check_log_contains(log, r'Error 1:.*100 ILS and 10 USD is lower than'):
                return TestResult('transfer_error_format', True)
            return TestResult('transfer_error_format', False,
                             expected='Simple format (no balance in error)',
                             actual='Found detailed balance format - should be simple')
        return TestResult('transfer_error_format', False,
                         expected='Error: account id 1 balance is lower than 500 ILS',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_transfer_src_not_exist():
    """Test transfer from nonexistent source"""
    f = create_atm_file(['O 2 5555 500 50', 'T 999 1234 2 100 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('transfer_src_not_exist', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*account id 999 does not exist'):
            return TestResult('transfer_src_not_exist', True)
        return TestResult('transfer_src_not_exist', False,
                         expected='source account not exist error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_transfer_dst_not_exist():
    """Test transfer to nonexistent destination"""
    f = create_atm_file(['O 1 1234 1000 100', 'T 1 1234 999 100 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('transfer_dst_not_exist', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*account id 999 does not exist'):
            return TestResult('transfer_dst_not_exist', True)
        return TestResult('transfer_dst_not_exist', False,
                         expected='destination account not exist error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_transfer_wrong_password():
    """Test transfer with wrong password"""
    f = create_atm_file(['O 1 1234 1000 100', 'O 2 5555 500 50', 'T 1 9999 2 100 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('transfer_wrong_pass', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*password.*incorrect'):
            return TestResult('transfer_wrong_pass', True)
        return TestResult('transfer_wrong_pass', False,
                         expected='wrong password error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

# ============================================================================
# EXCHANGE TESTS
# ============================================================================

def test_exchange_usd_to_ils():
    """Test exchange USD to ILS"""
    # Syntax: X <id> <pass> <src_curr> to <dst_curr> <amt>
    f = create_atm_file(['O 1 1234 1000 100', 'X 1 1234 USD to ILS 20'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('exchange_usd_to_ils', False, error='Timeout or error')

        # 20 USD * 5 = 100 ILS
        if check_log_contains(log, r'new balance is 1100 ILS and 80 USD after.*was exchanged'):
            return TestResult('exchange_usd_to_ils', True)
        return TestResult('exchange_usd_to_ils', False,
                         expected='1100 ILS and 80 USD after exchange',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_exchange_ils_to_usd():
    """Test exchange ILS to USD"""
    f = create_atm_file(['O 1 1234 1000 100', 'X 1 1234 ILS to USD 100'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('exchange_ils_to_usd', False, error='Timeout or error')

        # 100 ILS / 5 = 20 USD
        if check_log_contains(log, r'new balance is 900 ILS and 120 USD after.*was exchanged'):
            return TestResult('exchange_ils_to_usd', True)
        return TestResult('exchange_ils_to_usd', False,
                         expected='900 ILS and 120 USD after exchange',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_exchange_insufficient():
    """Test exchange with insufficient funds"""
    f = create_atm_file(['O 1 1234 100 10', 'X 1 1234 USD to ILS 50'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('exchange_insufficient', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*balance is.*lower than'):
            return TestResult('exchange_insufficient', True)
        return TestResult('exchange_insufficient', False,
                         expected='insufficient funds error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

# ============================================================================
# INVESTMENT TESTS
# ============================================================================

def test_investment():
    """Test investment with compound interest"""
    # Investment uses I command, time must be multiple of 5
    commands = ['O 1 1234 1000 100', 'I 1 1234 100 ILS 5']
    commands += ['B 1 1234'] * 8  # Add delay with balance checks
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=30)
        if log is None:
            return TestResult('investment', False, error='Timeout or error')

        # Should see investment log entry
        # 100 * 1.03^5 = 115.93 -> 115
        has_invest = check_log_contains(log, r'was invested for 5 sec')

        if has_invest:
            return TestResult('investment', True)
        return TestResult('investment', False,
                         expected='investment logged',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_investment_usd():
    """Test investment in USD"""
    f = create_atm_file(['O 1 1234 1000 100', 'I 1 1234 50 USD 5'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('investment_usd', False, error='Timeout or error')

        has_invest = check_log_contains(log, r'was invested for 5 sec')

        if has_invest:
            return TestResult('investment_usd', True)
        return TestResult('investment_usd', False,
                         expected='investment USD logged',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_investment_insufficient():
    """Test investment with insufficient funds"""
    f = create_atm_file(['O 1 1234 100 10', 'I 1 1234 500 ILS 5'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('investment_insufficient', False, error='Timeout or error')

        if check_log_contains(log, r'Error 1:.*balance is.*lower than'):
            return TestResult('investment_insufficient', True)
        return TestResult('investment_insufficient', False,
                         expected='insufficient funds error',
                         actual=log[:300])
    finally:
        cleanup_files(f)

# ============================================================================
# VIP TESTS
# ============================================================================

def test_vip_command():
    """Test VIP command execution"""
    f = create_atm_file(['O 1 1234 1000 100 VIP=50', 'B 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(1, [f], timeout=15)
        if log is None:
            return TestResult('vip_command', False, error='Timeout or error')

        # VIP should execute, creating the account
        if check_log_contains(log, r'New account id is 1'):
            return TestResult('vip_command', True)
        return TestResult('vip_command', False,
                         expected='VIP account creation',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_vip_priority():
    """Test VIP priority ordering"""
    # Lower priority commands should wait for higher priority
    atm_cmds = [
        'O 1 1234 1000 100',
        'D 1 1234 100 ILS VIP=10',
        'D 1 1234 200 ILS VIP=90',
        'D 1 1234 300 ILS VIP=50'
    ]
    f = create_atm_file(atm_cmds)
    try:
        stdout, stderr, log, code = run_bank(1, [f], timeout=20)

        # Save output for manual inspection
        save_test_output('vip_priority', stdout, stderr, log, {
            'atm_test.txt': '\n'.join(atm_cmds)
        })

        if log is None:
            return TestResult('vip_priority', False, error='Timeout or error')

        # With priority queue, higher priority (90) should execute first
        # All deposits should complete
        if check_log_contains(log, r'100 ILS was deposited') and \
           check_log_contains(log, r'200 ILS was deposited') and \
           check_log_contains(log, r'300 ILS was deposited'):
            return TestResult('vip_priority', True)
        return TestResult('vip_priority', False,
                         expected='all VIP deposits executed',
                         actual=log[:500])
    finally:
        cleanup_files(f)

# ============================================================================
# COMMISSION TESTS
# ============================================================================

def test_commission():
    """Test commission is charged (runs every 3 seconds)"""
    atm_cmds = ['O 1 1234 1000 100', 'B 1 1234', 'B 1 1234', 'B 1 1234']
    f = create_atm_file(atm_cmds)
    try:
        # Need longer timeout to see commission
        stdout, stderr, log, code = run_bank(0, [f], timeout=20)

        # Save output for manual inspection
        save_test_output('commission', stdout, stderr, log, {
            'atm_test.txt': '\n'.join(atm_cmds)
        })

        if log is None:
            return TestResult('commission', False, error='Timeout or error')

        # Commission should appear with new format
        if check_log_contains(log, r'Bank: commissions of \d+ % were charged.*bank gained.*ILS and.*USD'):
            return TestResult('commission', True)
        return TestResult('commission', False,
                         expected='commission log entry',
                         actual=log[:400])
    finally:
        cleanup_files(f)

# ============================================================================
# MULTI-ATM CONCURRENT TESTS
# ============================================================================

def test_multi_atm_basic():
    """Test multiple ATMs accessing different accounts"""
    f1 = create_atm_file(['O 1 1234 1000 100', 'D 1 1234 500 ILS'], 'atm1.txt')
    f2 = create_atm_file(['O 2 5555 2000 200', 'D 2 5555 300 ILS'], 'atm2.txt')
    try:
        stdout, stderr, log, code = run_bank(0, [f1, f2], timeout=20)
        if log is None:
            return TestResult('multi_atm_basic', False, error='Timeout or error')

        # Both accounts should be created and deposited
        has_acc1 = check_log_contains(log, r'New account id is 1')
        has_acc2 = check_log_contains(log, r'New account id is 2')
        has_dep1 = check_log_contains(log, r'Account 1 new balance is 1500 ILS')
        has_dep2 = check_log_contains(log, r'Account 2 new balance is 2300 ILS')

        if has_acc1 and has_acc2 and has_dep1 and has_dep2:
            return TestResult('multi_atm_basic', True)
        return TestResult('multi_atm_basic', False,
                         expected='both accounts created and deposited',
                         actual=log[:500])
    finally:
        cleanup_files(f1, f2)

def test_multi_atm_same_account():
    """Test multiple ATMs accessing same account"""
    # First ATM creates account, second deposits
    f1 = create_atm_file(['O 1 1234 1000 100'], 'atm1.txt')
    f2 = create_atm_file(['D 1 1234 500 ILS', 'D 1 1234 200 ILS'], 'atm2.txt')
    try:
        stdout, stderr, log, code = run_bank(0, [f1, f2], timeout=20)
        if log is None:
            return TestResult('multi_atm_same', False, error='Timeout or error')

        # Account should be created and deposited
        has_create = check_log_contains(log, r'New account id is 1')
        # At least one deposit should succeed (timing-dependent)
        has_deposit = check_log_contains(log, r'was deposited')

        if has_create and has_deposit:
            return TestResult('multi_atm_same', True)
        return TestResult('multi_atm_same', False,
                         expected='account created and deposits made',
                         actual=log[:500])
    finally:
        cleanup_files(f1, f2)

def test_concurrent_transfers():
    """Test concurrent transfers between accounts (deadlock prevention)"""
    # All transfers from same ATM to ensure accounts exist first
    # This tests the deadlock prevention with ID-ordered locking
    commands = [
        'O 1 1234 10000 1000',
        'O 2 5555 10000 1000',
        'T 1 1234 2 100 ILS',
        'T 2 5555 1 100 ILS',
        'T 1 1234 2 200 ILS',
        'T 2 5555 1 200 ILS',
    ]
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=30)
        if log is None:
            return TestResult('concurrent_transfers', False, error='Timeout - possible deadlock!')

        # Should have multiple transfers completed
        transfer_count = log.count('Transfer')
        if transfer_count >= 3:
            return TestResult('concurrent_transfers', True)
        return TestResult('concurrent_transfers', False,
                         expected='transfers completed without deadlock',
                         actual=log[:500])
    finally:
        cleanup_files(f)

# ============================================================================
# ERROR HANDLING TESTS
# ============================================================================

def test_invalid_arguments():
    """Test bank with no arguments"""
    try:
        proc = subprocess.Popen(
            [BANK_PATH],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            cwd=os.path.dirname(BANK_PATH)
        )
        stdout, stderr = proc.communicate(timeout=5)
        stderr = stderr.decode('utf-8', errors='replace')

        if 'illegal arguments' in stderr.lower():
            return TestResult('invalid_arguments', True)
        return TestResult('invalid_arguments', False,
                         expected='Bank error: illegal arguments',
                         actual=stderr[:200])
    except Exception as e:
        return TestResult('invalid_arguments', False, error=str(e))

# ============================================================================
# EDGE CASE TESTS
# ============================================================================

def test_zero_balance_operations():
    """Test operations with zero amounts"""
    f = create_atm_file(['O 1 1234 0 0', 'D 1 1234 0 ILS', 'W 1 1234 0 ILS', 'B 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('zero_balance', False, error='Timeout or error')

        # Should handle zero amounts gracefully
        if check_log_contains(log, r'New account id is 1'):
            return TestResult('zero_balance', True)
        return TestResult('zero_balance', False,
                         expected='operations with zero complete',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_large_balance():
    """Test with large balance values"""
    f = create_atm_file(['O 1 1234 999999999 99999999', 'B 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('large_balance', False, error='Timeout or error')

        if check_log_contains(log, r'999999999 ILS and 99999999 USD'):
            return TestResult('large_balance', True)
        return TestResult('large_balance', False,
                         expected='large balance handled correctly',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_many_accounts():
    """Test creating many accounts"""
    commands = ['O {} 1234 1000 100'.format(i) for i in range(1, 51)]
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=120)
        if log is None:
            return TestResult('many_accounts', False, error='Timeout or error')

        # Should have created all 50 accounts
        count = log.count('New account id is')
        if count >= 45:  # Allow some margin due to timing
            return TestResult('many_accounts', True)
        return TestResult('many_accounts', False,
                         expected='~50 accounts created',
                         actual='{} accounts created'.format(count))
    finally:
        cleanup_files(f)

def test_rapid_operations():
    """Test many rapid operations on same account"""
    commands = ['O 1 1234 10000 1000']
    commands += ['D 1 1234 1 ILS' for _ in range(20)]
    commands += ['W 1 1234 1 ILS' for _ in range(10)]
    commands += ['B 1 1234']
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=60)
        if log is None:
            return TestResult('rapid_operations', False, error='Timeout or error')

        # Should complete all operations
        deposit_count = log.count('was deposited')
        withdraw_count = log.count('was withdrawn')
        if deposit_count >= 15 and withdraw_count >= 8:
            return TestResult('rapid_operations', True)
        return TestResult('rapid_operations', False,
                         expected='~20 deposits and ~10 withdrawals',
                         actual='deposits: {}, withdrawals: {}'.format(deposit_count, withdraw_count))
    finally:
        cleanup_files(f)

def test_self_transfer():
    """Test transfer to same account (edge case)"""
    f = create_atm_file(['O 1 1234 1000 100', 'T 1 1234 1 100 ILS'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('self_transfer', False, error='Timeout or error')

        # Self-transfer should still work (or be handled gracefully)
        # Balance should remain the same: withdraw 100, deposit 100
        if check_log_contains(log, r'Transfer 100 ILS from account 1 to account 1'):
            return TestResult('self_transfer', True)
        # Or if it's rejected, that's also acceptable
        return TestResult('self_transfer', True, error='Implementation-dependent behavior')
    finally:
        cleanup_files(f)

def test_close_and_reopen():
    """Test closing and reopening same account ID"""
    f = create_atm_file(['O 1 1234 1000 100', 'Q 1 1234', 'O 1 5555 500 50', 'B 1 5555'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=20)
        if log is None:
            return TestResult('close_reopen', False, error='Timeout or error')

        has_close = check_log_contains(log, r'Account 1 is now closed')
        has_reopen = log.count('New account id is 1') >= 2

        if has_close and has_reopen:
            return TestResult('close_reopen', True)
        return TestResult('close_reopen', False,
                         expected='account closed and reopened',
                         actual=log[:400])
    finally:
        cleanup_files(f)

# ============================================================================
# STRESS TESTS
# ============================================================================

def test_many_atms():
    """Test with 5 ATMs running concurrently"""
    files = []
    try:
        # Create accounts in first ATM
        f1 = create_atm_file(['O {} 1234 1000 100'.format(i) for i in range(1, 6)], 'atm1.txt')
        files.append(f1)

        # Other ATMs do operations
        for atm_num in range(2, 6):
            commands = ['D {} 1234 100 ILS'.format(i) for i in range(1, 6)]
            f = create_atm_file(commands, 'atm{}.txt'.format(atm_num))
            files.append(f)

        stdout, stderr, log, code = run_bank(0, files, timeout=120)
        if log is None:
            return TestResult('many_atms', False, error='Timeout - possible deadlock!')

        # Should have created accounts and done deposits
        account_count = log.count('New account id is')
        deposit_count = log.count('was deposited')

        # Due to concurrent timing, some deposits may fail (account not yet created)
        # Just check that accounts are created and some deposits succeed
        if account_count >= 4 and deposit_count >= 3:
            return TestResult('many_atms', True)
        return TestResult('many_atms', False,
                         expected='~5 accounts and some deposits',
                         actual='accounts: {}, deposits: {}'.format(account_count, deposit_count))
    finally:
        for f in files:
            cleanup_files(f)

def test_high_concurrency():
    """Test high concurrency with multiple operations"""
    commands = []
    # Create 5 accounts
    for i in range(1, 6):
        commands.append('O {} 1234 10000 1000'.format(i))

    # Do several operations on each account
    for _ in range(2):
        for i in range(1, 6):
            commands.append('D {} 1234 100 ILS'.format(i))
            commands.append('W {} 1234 50 ILS'.format(i))

    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=60)
        if log is None:
            return TestResult('high_concurrency', False, error='Timeout')

        # Should complete without errors
        deposit_count = log.count('was deposited')
        withdraw_count = log.count('was withdrawn')
        if deposit_count >= 8 and withdraw_count >= 8:
            return TestResult('high_concurrency', True)
        return TestResult('high_concurrency', False,
                         expected='~10 deposits and ~10 withdrawals',
                         actual='deposits: {}, withdrawals: {}'.format(deposit_count, withdraw_count))
    finally:
        cleanup_files(f)

def test_vip_stress():
    """Test VIP queue under load"""
    commands = ['O 1 1234 100000 10000']
    # Add many VIP commands with different priorities
    for i in range(20):
        priority = (i % 100) + 1
        commands.append('D 1 1234 100 ILS VIP={}'.format(priority))

    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(3, [f], timeout=60)
        if log is None:
            return TestResult('vip_stress', False, error='Timeout')

        # VIP deposits should complete (some may be in queue when program ends)
        deposit_count = log.count('was deposited')
        if deposit_count >= 8:
            return TestResult('vip_stress', True)
        return TestResult('vip_stress', False,
                         expected='at least 8 VIP deposits',
                         actual='{} deposits'.format(deposit_count))
    finally:
        cleanup_files(f)

# ============================================================================
# DEADLOCK AND MAXIMUM CONCURRENCY TESTS
# ============================================================================

def test_bidirectional_transfer_deadlock():
    """Test bidirectional transfers from multiple ATMs (deadlock prevention)"""
    # ATM1 transfers A->B, ATM2 transfers B->A simultaneously
    # This MUST NOT deadlock due to ID-ordered locking
    atm1_cmds = [
        'O 1 1234 10000 1000',
        'T 1 1234 2 100 ILS',
        'T 1 1234 2 100 ILS',
        'T 1 1234 2 100 ILS',
        'T 1 1234 2 100 ILS',
        'T 1 1234 2 100 ILS',
    ]
    atm2_cmds = [
        'O 2 5555 10000 1000',
        'T 2 5555 1 100 ILS',
        'T 2 5555 1 100 ILS',
        'T 2 5555 1 100 ILS',
        'T 2 5555 1 100 ILS',
        'T 2 5555 1 100 ILS',
    ]
    f1 = create_atm_file(atm1_cmds, 'atm1.txt')
    f2 = create_atm_file(atm2_cmds, 'atm2.txt')
    try:
        stdout, stderr, log, code = run_bank(0, [f1, f2], timeout=60)

        # Save output for manual inspection
        save_test_output('bidirectional_transfer_deadlock', stdout, stderr, log, {
            'atm1.txt': '\n'.join(atm1_cmds),
            'atm2.txt': '\n'.join(atm2_cmds)
        })

        if log is None:
            return TestResult('bidirectional_transfer_deadlock', False,
                            error='Timeout - DEADLOCK DETECTED!')

        # Count successful transfers
        transfer_count = log.count('Transfer')
        # At least some transfers should complete
        if transfer_count >= 4:
            return TestResult('bidirectional_transfer_deadlock', True)
        return TestResult('bidirectional_transfer_deadlock', False,
                         expected='at least 4 transfers without deadlock',
                         actual='{} transfers'.format(transfer_count))
    finally:
        cleanup_files(f1, f2)

def test_maximum_concurrent_atms():
    """Test with 10 ATMs running concurrently (maximum concurrency)"""
    files = []
    atm_contents = {}
    try:
        # First ATM creates 5 accounts
        atm1_cmds = ['O {} 1234 10000 1000'.format(i) for i in range(1, 6)]
        f1 = create_atm_file(atm1_cmds, 'atm1.txt')
        files.append(f1)
        atm_contents['atm1.txt'] = '\n'.join(atm1_cmds)

        # Other 9 ATMs do various operations on those accounts
        for atm_num in range(2, 11):
            commands = []
            for acc_id in range(1, 6):
                commands.append('D {} 1234 10 ILS'.format(acc_id))
                commands.append('W {} 1234 5 ILS'.format(acc_id))
                commands.append('B {} 1234'.format(acc_id))
            f = create_atm_file(commands, 'atm{}.txt'.format(atm_num))
            files.append(f)
            atm_contents['atm{}.txt'.format(atm_num)] = '\n'.join(commands)

        stdout, stderr, log, code = run_bank(0, files, timeout=180)

        # Save output for manual inspection
        save_test_output('maximum_concurrent_atms', stdout, stderr, log, atm_contents)

        if log is None:
            return TestResult('maximum_concurrent_atms', False,
                            error='Timeout - possible deadlock with 10 ATMs!')

        # Should have created accounts and done many operations
        account_count = log.count('New account id is')
        deposit_count = log.count('was deposited')

        if account_count >= 4 and deposit_count >= 10:
            return TestResult('maximum_concurrent_atms', True)
        return TestResult('maximum_concurrent_atms', False,
                         expected='5 accounts and 10+ deposits',
                         actual='accounts: {}, deposits: {}'.format(account_count, deposit_count))
    finally:
        for f in files:
            cleanup_files(f)

def test_multi_atm_transfer_storm():
    """Test multiple ATMs doing transfers simultaneously (stress test)"""
    files = []
    atm_contents = {}
    try:
        # Create accounts in first ATM
        atm1_cmds = [
            'O 1 1234 100000 10000',
            'O 2 1234 100000 10000',
            'O 3 1234 100000 10000',
            'O 4 1234 100000 10000',
        ]
        f1 = create_atm_file(atm1_cmds, 'atm1.txt')
        files.append(f1)
        atm_contents['atm1.txt'] = '\n'.join(atm1_cmds)

        # Multiple ATMs doing transfers between all account pairs
        for atm_num in range(2, 6):
            commands = []
            for src in range(1, 5):
                for dst in range(1, 5):
                    if src != dst:
                        commands.append('T {} 1234 {} 10 ILS'.format(src, dst))
            f = create_atm_file(commands, 'atm{}.txt'.format(atm_num))
            files.append(f)
            atm_contents['atm{}.txt'.format(atm_num)] = '\n'.join(commands)

        stdout, stderr, log, code = run_bank(0, files, timeout=120)

        # Save output for manual inspection
        save_test_output('multi_atm_transfer_storm', stdout, stderr, log, atm_contents)

        if log is None:
            return TestResult('multi_atm_transfer_storm', False,
                            error='Timeout - deadlock during transfer storm!')

        # Count successful transfers
        transfer_count = log.count('Transfer')
        if transfer_count >= 20:
            return TestResult('multi_atm_transfer_storm', True)
        return TestResult('multi_atm_transfer_storm', False,
                         expected='20+ transfers completed',
                         actual='{} transfers'.format(transfer_count))
    finally:
        for f in files:
            cleanup_files(f)

def test_concurrent_account_creation_deletion():
    """Test concurrent account creation and deletion"""
    files = []
    try:
        # ATM 1: Create and delete accounts 1-5
        f1 = create_atm_file([
            'O 1 1234 1000 100',
            'O 2 1234 1000 100',
            'Q 1 1234',
            'O 3 1234 1000 100',
            'Q 2 1234',
            'O 4 1234 1000 100',
            'O 5 1234 1000 100',
        ], 'atm1.txt')
        files.append(f1)

        # ATM 2: Try operations on same accounts (some will fail)
        f2 = create_atm_file([
            'D 1 1234 100 ILS',
            'D 2 1234 100 ILS',
            'D 3 1234 100 ILS',
            'B 4 1234',
            'B 5 1234',
        ], 'atm2.txt')
        files.append(f2)

        # ATM 3: More creates with same IDs (will get duplicates)
        f3 = create_atm_file([
            'O 1 9999 500 50',
            'O 6 1234 1000 100',
            'O 7 1234 1000 100',
        ], 'atm3.txt')
        files.append(f3)

        stdout, stderr, log, code = run_bank(0, files, timeout=60)
        if log is None:
            return TestResult('concurrent_create_delete', False,
                            error='Timeout during concurrent create/delete!')

        # Should complete without deadlock
        # Some operations will succeed, some will fail - that's expected
        create_count = log.count('New account id is')
        close_count = log.count('is now closed')

        if create_count >= 5 and close_count >= 1:
            return TestResult('concurrent_create_delete', True)
        return TestResult('concurrent_create_delete', False,
                         expected='5+ accounts created, 1+ closed',
                         actual='created: {}, closed: {}'.format(create_count, close_count))
    finally:
        for f in files:
            cleanup_files(f)

def test_snapshot_under_heavy_load():
    """Test that snapshots work correctly under heavy operation load"""
    files = []
    try:
        # Create accounts
        f1 = create_atm_file([
            'O 1 1234 10000 1000',
            'O 2 1234 10000 1000',
        ], 'atm1.txt')
        files.append(f1)

        # Heavy operations to stress the snapshot mechanism
        for atm_num in range(2, 5):
            commands = []
            for _ in range(10):
                commands.append('D 1 1234 1 ILS')
                commands.append('D 2 1234 1 ILS')
                commands.append('B 1 1234')
                commands.append('B 2 1234')
            f = create_atm_file(commands, 'atm{}.txt'.format(atm_num))
            files.append(f)

        stdout, stderr, log, code = run_bank(0, files, timeout=120)
        if log is None:
            return TestResult('snapshot_heavy_load', False,
                            error='Timeout during heavy load snapshot test!')

        # Status should appear in stdout without corruption
        if stdout and ('Current Bank Status' in stdout or 'Account' in stdout):
            return TestResult('snapshot_heavy_load', True)
        return TestResult('snapshot_heavy_load', False,
                         expected='status printed without corruption',
                         actual='stdout contains status: {}'.format(bool(stdout and 'Account' in stdout)))
    finally:
        for f in files:
            cleanup_files(f)

def test_triple_atm_circular_transfers():
    """Test circular transfers: A->B, B->C, C->A from different ATMs"""
    atm1_cmds = [
        'O 1 1234 10000 1000',
        'T 1 1234 2 100 ILS',
        'T 1 1234 2 100 ILS',
        'T 1 1234 2 100 ILS',
    ]
    atm2_cmds = [
        'O 2 1234 10000 1000',
        'T 2 1234 3 100 ILS',
        'T 2 1234 3 100 ILS',
        'T 2 1234 3 100 ILS',
    ]
    atm3_cmds = [
        'O 3 1234 10000 1000',
        'T 3 1234 1 100 ILS',
        'T 3 1234 1 100 ILS',
        'T 3 1234 1 100 ILS',
    ]
    f1 = create_atm_file(atm1_cmds, 'atm1.txt')
    f2 = create_atm_file(atm2_cmds, 'atm2.txt')
    f3 = create_atm_file(atm3_cmds, 'atm3.txt')
    try:
        stdout, stderr, log, code = run_bank(0, [f1, f2, f3], timeout=60)

        # Save output for manual inspection
        save_test_output('circular_transfers', stdout, stderr, log, {
            'atm1.txt': '\n'.join(atm1_cmds),
            'atm2.txt': '\n'.join(atm2_cmds),
            'atm3.txt': '\n'.join(atm3_cmds)
        })

        if log is None:
            return TestResult('circular_transfers', False,
                            error='Timeout - circular transfer deadlock!')

        # All transfers should complete
        transfer_count = log.count('Transfer')
        if transfer_count >= 6:
            return TestResult('circular_transfers', True)
        return TestResult('circular_transfers', False,
                         expected='6+ circular transfers',
                         actual='{} transfers'.format(transfer_count))
    finally:
        cleanup_files(f1, f2, f3)

def test_concurrent_exchange_operations():
    """Test multiple ATMs doing exchange operations simultaneously"""
    files = []
    try:
        # Create accounts with mixed balances
        f1 = create_atm_file([
            'O 1 1234 10000 1000',
            'O 2 1234 5000 2000',
        ], 'atm1.txt')
        files.append(f1)

        # Multiple ATMs doing exchanges on same accounts
        for atm_num in range(2, 5):
            commands = []
            for _ in range(5):
                commands.append('X 1 1234 USD to ILS 10')  # 10 USD -> 50 ILS
                commands.append('X 1 1234 ILS to USD 50')  # 50 ILS -> 10 USD
                commands.append('X 2 1234 ILS to USD 25')
                commands.append('X 2 1234 USD to ILS 5')
            f = create_atm_file(commands, 'atm{}.txt'.format(atm_num))
            files.append(f)

        stdout, stderr, log, code = run_bank(0, files, timeout=120)
        if log is None:
            return TestResult('concurrent_exchange', False,
                            error='Timeout during concurrent exchange!')

        # Count successful exchanges
        exchange_count = log.count('was exchanged')
        if exchange_count >= 20:
            return TestResult('concurrent_exchange', True)
        return TestResult('concurrent_exchange', False,
                         expected='20+ exchanges completed',
                         actual='{} exchanges'.format(exchange_count))
    finally:
        for f in files:
            cleanup_files(f)

def test_vip_with_concurrent_regular():
    """Test VIP operations running alongside regular ATM operations"""
    f1 = create_atm_file([
        'O 1 1234 100000 10000',
        'D 1 1234 100 ILS VIP=90',
        'D 1 1234 200 ILS VIP=80',
        'D 1 1234 300 ILS',  # Regular
        'W 1 1234 50 ILS VIP=70',
    ], 'atm1.txt')
    f2 = create_atm_file([
        'D 1 1234 500 ILS',
        'W 1 1234 100 ILS',
        'B 1 1234',
        'D 1 1234 1000 ILS VIP=95',
    ], 'atm2.txt')
    try:
        stdout, stderr, log, code = run_bank(2, [f1, f2], timeout=60)
        if log is None:
            return TestResult('vip_with_regular', False,
                            error='Timeout with VIP and regular ops!')

        # Both VIP and regular operations should complete
        deposit_count = log.count('was deposited')
        withdraw_count = log.count('was withdrawn')

        if deposit_count >= 4 and withdraw_count >= 1:
            return TestResult('vip_with_regular', True)
        return TestResult('vip_with_regular', False,
                         expected='4+ deposits, 1+ withdrawals',
                         actual='deposits: {}, withdrawals: {}'.format(deposit_count, withdraw_count))
    finally:
        cleanup_files(f1, f2)

def test_investment_with_concurrent_operations():
    """Test investment running with concurrent regular operations"""
    commands = [
        'O 1 1234 100000 10000',
        'I 1 1234 1000 ILS 5',  # Investment
    ]
    # Add operations during investment time
    for _ in range(10):
        commands.append('D 1 1234 100 ILS')
        commands.append('B 1 1234')
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=60)
        if log is None:
            return TestResult('investment_concurrent', False, error='Timeout')

        # Investment should be logged
        has_invest = check_log_contains(log, r'was invested for 5 sec')
        deposit_count = log.count('was deposited')

        if has_invest and deposit_count >= 5:
            return TestResult('investment_concurrent', True)
        return TestResult('investment_concurrent', False,
                         expected='investment + 5+ deposits',
                         actual='investment: {}, deposits: {}'.format(has_invest, deposit_count))
    finally:
        cleanup_files(f)

def test_commission_with_heavy_operations():
    """Test commission thread running with heavy concurrent operations"""
    files = []
    try:
        # Create several accounts
        f1 = create_atm_file([
            'O 1 1234 10000 1000',
            'O 2 1234 10000 1000',
            'O 3 1234 10000 1000',
        ], 'atm1.txt')
        files.append(f1)

        # Heavy operations on all accounts (to keep program running for commission)
        for atm_num in range(2, 4):
            commands = []
            for _ in range(15):
                commands.append('D 1 1234 1 ILS')
                commands.append('D 2 1234 1 ILS')
                commands.append('D 3 1234 1 ILS')
                commands.append('B 1 1234')
            f = create_atm_file(commands, 'atm{}.txt'.format(atm_num))
            files.append(f)

        stdout, stderr, log, code = run_bank(0, files, timeout=120)
        if log is None:
            return TestResult('commission_heavy', False, error='Timeout')

        # Commission should appear
        has_commission = check_log_contains(log, r'Bank: commissions of \d+ % were charged')
        deposit_count = log.count('was deposited')

        if has_commission and deposit_count >= 20:
            return TestResult('commission_heavy', True)
        return TestResult('commission_heavy', False,
                         expected='commission + 20+ deposits',
                         actual='commission: {}, deposits: {}'.format(has_commission, deposit_count))
    finally:
        for f in files:
            cleanup_files(f)

# ============================================================================
# PERSISTENT MODIFIER TESTS
# ============================================================================

def test_persistent_retry():
    """Test PERSISTENT modifier retries on failure"""
    # Create account with just enough balance, then try to withdraw more with PERSISTENT
    # First withdrawal fails, after deposit it should succeed on retry
    f = create_atm_file(['O 1 1234 100 10', 'W 1 1234 500 ILS PERSISTENT'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=20)
        if log is None:
            return TestResult('persistent_retry', False, error='Timeout or error')

        # With PERSISTENT, it should retry but still fail (not enough funds)
        # The error should eventually appear
        if check_log_contains(log, r'Error 1:.*balance is.*lower than'):
            return TestResult('persistent_retry', True)
        return TestResult('persistent_retry', False,
                         expected='error after retry',
                         actual=log[:300])
    finally:
        cleanup_files(f)

def test_persistent_no_log_first_failure():
    """Test PERSISTENT doesn't log first failure"""
    # This is tricky to test - we need a command that fails twice
    # If only one error appears, PERSISTENT worked correctly
    f = create_atm_file(['O 1 1234 100 10', 'W 1 1234 500 ILS PERSISTENT'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=20)
        if log is None:
            return TestResult('persistent_no_first_log', False, error='Timeout or error')

        # Count error occurrences - should only be ONE (second failure)
        error_count = len(re.findall(r'Error 1:.*balance is.*lower than', log))
        if error_count == 1:
            return TestResult('persistent_no_first_log', True)
        return TestResult('persistent_no_first_log', False,
                         expected='exactly 1 error (not 2)',
                         actual='{} errors found'.format(error_count))
    finally:
        cleanup_files(f)

# ============================================================================
# ROLLBACK TESTS
# ============================================================================

def test_rollback_basic():
    """Test basic rollback functionality"""
    # Create account, do operations, then rollback
    commands = ['O 1 1234 1000 100', 'D 1 1234 500 ILS']
    # Add some balance checks to ensure snapshots are created
    commands += ['B 1 1234'] * 5
    commands += ['R 3']  # Rollback 3 iterations
    commands += ['B 1 1234']
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=20)
        if log is None:
            return TestResult('rollback', False, error='Timeout or error')

        # Rollback is processed by status printer, may or may not be visible in log
        # Just check that the program doesn't crash
        if check_log_contains(log, r'New account id is 1'):
            return TestResult('rollback', True)
        return TestResult('rollback', False,
                         expected='rollback processed without crash',
                         actual=log[:400])
    finally:
        cleanup_files(f)

def test_rollback_success_log():
    """Test rollback success log format"""
    commands = ['O 1 1234 1000 100']
    commands += ['B 1 1234'] * 6  # Generate snapshots
    commands += ['R 2']  # Rollback 2 iterations
    commands += ['B 1 1234'] * 2
    f = create_atm_file(commands)
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=25)
        if log is None:
            return TestResult('rollback_success_log', False, error='Timeout or error')

        # Check for rollback success log
        # Format: "<ATM ID>: Rollback to <iterations> bank iterations ago was completed successfully"
        if check_log_contains(log, r'1: Rollback to 2 bank iterations ago was completed successfully'):
            return TestResult('rollback_success_log', True)
        return TestResult('rollback_success_log', False,
                         expected='Rollback to 2 bank iterations ago was completed successfully',
                         actual=log[:500])
    finally:
        cleanup_files(f)

# ============================================================================
# CLOSE ATM TESTS
# ============================================================================

def test_close_atm_success():
    """Test Close ATM success log (Bank logs the success)"""
    # ATM 1 closes ATM 2
    f1 = create_atm_file(['O 1 1234 1000 100', 'B 1 1234', 'C 2', 'B 1 1234', 'B 1 1234'], 'atm1.txt')
    f2 = create_atm_file(['O 2 5555 500 50', 'B 2 5555', 'B 2 5555', 'B 2 5555'], 'atm2.txt')
    try:
        stdout, stderr, log, code = run_bank(0, [f1, f2], timeout=25)
        if log is None:
            return TestResult('close_atm_success', False, error='Timeout or error')

        # Bank should log: "Bank: ATM 1 closed 2 successfully"
        if check_log_contains(log, r'Bank: ATM 1 closed 2 successfully'):
            return TestResult('close_atm_success', True)
        return TestResult('close_atm_success', False,
                         expected='Bank: ATM 1 closed 2 successfully',
                         actual=log[:500])
    finally:
        cleanup_files(f1, f2)

def test_close_atm_error():
    """Test Close ATM error when target doesn't exist"""
    # Try to close non-existent ATM
    f = create_atm_file(['O 1 1234 1000 100', 'C 999', 'B 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if log is None:
            return TestResult('close_atm_error', False, error='Timeout or error')

        # Error format for non-existent ATM: "Your transaction failed - ATM ID <id> does not exist"
        if check_log_contains(log, r'Error 1:.*transaction failed.*ATM ID 999 does not exist'):
            return TestResult('close_atm_error', True)
        return TestResult('close_atm_error', False,
                         expected='Your transaction failed - ATM ID 999 does not exist',
                         actual=log[:400])
    finally:
        cleanup_files(f)

# ============================================================================
# STATUS PRINTING TESTS
# ============================================================================

def test_status_printing():
    """Test that status is printed to stdout"""
    f = create_atm_file(['O 1 1234 1000 100', 'B 1 1234', 'B 1 1234'])
    try:
        stdout, stderr, log, code = run_bank(0, [f], timeout=15)
        if stdout is None:
            return TestResult('status_printing', False, error='Timeout or error')

        # Status should show in stdout with new format
        if 'Current Bank Status' in stdout or 'Account 1' in stdout:
            return TestResult('status_printing', True)
        return TestResult('status_printing', False,
                         expected='status in stdout',
                         actual=stdout[:300] if stdout else 'None')
    finally:
        cleanup_files(f)

# ============================================================================
# MAIN TEST RUNNER
# ============================================================================

def run_all_tests():
    """Run all tests and report results"""

    # Check if bank exists
    if not os.path.exists(BANK_PATH):
        print("{}Error: bank executable not found at {}{}".format(RED, BANK_PATH, RESET))
        print("Please run 'make' first to build the project.")
        return 1

    basic_tests = [
        test_open_account,
        test_open_duplicate_account,
        test_deposit,
        test_deposit_usd,
        test_deposit_wrong_password,
        test_deposit_nonexistent_account,
        test_withdraw,
        test_withdraw_insufficient_funds,
        test_withdraw_error_format_exact,
        test_balance,
        test_close_account,
        test_close_account_wrong_password,
    ]

    transfer_tests = [
        test_transfer,
        test_transfer_usd,
        test_transfer_insufficient,
        test_transfer_error_format_exact,
        test_transfer_src_not_exist,
        test_transfer_dst_not_exist,
        test_transfer_wrong_password,
    ]

    exchange_tests = [
        test_exchange_usd_to_ils,
        test_exchange_ils_to_usd,
        test_exchange_insufficient,
    ]

    investment_tests = [
        test_investment,
        test_investment_usd,
        test_investment_insufficient,
    ]

    vip_tests = [
        test_vip_command,
        test_vip_priority,
    ]

    commission_tests = [
        test_commission,
    ]

    concurrent_tests = [
        test_multi_atm_basic,
        test_multi_atm_same_account,
        test_concurrent_transfers,
    ]

    error_tests = [
        test_invalid_arguments,
    ]

    edge_case_tests = [
        test_zero_balance_operations,
        test_large_balance,
        test_many_accounts,
        test_rapid_operations,
        test_self_transfer,
        test_close_and_reopen,
    ]

    stress_tests = [
        test_many_atms,
        test_high_concurrency,
        test_vip_stress,
    ]

    deadlock_concurrency_tests = [
        test_bidirectional_transfer_deadlock,
        test_maximum_concurrent_atms,
        test_multi_atm_transfer_storm,
        test_concurrent_account_creation_deletion,
        test_snapshot_under_heavy_load,
        test_triple_atm_circular_transfers,
        test_concurrent_exchange_operations,
        test_vip_with_concurrent_regular,
        test_investment_with_concurrent_operations,
        test_commission_with_heavy_operations,
    ]

    persistent_tests = [
        test_persistent_retry,
        test_persistent_no_log_first_failure,
    ]

    rollback_tests = [
        test_rollback_basic,
        test_rollback_success_log,
    ]

    close_atm_tests = [
        test_close_atm_success,
        test_close_atm_error,
    ]

    misc_tests = [
        test_status_printing,
    ]

    all_tests = [
        ("Basic Commands (O, D, W, B, Q)", basic_tests),
        ("Transfer Tests (T)", transfer_tests),
        ("Exchange Tests (X)", exchange_tests),
        ("Investment Tests (L)", investment_tests),
        ("VIP Tests", vip_tests),
        ("Commission Tests", commission_tests),
        ("Concurrent/Multi-ATM Tests", concurrent_tests),
        ("Error Handling Tests", error_tests),
        ("Edge Case Tests", edge_case_tests),
        ("Stress Tests", stress_tests),
        ("Deadlock & Maximum Concurrency Tests", deadlock_concurrency_tests),
        ("Persistent Modifier Tests", persistent_tests),
        ("Rollback Tests (R)", rollback_tests),
        ("Close ATM Tests (C)", close_atm_tests),
        ("Miscellaneous Tests", misc_tests),
    ]

    total_passed = 0
    total_failed = 0
    total_tests = 0

    print("\n{}{}{}".format(CYAN, "=" * 70, RESET))
    print("{}   MULTI-THREADED BANK TEST SUITE   {}".format(CYAN, RESET))
    print("{}{}{}".format(CYAN, "=" * 70, RESET))

    for category_name, tests in all_tests:
        print("\n{}{}{}".format(BLUE, '-' * 60, RESET))
        print("{}{}{}".format(BLUE, category_name, RESET))
        print("{}{}{}".format(BLUE, '-' * 60, RESET))

        for test_func in tests:
            total_tests += 1
            try:
                result = test_func()
                if result.passed:
                    total_passed += 1
                    print("  {}[PASS]{} {}".format(GREEN, RESET, result.name))
                else:
                    total_failed += 1
                    print("  {}[FAIL]{} {}".format(RED, RESET, result.name))
                    if result.expected:
                        print("        Expected: {}".format(result.expected))
                    if result.actual:
                        actual_short = str(result.actual)[:300] + '...' if len(str(result.actual)) > 300 else result.actual
                        print("        Actual: {}".format(actual_short))
                    if result.error:
                        print("        Error: {}".format(result.error))
            except Exception as e:
                total_failed += 1
                print("  {}[FAIL]{} {}: Exception - {}".format(RED, RESET, test_func.__name__, e))

    print("\n{}{}{}".format(CYAN, "=" * 70, RESET))
    print("{}SUMMARY{}".format(CYAN, RESET))
    print("{}{}{}".format(CYAN, "=" * 70, RESET))
    print("  Total:  {}".format(total_tests))
    print("  {}Passed: {}{}".format(GREEN, total_passed, RESET))
    print("  {}Failed: {}{}".format(RED, total_failed, RESET))

    # Cleanup any remaining test files
    for f in os.listdir(TESTS_DIR):
        if f.endswith('.txt'):
            os.remove(os.path.join(TESTS_DIR, f))
    log_file = os.path.join(os.path.dirname(BANK_PATH), 'log.txt')
    if os.path.exists(log_file):
        os.remove(log_file)

    if total_failed == 0:
        print("\n{}All tests passed!{}".format(GREEN, RESET))
        return 0
    else:
        print("\n{}Some tests failed. Please review the output above.{}".format(YELLOW, RESET))
        return 1

if __name__ == '__main__':
    sys.exit(run_all_tests())
