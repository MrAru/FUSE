#pragma once

#include <functional>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "DataStructures.h"
#include "Interfaces.h"

inline void ASSERT_TRUE(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error("ASSERTION FAILED: " + message);
    }
}

struct TestEvent {
    enum class Type { ADD, MODIFY, CANCEL, EXECUTION };
    Type type;
    uint64_t orderId;
    uint64_t new_size;
    double price;
    uint64_t executed_qty;
};

class VerboseTestListener {
   public:
    void OnAdd(const SmartOrderBook&, const Order& info) {
        std::cout << "  CALLBACK [ADD]:       "
                  << "ID: " << std::setw(3) << info.orderId << ", "
                  << (info.isSell ? "SELL " : "BUY  ") << std::setw(4)
                  << info.size << " @ " << std::fixed << std::setprecision(2)
                  << info.price << std::endl;
        events.push_back(
            {TestEvent::Type::ADD, info.orderId, info.size, info.price, 0});
    }

    void OnModify(const SmartOrderBook&, const Order& info) {
        std::cout << "  CALLBACK [MODIFY]:    "
                  << "ID: " << std::setw(3) << info.orderId
                  << ", New Size: " << std::setw(4) << info.size << std::endl;
        events.push_back(
            {TestEvent::Type::MODIFY, info.orderId, info.size, info.price, 0});
    }

    void OnCancel(const SmartOrderBook&, const Order& info) {
        std::cout << "  CALLBACK [CANCEL]:    "
                  << "ID: " << std::setw(3) << info.orderId << std::endl;
        events.push_back({TestEvent::Type::CANCEL, info.orderId, 0, 0, 0});
    }

    void OnExecution(const SmartOrderBook&, const Order& info,
                     uint64_t exec_qty) {
        std::cout << "  CALLBACK [EXECUTION]: "
                  << "ID: " << std::setw(3) << info.orderId
                  << ", Executed: " << std::setw(4) << exec_qty << std::endl;
        events.push_back(
            {TestEvent::Type::EXECUTION, info.orderId, 0, 0, exec_qty});
    }

    CallbackHandlers GetHandlers() {
        using namespace std::placeholders;
        return {std::bind(&VerboseTestListener::OnAdd, this, _1, _2),
                std::bind(&VerboseTestListener::OnCancel, this, _1, _2),
                std::bind(&VerboseTestListener::OnModify, this, _1, _2),
                std::bind(&VerboseTestListener::OnExecution, this, _1, _2, _3)};
    }

    std::vector<TestEvent> events;
};

struct Test {
    std::string name;
    std::function<void()> function;
};

class TestRunner {
   public:
    void RegisterTest(const std::string& name, std::function<void()> func) {
        tests.push_back({name, func});
    }

    void RunAll() {
        std::cout << "===== Running All Tests =====" << std::endl;
        int passed_count = 0;
        int failed_count = 0;

        for (const auto& test : tests) {
            std::cout << "\n--- Running Test: " << test.name << " ---"
                      << std::endl;
            try {
                test.function();
                std::cout << "[  PASSED  ] " << test.name << std::endl;
                passed_count++;
            } catch (const std::exception& e) {
                std::cout << "[  FAILED  ] " << test.name << std::endl;
                std::cout << "    Reason: " << e.what() << std::endl;
                failed_count++;
            }
        }

        std::cout << "\n===== Test Summary =====" << std::endl;
        std::cout << "Total Tests: " << tests.size() << std::endl;
        std::cout << "Passed: " << passed_count << std::endl;
        std::cout << "Failed: " << failed_count << std::endl;
        std::cout << "========================\n" << std::endl;

        if (failed_count > 0) {
            exit(1);
        }
    }

   private:
    std::vector<Test> tests;
};
