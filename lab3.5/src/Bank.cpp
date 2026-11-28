#include "Bank.h"
#include <algorithm>
#include <ranges>

static void CheckAmount(Money amount)
{
	if (amount < 0)
	{
		throw std::out_of_range("amount cannot be negative");
	}
}

Bank::Bank(Money cash)
	: m_cash(cash)
{
	if (cash < 0)
	{
		throw std::out_of_range(ERROR_INITIAL_CASH_CANT_BE_NEGATIVE);
	}
}

AccountId Bank::OpenAccount()
{
	std::unique_lock lock(m_accounts_mutex);
	m_operations.fetch_add(1, std::memory_order_relaxed);

	auto acc = std::make_unique<Account>();
	acc->id = m_nextAccountId;
	AccountId id = m_nextAccountId++;
	m_accounts[id] = std::move(acc);
	return id;
}

Money Bank::CloseAccount(AccountId account)
{
	std::unique_ptr<Account> acc;
	{
		std::unique_lock lock(m_accounts_mutex);
		m_operations.fetch_add(1, std::memory_order_relaxed);

		auto it = m_accounts.find(account);
		if (it == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST + std::to_string(account));
		}
		acc = std::move(it->second);
		m_accounts.erase(it);
	}

	Money balance = acc->balance;
	{
		std::lock_guard cash_lock(m_cash_mutex);
		m_cash += balance;
	}
	return balance;
}

void Bank::DepositMoney(AccountId account, Money amount)
{
	Account* acc = nullptr;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		auto it = m_accounts.find(account);
		if (it == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST + std::to_string(account));
		}
		acc = it->second.get();
		m_operations.fetch_add(1, std::memory_order_relaxed);
	}

	std::scoped_lock lock(m_cash_mutex, acc->mutex);
	CheckAmount(amount);

	if (m_cash < amount)
	{
		throw BankOperationError(ERROR_NOT_ENOUGH_CASH_ON_CIRCULATION);
	}
	m_cash -= amount;
	acc->balance += amount;
}

void Bank::WithdrawMoney(AccountId account, Money amount)
{
	Account* acc = nullptr;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		auto it = m_accounts.find(account);
		if (it == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST + std::to_string(account));
		}
		acc = it->second.get();
		m_operations.fetch_add(1, std::memory_order_relaxed);
	}

	std::scoped_lock lock(acc->mutex, m_cash_mutex);
	CheckAmount(amount);

	if (acc->balance < amount)
	{
		throw BankOperationError(ERROR_INSUFFICIENT_FUNDS_ON_ACCOUNT + std::to_string(account));
	}
	acc->balance -= amount;
	m_cash += amount;
}

bool Bank::TryWithdrawMoney(AccountId account, Money amount)
{
	Account* acc = nullptr;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		auto it = m_accounts.find(account);
		if (it == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST + std::to_string(account));
		}
		acc = it->second.get();
		m_operations.fetch_add(1, std::memory_order_relaxed);
	}

	std::scoped_lock lock(acc->mutex, m_cash_mutex);
	CheckAmount(amount);

	if (acc->balance < amount)
	{
		return false;
	}
	acc->balance -= amount;
	m_cash += amount;
	return true;
}

void Bank::SendMoney(AccountId from, AccountId to, Money amount)
{
	if (from == to)
	{
		throw std::invalid_argument("Cannot send money to the same account");
	}

	Account* acc_from = nullptr;
	Account* acc_to = nullptr;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		auto it_from = m_accounts.find(from);
		auto it_to = m_accounts.find(to);
		if (it_from == m_accounts.end() || it_to == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST);
		}
		acc_from = it_from->second.get();
		acc_to = it_to->second.get();
		m_operations.fetch_add(1, std::memory_order_relaxed);
	}

	std::scoped_lock lock(acc_from->mutex, acc_to->mutex);
	CheckAmount(amount);

	if (acc_from->balance < amount)
	{
		throw BankOperationError(ERROR_INSUFFICIENT_FUNDS_ON_ACCOUNT + std::to_string(from));
	}
	acc_from->balance -= amount;
	acc_to->balance += amount;
}

bool Bank::TrySendMoney(AccountId from, AccountId to, Money amount)
{
	if (from == to)
	{
		throw std::invalid_argument("Cannot send money to the same account");
	}

	Account* acc_from = nullptr;
	Account* acc_to = nullptr;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		auto it_from = m_accounts.find(from);
		auto it_to = m_accounts.find(to);
		if (it_from == m_accounts.end() || it_to == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST);
		}
		acc_from = it_from->second.get();
		acc_to = it_to->second.get();
		m_operations.fetch_add(1, std::memory_order_relaxed);
	}

	std::scoped_lock lock(acc_from->mutex, acc_to->mutex);
	CheckAmount(amount);

	if (acc_from->balance < amount)
	{
		return false;
	}
	acc_from->balance -= amount;
	acc_to->balance += amount;
	return true;
}

Money Bank::GetAccountBalance(AccountId account) const
{
	const Account* acc = nullptr;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		auto it = m_accounts.find(account);
		if (it == m_accounts.end())
		{
			throw BankOperationError(ERROR_ACCOUNT_DOESNT_EXIST + std::to_string(account));
		}
		acc = it->second.get();
	}

	std::lock_guard lock(acc->mutex);
	return acc->balance;
}

Money Bank::GetCash() const
{
	std::lock_guard lock(m_cash_mutex);
	return m_cash;
}

Money Bank::GetTotalMoney() const
{
	std::vector<const Account*> accounts;
	{
		std::shared_lock read_lock(m_accounts_mutex);
		accounts.reserve(m_accounts.size());
		for (const auto& ptr : m_accounts | std::views::values)
		{
			accounts.push_back(ptr.get());
		}
	}

	std::ranges::sort(accounts, std::less{}, &Account::id);

	std::lock_guard cash_lock(m_cash_mutex);
	Money total = m_cash;
	for (const auto* acc : accounts)
	{
		std::lock_guard acc_lock(acc->mutex);
		total += acc->balance;
	}
	return total;
}

unsigned long long Bank::GetOperationsCount() const
{
	return m_operations.load(std::memory_order_relaxed);
}