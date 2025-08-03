#pragma once

#include <map>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "DataStructures.h"
#include "Interfaces.h"

template <typename LevelType, typename Comparator>
using OneSideBook = std::map<double, LevelType, Comparator>;

class SmartOrderBook {
   public:
    SmartOrderBook() = default;
    SmartOrderBook(const SmartOrderBook&) = delete;
    SmartOrderBook& operator=(const SmartOrderBook&) = delete;

    void RegisterCallbacks(const CallbackHandlers& handlers);
    void ProcessL3Event(const L3Event& event);
    void ProcessTrade(const TradeInfo& trade);
    void ProcessL2Snapshot(const L2Book& snapshot);

    std::optional<double> GetBestBid() const;
    std::optional<double> GetBestAsk() const;
    const OneSideBook<L3PriceLevel, BidComparator>& GetBidBook() const {
        return bidBook;
    }
    const OneSideBook<L3PriceLevel, AskComparator>& GetAskBook() const {
        return askBook;
    }

   private:
    void HandleModifyOrCancel(const L3Event& event);
    template <typename BookType>
    void AddOrderImpl(Order& new_order, BookType& book);
    template <typename BookType>
    void CancelOrderImpl(const L3Event& event, BookType& book);
    template <typename BookType>
    void ModifyOrderImpl(const L3Event& event, BookType& book);
    template <typename CounterBookType>
    void MatchOrdersImpl(Order& aggressive_order,
                         CounterBookType& counter_book);
    template <typename BookType, typename L2SideBookType>
    void ReconcileBookByL2(BookType& book, const L2SideBookType& l2_side);

    OneSideBook<L3PriceLevel, BidComparator> bidBook;
    OneSideBook<L3PriceLevel, AskComparator> askBook;
    std::unordered_map<uint64_t, std::list<Order>::iterator> orderMap;

    // "Pending Confirmation": Stores orders guessed as fully removed (filled/cancelled)
    // but are awaiting a final confirming L3 event.
    std::unordered_map<uint64_t, Order> pendingConfirmationMap;

    // "Orphanage": Stores MODIFY/CANCEL events that arrive before their
    // corresponding ADD event.
    std::unordered_map<uint64_t, std::vector<L3Event>> orphanEvents;
    CallbackHandlers callbacks;
};

template <typename BookType>
void SmartOrderBook::AddOrderImpl(Order& new_order, BookType& book) {
    if (new_order.isSell) {
        MatchOrdersImpl(new_order, bidBook);
    } else {
        MatchOrdersImpl(new_order, askBook);
    }

    if (new_order.size > 0) {
        auto price_level_it = book.find(new_order.price);
        if (price_level_it == book.end()) {
            price_level_it =
                book.emplace(new_order.price,
                             L3PriceLevel{new_order.price, 0, 0, {}})
                    .first;
        }
        price_level_it->second.orders.push_back(new_order);
        price_level_it->second.quantity += new_order.size;
        price_level_it->second.numOrders++;
        orderMap[new_order.orderId] =
            std::prev(price_level_it->second.orders.end());
        if (callbacks.onOrderAdd) {
            callbacks.onOrderAdd(*this, new_order);
        }
    }
}

template <typename BookType>
void SmartOrderBook::CancelOrderImpl(const L3Event& event, BookType& book) {
    auto order_it_map = orderMap.find(event.order_data.orderId);
    if (order_it_map == orderMap.end()) {
        return;
    }
    auto& order_in_list_it = order_it_map->second;
    Order cancelled_order = *order_in_list_it;
    auto price_level_it = book.find(cancelled_order.price);
    if (price_level_it == book.end()) {
        throw std::logic_error("CRITICAL: Book state inconsistency.");
    }
    price_level_it->second.orders.erase(order_in_list_it);
    price_level_it->second.quantity -= cancelled_order.size;
    price_level_it->second.numOrders--;
    if (price_level_it->second.numOrders == 0) {
        book.erase(price_level_it);
    }
    orderMap.erase(order_it_map);
    if (callbacks.onOrderCancel) {
        callbacks.onOrderCancel(*this, cancelled_order);
    }
}

