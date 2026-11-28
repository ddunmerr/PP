#pragma once

#include "consts.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using AccountId = unsigned long long;
using Money = long long;

class BankOperationError : public std::runtime_error
{
public:
	using std::runtime_error::runtime_error;
};

class Bank
{
public:
	explicit Bank(Money cash);

	Bank(const Bank&) = delete;
	Bank& operator=(const Bank&) = delete;

	AccountId OpenAccount();
	Money CloseAccount(AccountId account);

	void DepositMoney(AccountId account, Money amount);
	void WithdrawMoney(AccountId account, Money amount);
	bool TryWithdrawMoney(AccountId account, Money amount);

	void SendMoney(AccountId from, AccountId to, Money amount);
	bool TrySendMoney(AccountId from, AccountId to, Money amount);

	Money GetAccountBalance(AccountId account) const;
	Money GetCash() const;
	Money GetTotalMoney() const;
	unsigned long long GetOperationsCount() const;

private:
	struct Account
	{
		AccountId id;
		Money balance = 0;
		mutable std::mutex mutex;
	};

	void CheckAmount(Money amount) const;

	mutable std::shared_mutex m_accounts_mutex;
	std::unordered_map<AccountId, std::unique_ptr<Account>> m_accounts;
	AccountId m_nextAccountId = 1;

	Money m_cash;
	mutable std::mutex m_cash_mutex;

	mutable std::atomic<unsigned long long> m_operations{ 0 };
};