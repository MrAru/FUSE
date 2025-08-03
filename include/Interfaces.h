#pragma once

#include <functional>

#include "DataStructures.h"

class SmartOrderBook;

using OnOrderAddCallback =
    std::function<void(const SmartOrderBook&, const Order&)>;
using OnOrderCancelCallback =
    std::function<void(const SmartOrderBook&, const Order&)>;
using OnOrderModifyCallback =
    std::function<void(const SmartOrderBook&, const Order&)>;
using OnOrderExecutionCallback =
    std::function<void(const SmartOrderBook&, const Order&, uint64_t)>;

struct CallbackHandlers {
    OnOrderAddCallback onOrderAdd;
    OnOrderCancelCallback onOrderCancel;
    OnOrderModifyCallback onOrderModify;
    OnOrderExecutionCallback onOrderExecution;
};