template <typename BookType>
void SmartOrderBook::ModifyOrderImpl(const L3Event& event, BookType& book) {
    auto order_it_map = orderMap.find(event.order_data.orderId);
    if (order_it_map == orderMap.end()) {
        return;
    }

    auto& order_in_list_it = order_it_map->second;
    double old_price = order_in_list_it->price;
    double new_price = event.order_data.price;

    if (old_price != new_price) {
        L3Event cancel_event = {L3EventType::CANCEL, *order_in_list_it};
        if (order_in_list_it->isSell) {
            CancelOrderImpl(cancel_event, askBook);
        } else {
            CancelOrderImpl(cancel_event, bidBook);
        }

        Order new_order_data = event.order_data;
        if (new_order_data.isSell) {
            AddOrderImpl(new_order_data, askBook);
        } else {
            AddOrderImpl(new_order_data, bidBook);
        }
    } else {
        uint64_t old_size = order_in_list_it->size;
        uint64_t new_size = event.order_data.size;
        order_in_list_it->size = new_size;
        book.at(old_price).quantity += (new_size - old_size);
        if (callbacks.onOrderModify) {
            callbacks.onOrderModify(*this, *order_in_list_it);
        }
    }
}

template <typename CounterBookType>
void SmartOrderBook::MatchOrdersImpl(Order& aggressive_order,
                                     CounterBookType& counter_book) {
    for (auto level_it = counter_book.begin();
         level_it != counter_book.end() && aggressive_order.size > 0;) {
        bool prices_match = (aggressive_order.isSell)
                                ? (aggressive_order.price <= level_it->first)
                                : (aggressive_order.price >= level_it->first);
        if (!prices_match) break;
        L3PriceLevel& resting_level = level_it->second;
        for (auto resting_order_it = resting_level.orders.begin();
             resting_order_it != resting_level.orders.end() &&
             aggressive_order.size > 0;) {
            uint64_t executed_qty =
                std::min(aggressive_order.size, resting_order_it->size);
            aggressive_order.size -= executed_qty;
            resting_order_it->size -= executed_qty;
            resting_level.quantity -= executed_qty;
            resting_order_it->status = (resting_order_it->size == 0)
                                           ? GuessStatus::GUESSED_FULL_FILL
                                           : GuessStatus::GUESSED_PARTIAL_FILL;
            if (callbacks.onOrderExecution) {
                callbacks.onOrderExecution(*this, *resting_order_it,
                                           executed_qty);
                callbacks.onOrderExecution(*this, aggressive_order,
                                           executed_qty);
            }
            if (resting_order_it->size == 0) {
                pendingConfirmationMap[resting_order_it->orderId] =
                    *resting_order_it;
                orderMap.erase(resting_order_it->orderId);
                resting_order_it = resting_level.orders.erase(resting_order_it);
                resting_level.numOrders--;
            } else {
                ++resting_order_it;
            }
        }
        if (resting_level.numOrders == 0) {
            level_it = counter_book.erase(level_it);
        } else {
            ++level_it;
        }
    }
}

template <typename BookType, typename L2SideBookType>
void SmartOrderBook::ReconcileBookByL2(BookType& book,
                                       const L2SideBookType& l2_side) {
    for (auto book_it = book.begin(); book_it != book.end();) {
        auto l2_it = l2_side.find(book_it->first);
        if (l2_it == l2_side.end()) {
            for (auto order_it = book_it->second.orders.begin();
                 order_it != book_it->second.orders.end();) {
                order_it->status = GuessStatus::GUESSED_CANCEL;
                if (callbacks.onOrderCancel) {
                    callbacks.onOrderCancel(*this, *order_it);
                }
                pendingConfirmationMap[order_it->orderId] = *order_it;
                orderMap.erase(order_it->orderId);
                order_it = book_it->second.orders.erase(order_it);
            }
            book_it->second.quantity = 0;
            book_it->second.numOrders = 0;
            book_it = book.erase(book_it);
        } else {
            uint64_t l3_qty = book_it->second.quantity;
            uint64_t l2_qty = l2_it->second;
            if (l3_qty > l2_qty) {
                uint64_t delta = l3_qty - l2_qty;
                for (auto order_it = book_it->second.orders.begin();
                     order_it != book_it->second.orders.end() && delta > 0;) {
                    uint64_t qty_to_cancel = std::min(delta, order_it->size);
                    order_it->size -= qty_to_cancel;
                    delta -= qty_to_cancel;
                    book_it->second.quantity -= qty_to_cancel;
                    order_it->status = GuessStatus::GUESSED_CANCEL;
                    if (order_it->size == 0) {
                        if (callbacks.onOrderCancel) {
                            callbacks.onOrderCancel(*this, *order_it);
                        }
                        pendingConfirmationMap[order_it->orderId] = *order_it;
                        orderMap.erase(order_it->orderId);
                        order_it = book_it->second.orders.erase(order_it);
                        book_it->second.numOrders--;
                    } else {
                        if (callbacks.onOrderModify) {
                            callbacks.onOrderModify(*this, *order_it);
                        }
                        ++order_it;
                    }
                }
            }
            ++book_it;
        }
    }
}
