#include "SmartOrderBook.h"
#include "TestFramework.h"

void RegisterAllTests(TestRunner& runner);

// --- Test Cases ---

// Verifies that an aggressive order correctly consumes resting liquidity and
// becomes passive if not fully filled.
void TestAggressiveOrder() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 101, .isSell = false, .size = 200, .price = 99.0}});
    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 201, .isSell = true, .size = 100, .price = 101.0}});
    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 102, .isSell = false, .size = 150, .price = 101.0}});

    // Expect 5 events: ADD, ADD, EXEC(201), EXEC(102), ADD(102)
    ASSERT_TRUE(listener.events.size() == 5, "Expected 5 events in total.");
    const auto& last_event = listener.events.back();
    ASSERT_TRUE(last_event.type == TestEvent::Type::ADD &&
                    last_event.orderId == 102 && last_event.new_size == 50,
                "Final event should be an ADD for order 102 with size 50.");
}

// Verifies that a discrepancy in an L2 snapshot correctly triggers a guessed
// cancel (MODIFY event).
void TestL2Reconciliation() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 301, .isSell = false, .size = 100, .price = 95.0}});
    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 302, .isSell = false, .size = 50, .price = 95.0}});

    L2Book snapshot;
    snapshot.Add(false, 95.0, 80);
    book.ProcessL2Snapshot(snapshot);

    const auto& last_event = listener.events.back();
    ASSERT_TRUE(
        last_event.type == TestEvent::Type::MODIFY &&
            last_event.orderId == 301 && last_event.new_size == 30,
        "L2 guess should trigger a MODIFY callback for order 301 to size 30.");
}

// Verifies that an order guessed as removed is correctly handled when its final
// L3 confirmation arrives.
void TestPendingConfirmationReconciliation() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 401, .isSell = true, .size = 100, .price = 110.0}});
    L2Book snapshot;
    snapshot.Add(true, 111.0, 50);
    book.ProcessL2Snapshot(snapshot);  // First CANCEL callback (the guess)
    book.ProcessL3Event(
        {L3EventType::CANCEL,
         {.orderId = 401}});  // Second CANCEL callback (the confirmation)

    ASSERT_TRUE(listener.events.size() == 3,
                "Expected ADD, CANCEL (guess), CANCEL (confirm).");
    const auto& guess_event = listener.events[1];
    const auto& confirm_event = listener.events[2];
    ASSERT_TRUE(guess_event.type == TestEvent::Type::CANCEL &&
                    guess_event.orderId == 401,
                "Second event should be a guessed CANCEL.");
    ASSERT_TRUE(confirm_event.type == TestEvent::Type::CANCEL &&
                    confirm_event.orderId == 401,
                "Third event should be a confirmed CANCEL.");
}

// Verifies that a CANCEL event arriving before its ADD event is correctly
// stashed and later applied.
void TestOrphanHandling() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event({L3EventType::CANCEL, {.orderId = 501}});
    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 501, .isSell = false, .size = 100, .price = 120.0}});

    ASSERT_TRUE(listener.events.size() == 2, "Expected ADD, then CANCEL.");
    ASSERT_TRUE(listener.events[0].type == TestEvent::Type::ADD &&
                    listener.events[1].type == TestEvent::Type::CANCEL,
                "Events should be ADD then CANCEL.");
}

// Verifies that a guessed partial fill on an active order is correctly
// reconciled by a later L3 MODIFY.
void TestActiveReconciliation() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 601, .isSell = true, .size = 500, .price = 130.0}});
    book.ProcessTrade(
        {.quantity = 100, .price = 130.0});  // EXECUTION callbacks
    book.ProcessL3Event({L3EventType::MODIFY,
                         {.orderId = 601,
                          .isSell = true,
                          .size = 350,
                          .price = 130.0}});  // Final MODIFY callback

    const auto& last_event = listener.events.back();
    ASSERT_TRUE(last_event.type == TestEvent::Type::MODIFY &&
                    last_event.orderId == 601 && last_event.new_size == 350,
                "Final event must be a MODIFY to size 350.");
}

// A complex stress test combining multiple out-of-order guesses and a final
// reconciliation.
void TestMultiGuessReconciliation() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event({L3EventType::ADD,
                         {.orderId = 701,
                          .isSell = false,
                          .size = 500,
                          .price = 140.0}});  // Event 1
    book.ProcessTrade({.quantity = 100,
                       .price = 140.0});  // Events 2, 3 (EXEC for both sides)
    L2Book snapshot;
    snapshot.Add(false, 140.0, 350);
    book.ProcessL2Snapshot(snapshot);  // Event 4 (guessed MODIFY)
    book.ProcessL3Event({L3EventType::CANCEL,
                         {.orderId = 701,
                          .isSell = false,
                          .price = 140.0}});  // Event 5 (final CANCEL)

    const auto& last_event = listener.events.back();
    ASSERT_TRUE(
        last_event.type == TestEvent::Type::CANCEL && last_event.orderId == 701,
        "The final reconciled event must be a CANCEL.");
}

// Verifies that a MODIFY event is handled correctly for both size and price
// changes.
void TestPriceModify() {
    SmartOrderBook book;
    VerboseTestListener listener;
    book.RegisterCallbacks(listener.GetHandlers());

    book.ProcessL3Event(
        {L3EventType::ADD,
         {.orderId = 801, .isSell = false, .size = 100, .price = 140.0}});
    book.ProcessL3Event(
        {L3EventType::MODIFY,
         {.orderId = 801, .isSell = false, .size = 200, .price = 141.0}});

    // Expect ADD(140.0), CANCEL(140.0), ADD(141.0)
    ASSERT_TRUE(listener.events.size() == 3,
                "Expected 3 events for a price modify.");
    ASSERT_TRUE(listener.events[1].type == TestEvent::Type::CANCEL &&
                    listener.events[1].orderId == 801,
                "Second event should be a CANCEL.");
    ASSERT_TRUE(listener.events[2].type == TestEvent::Type::ADD &&
                    listener.events[2].orderId == 801 &&
                    listener.events[2].price == 141.0,
                "Third event should be an ADD at the new price.");
}

// --- Registration Function ---
void RegisterAllTests(TestRunner& runner) {
    runner.RegisterTest(
        "1. Matching: Aggressive order consumes resting liquidity",
        TestAggressiveOrder);
    runner.RegisterTest("2. Guessing: L2 snapshot implies a partial cancel",
                        TestL2Reconciliation);
    runner.RegisterTest(
        "3. Reconciliation: Final L3 event confirms a guessed removal",
        TestPendingConfirmationReconciliation);
    runner.RegisterTest(
        "4. Robustness: Orphan cancel event is handled correctly",
        TestOrphanHandling);
    runner.RegisterTest(
        "5. Reconciliation: Final L3 event corrects a guessed partial fill",
        TestActiveReconciliation);
    runner.RegisterTest(
        "6. Reconciliation: A multi-guess scenario is correctly resolved",
        TestMultiGuessReconciliation);
    runner.RegisterTest(
        "7. Correctness: Price modification is handled as Cancel-Add",
        TestPriceModify);
}
