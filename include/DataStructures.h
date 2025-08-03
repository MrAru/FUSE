#pragma once

#include <cstdint>
#include <list>
#include <map>

enum class GuessStatus {
    CONFIRMED,
    GUESSED_PARTIAL_FILL,
    GUESSED_FULL_FILL,
    GUESSED_CANCEL
};

enum class L3EventType { ADD, CANCEL, MODIFY };

struct Order {
    uint64_t orderId;
    bool isSell;
    uint64_t size;
    double price;
    GuessStatus status{GuessStatus::CONFIRMED};
    uint64_t exchange_timestamp{0};
};

struct L3Event {
    L3EventType type;
    Order order_data;
};

struct L3PriceLevel {
    double price;
    uint64_t quantity;
    uint64_t numOrders;
    std::list<Order> orders;
};

struct L2PriceLevel {
    double price;
    uint64_t quantity;
};

struct TradeInfo {
    uint64_t quantity;
    double price;
    uint64_t exchange_timestamp{0};
};

struct BidComparator {
    bool operator()(const double& lhs, const double& rhs) const {
        return lhs > rhs;
    }
};

struct AskComparator {
    bool operator()(const double& lhs, const double& rhs) const {
        return lhs < rhs;
    }
};

template <typename Comparator>
using L2SideBook = std::map<double, uint64_t, Comparator>;

class L2Book {
   public:
    void Add(bool is_sell, double price, uint64_t quantity) {
        if (is_sell) {
            asks[price] = quantity;
        } else {
            bids[price] = quantity;
        }
    }
    const L2SideBook<BidComparator>& GetBids() const { return bids; }
    const L2SideBook<AskComparator>& GetAsks() const { return asks; }

   private:
    L2SideBook<BidComparator> bids;
    L2SideBook<AskComparator> asks;
};
