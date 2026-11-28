#include "Bank.h"
#include "EconomySimulation.h"
#include "Wallet.h"

#include <Windows.h>
#include <cassert>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace
{
    // --- Bank: базовые операции ---

    void TestBankBasic()
    {
        Bank bank(1000);
        const auto acc = bank.OpenAccount();
        assert(bank.GetAccountBalance(acc) == 0);

        bank.DepositMoney(acc, 500);
        assert(bank.GetAccountBalance(acc) == 500);
        assert(bank.GetCash() == 500);

        bank.WithdrawMoney(acc, 200);
        assert(bank.GetAccountBalance(acc) == 300);
        assert(bank.GetCash() == 700);
        std::cout << "TestBankBasic OK\n";
    }

    void TestBankErrors()
    {
        Bank bank(100);
        const auto acc = bank.OpenAccount();

        bool thrown = false;
        try
        {
            bank.DepositMoney(acc, -1);
        }
        catch (const std::out_of_range&)
        {
            thrown = true;
        }
        assert(thrown);

        thrown = false;
        try
        {
            bank.DepositMoney(999, 10);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);

        thrown = false;
        try
        {
            bank.DepositMoney(acc, 200);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);
        assert(bank.GetCash() == 100);
        assert(bank.GetAccountBalance(acc) == 0);
        std::cout << "TestBankErrors OK\n";
    }

    void TestTryWithdraw()
    {
        Bank bank(1000);
        const auto acc = bank.OpenAccount();
        bank.DepositMoney(acc, 100);

        assert(!bank.TryWithdrawMoney(acc, 200));
        assert(bank.GetAccountBalance(acc) == 100);

        assert(bank.TryWithdrawMoney(acc, 80));
        assert(bank.GetAccountBalance(acc) == 20);
        assert(bank.GetCash() == 980);
        std::cout << "TestTryWithdraw OK\n";
    }

    void TestCloseAccount()
    {
        Bank bank(1000); // было 0
        const auto acc = bank.OpenAccount();
        bank.DepositMoney(acc, 70); // теперь m_cash = 930
        const Money rest = bank.CloseAccount(acc);
        assert(rest == 70);
        assert(bank.GetCash() == 1000); // 930 + 70 вернулось

        bool thrown = false;
        try
        {
            bank.GetAccountBalance(acc);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);
        std::cout << "TestCloseAccount OK\n";
    }

    void TestExceptionLeavesStateUnchanged()
    {
        Bank bank(100);
        const auto acc = bank.OpenAccount();
        bank.DepositMoney(acc, 50);

        try
        {
            bank.DepositMoney(acc, -5);
        }
        catch (const std::out_of_range&)
        {
        }
        assert(bank.GetCash() == 50);
        assert(bank.GetAccountBalance(acc) == 50);

        try
        {
            bank.WithdrawMoney(acc, 100);
        }
        catch (const BankOperationError&)
        {
        }
        assert(bank.GetCash() == 50);
        assert(bank.GetAccountBalance(acc) == 50);
        std::cout << "TestExceptionLeavesStateUnchanged OK\n";
    }

    // --- Bank: переводы между счетами ---

    void TestSendMoney()
    {
        Bank bank(1000);
        const auto a = bank.OpenAccount();
        const auto b = bank.OpenAccount();
        bank.DepositMoney(a, 500);

        bank.SendMoney(a, b, 300);
        assert(bank.GetAccountBalance(a) == 200);
        assert(bank.GetAccountBalance(b) == 300);

        assert(bank.TrySendMoney(a, b, 100));
        assert(bank.GetAccountBalance(a) == 100);
        assert(bank.GetAccountBalance(b) == 400);

        assert(!bank.TrySendMoney(a, b, 1000));
        assert(bank.GetAccountBalance(a) == 100);

        assert(bank.GetCash() == 500);
        std::cout << "TestSendMoney OK\n";
    }

    void TestSendMoneyErrors()
    {
        Bank bank(1000);
        const auto a = bank.OpenAccount();
        const auto b = bank.OpenAccount();

        bool thrown = false;
        try
        {
            bank.SendMoney(a, b, -1);
        }
        catch (const std::out_of_range&)
        {
            thrown = true;
        }
        assert(thrown);

        thrown = false;
        try
        {
            bank.SendMoney(a, 999, 10);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);
        std::cout << "TestSendMoneyErrors OK\n";
    }

    // --- Wallet ---

    void TestWallet()
    {
        Wallet a(100);
        Wallet b(0);

        assert(a.GetBalance() == 100);
        assert(b.GetBalance() == 0);

        assert(a.TryTake(40));
        assert(a.GetBalance() == 60);

        assert(!a.TryTake(1000));
        assert(a.GetBalance() == 60);

        a.Put(10);
        assert(a.GetBalance() == 70);

        bool thrown = false;
        try
        {
            a.TryTake(-1);
        }
        catch (const std::out_of_range&)
        {
            thrown = true;
        }
        assert(thrown);
        std::cout << "TestWallet OK\n";
    }

    void TestTransfer()
    {
        Wallet a(100);
        Wallet b(0);

        assert(Transfer(a, b, 30));
        assert(a.GetBalance() == 70);
        assert(b.GetBalance() == 30);

        assert(!Transfer(a, b, 1000));
        assert(a.GetBalance() == 70);
        assert(b.GetBalance() == 30);

        // Перевод в себя разрешён только на 0.
        assert(Transfer(a, a, 0));
        assert(!Transfer(a, a, 10));
        std::cout << "TestTransfer OK\n";
    }

    // --- Счетчик операций ---

    void TestOperationsCounter()
    {
        Bank bank(1000);
        const auto acc = bank.OpenAccount(); // +1
        bank.DepositMoney(acc, 500); // +1
        bank.WithdrawMoney(acc, 200); // +1
        bank.TryWithdrawMoney(acc, 100); // +1
        bank.GetAccountBalance(acc); // +0 (не считается)
        bank.GetCash(); // +0 (не считается)
        bank.GetTotalMoney(); // +0 (не считается)

        assert(bank.GetOperationsCount() == 4);
        std::cout << "TestOperationsCounter OK\n";
    }

    // --- Многопоточный тест ---

    void TestMultithreaded()
    {
        Bank bank(1000000);
        const auto acc = bank.OpenAccount();
        const Money cashBefore = bank.GetCash();
        const Money balanceBefore = bank.GetAccountBalance(acc);
        const auto opsBefore = bank.GetOperationsCount();

        constexpr int kThreads = 8;
        constexpr int kIterations = 100000;

        std::vector<std::jthread> threads;
        for (int t = 0; t < kThreads; ++t)
        {
            threads.emplace_back([&]
            {
                for (int i = 0; i < kIterations; ++i)
                {
                    bank.DepositMoney(acc, 1);
                    bank.WithdrawMoney(acc, 1);
                }
            });
        }
        threads.clear(); // join через деструкторы jthread

        assert(bank.GetCash() == cashBefore);
        assert(bank.GetAccountBalance(acc) == balanceBefore);

        const auto expected = opsBefore + 2ULL * kThreads * kIterations;
        assert(bank.GetOperationsCount() == expected);
        std::cout << "TestMultithreaded OK\n";
    }

    // --- Симуляция ---

    void TestSimulationInvariants()
    {
        constexpr Money kInitial = 100000;
        CEconomySimulation sim(kInitial);

        std::atomic<bool> stop{false};
        std::jthread stopper([&]
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            stop.store(true);
        });
        sim.RunSingle(stop, true);

        stop.store(false);
        std::jthread stopper2([&]
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            stop.store(true);
        });
        sim.RunParallel(stop, true);

        assert(sim.CheckInvariants());
        assert(sim.GetBank().GetTotalMoney() == kInitial);
        std::cout << "TestSimulationInvariants OK\n";
    }

    void TestWithdrawErrors()
    {
        Bank bank(1000);
        const auto acc = bank.OpenAccount();
        bank.DepositMoney(acc, 100);

        // Отрицательная сумма — out_of_range.
        bool thrown = false;
        try
        {
            bank.WithdrawMoney(acc, -1);
        }
        catch (const std::out_of_range&)
        {
            thrown = true;
        }
        assert(thrown);

        // Нет счёта — BankOperationError.
        thrown = false;
        try
        {
            bank.WithdrawMoney(999, 10);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);

        // Состояние не изменилось.
        assert(bank.GetCash() == 900);
        assert(bank.GetAccountBalance(acc) == 100);
        std::cout << "TestWithdrawErrors OK\n";
    }

    void TestTryErrors()
    {
        Bank bank(1000);
        const auto a = bank.OpenAccount();
        const auto b = bank.OpenAccount();
        bank.DepositMoney(a, 500);

        // TryWithdrawMoney: отрицательная сумма.
        bool thrown = false;
        try
        {
            bank.TryWithdrawMoney(a, -1);
        }
        catch (const std::out_of_range&)
        {
            thrown = true;
        }
        assert(thrown);

        // TryWithdrawMoney: нет счёта.
        thrown = false;
        try
        {
            bank.TryWithdrawMoney(999, 10);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);

        // TrySendMoney: отрицательная сумма.
        thrown = false;
        try
        {
            bank.TrySendMoney(a, b, -1);
        }
        catch (const std::out_of_range&)
        {
            thrown = true;
        }
        assert(thrown);

        // TrySendMoney: нет счёта.
        thrown = false;
        try
        {
            bank.TrySendMoney(a, 999, 10);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);

        // TrySendMoney: не хватает — false, состояние не изменилось.
        assert(!bank.TrySendMoney(a, b, 1000));
        assert(bank.GetAccountBalance(a) == 500);
        assert(bank.GetAccountBalance(b) == 0);
        std::cout << "TestTryErrors OK\n";
    }

    void TestSendMoneyStateUnchanged()
    {
        Bank bank(1000);
        const auto a = bank.OpenAccount();
        const auto b = bank.OpenAccount();
        bank.DepositMoney(a, 100);

        bool thrown = false;
        try
        {
            bank.SendMoney(a, b, 200);
        }
        catch (const BankOperationError&)
        {
            thrown = true;
        }
        assert(thrown);
        assert(bank.GetAccountBalance(a) == 100);
        assert(bank.GetAccountBalance(b) == 0);
        std::cout << "TestSendMoneyStateUnchanged OK\n";
    }
} // namespace

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    TestBankBasic();
    TestBankErrors();
    TestTryWithdraw();
    TestCloseAccount();
    TestExceptionLeavesStateUnchanged();
    TestSendMoney();
    TestSendMoneyErrors();
    TestWallet();
    TestTransfer();
    TestOperationsCounter();
    TestMultithreaded();
    TestSimulationInvariants();
    TestWithdrawErrors();
    TestTryErrors();
    TestSendMoneyStateUnchanged();
    std::cout << "Все тесты пройдены.\n";
    return 0;
}
