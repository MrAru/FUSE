#include "SmartOrderBook.h"

#include <iostream>

void SmartOrderBook::RegisterCallbacks(const CallbackHandlers& handlers) {
    callbacks = handlers;
}

// Central dispatcher for any MODIFY or CANCEL event.
// It finds the order's current state (active, pending, or orphan) and acts
// accordingly.
void SmartOrderBook::HandleModifyOrCancel(const L3Event& event) {
    uint64_t orderId = event.order_data.orderId;
    auto it = orderMap.find(orderId);

    if (it != orderMap.end()) {
        // Case 1: The order is active on the book. Reconcile if it was
        // previously guessed upon.
        if (it->second->status != GuessStatus::CONFIRMED) {
            std::cout << "INFO: Reconciling an ACTIVE guessed order (ID: "
                      << orderId << ") with a final L3 event." << std::endl;
        }
        it->second->status = GuessStatus::CONFIRMED;
        if (event.type == L3EventType::CANCEL) {
            if (it->second->isSell)
                CancelOrderImpl(event, askBook);
            else
                CancelOrderImpl(event, bidBook);
        } else {
            if (it->second->isSell)
                ModifyOrderImpl(event, askBook);
            else
                ModifyOrderImpl(event, bidBook);
        }
    } else {
        auto pending_it = pendingConfirmationMap.find(orderId);
        if (pending_it != pendingConfirmationMap.end()) {
            // Case 2: The order was guessed as removed and is in "purgatory".
            // This event is its final confirmation.
            std::cout << "INFO: Reconciling a PENDING guessed order (ID: "
                      << orderId << ") with a final L3 event." << std::endl;
            if (event.type == L3EventType::CANCEL && callbacks.onOrderCancel) {
                callbacks.onOrderCancel(*this, pending_it->second);
            } else if (event.type == L3EventType::MODIFY &&
                       callbacks.onOrderModify) {
                callbacks.onOrderModify(*this, event.order_data);
            }
            pendingConfirmationMap.erase(pending_it);
        } else {
            // Case 3: Truly an orphan event. Store it for later processing.
            std::cout << "INFO: Received an ORPHAN event for OrderID "
                      << orderId << ". Stashing." << std::endl;
            orphanEvents[orderId].push_back(event);
        }
    }
}

void SmartOrderBook::ProcessL3Event(const L3Event& event) {
    switch (event.type) {
        case L3EventType::ADD: {
            Order order = event.order_data;
            if (order.isSell) {
                AddOrderImpl(order, askBook);
            } else {
                AddOrderImpl(order, bidBook);
            }
            // After adding, immediately check if any stashed orphan events for
            // this ID can now be processed.
            auto orphan_it = orphanEvents.find(order.orderId);
            if (orphan_it != orphanEvents.end()) {
                std::cout << "INFO: Found and processing stashed orphan events "
                             "for OrderID "
                          << order.orderId << std::endl;
                for (const auto& stashed_event : orphan_it->second) {
                    HandleModifyOrCancel(stashed_event);
                }
                orphanEvents.erase(orphan_it);
            }
            break;
        }
        case L3EventType::CANCEL:
        case L3EventType::MODIFY: {
            HandleModifyOrCancel(event);
            break;
        }
    }
}

void SmartOrderBook::ProcessTrade(const TradeInfo& trade) {
    Order aggressive_order;
    aggressive_order.orderId =
        0;  // Use ID 0 to signify an external trade event
    aggressive_order.price = trade.price;
    aggressive_order.size = trade.quantity;

    std::optional<double> best_ask = GetBestAsk();
    if (best_ask.has_value() && trade.price >= best_ask.value()) {
        aggressive_order.isSell = false;
        MatchOrdersImpl(aggressive_order, askBook);
    } else {
        aggressive_order.isSell = true;
        MatchOrdersImpl(aggressive_order, bidBook);
    }

    if (aggressive_order.size > 0) {
        std::cerr
            << "WARN: Trade occurred with no/insufficient matching liquidity. "
            << aggressive_order.size << " remaining." << std::endl;
    }
}

void SmartOrderBook::ProcessL2Snapshot(const L2Book& snapshot) {
    ReconcileBookByL2(bidBook, snapshot.GetBids());
    ReconcileBookByL2(askBook, snapshot.GetAsks());
}

std::optional<double> SmartOrderBook::GetBestBid() const {
    if (bidBook.empty()) {
        return std::nullopt;
    }
    return bidBook.begin()->first;
}

std::optional<double> SmartOrderBook::GetBestAsk() const {
    if (askBook.empty()) {
        return std::nullopt;
    }
    return askBook.begin()->first;
}
