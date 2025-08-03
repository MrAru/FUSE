Smart Market Data Updater and Order Book Project

1. Project Overview

This project implements a high-fidelity, smart Level-3 order book in C++20. Its primary purpose is to integrate three potentially asynchronous streams of market data: Level-2 snapshots, Level-3 order-by-order updates, and a trade stream, to produce the most accurate, real-time possible view of the market's state.

The core challenge this solution addresses is data stream desynchronization, which is common during periods of high market activity. This implementation intelligently deduces market events from incomplete data (a guess) and later reconciles these deductions with ground-truth information as it arrives. This ensures that any downstream trading strategies always act on the best available, logically consistent market picture.


2. Core Design & Logic

The system is architected around a central philosophy: "Act Immediately on the Best Available Information, Reconcile Later with Ground Truth." This prioritizes providing a low-latency, responsive view of the market, while ensuring eventual consistency with factual exchange data.

a. Deduction Engine, The Guessing Logic:
The system makes educated guesses when it receives information that implies a state change not yet confirmed by the Level-3 stream.
- From Trades (`ProcessTrade`): When a trade arrives, it is assumed to aggressively consume liquidity from the best-priced resting orders on the opposite side of the book. This follows a strict First-In-First-Out (FIFO) principle to determine which orders are filled. Affected orders are marked with a `GUESSED_FILL` status.
- From L2 Snapshots (`ProcessL2Snapshot`): When an L2 snapshot reveals a quantity reduction at a price level that cannot be explained by a known trade, the system deduces that one or more resting orders were cancelled. Again, it applies a FIFO assumption to determine which specific orders were likely affected and marks them as `GUESSED_CANCEL`.

b. Reconciliation Engine, The Intelligence:
This is the heart of the system, designed to resolve conflicts between our guesses and late-arriving L3 events.
- State Machine (`GuessStatus`): Every order internally tracks its state (`CONFIRMED`, `GUESSED_FILL`, etc.). This is crucial for the reconciliation engine to know whether an incoming L3 event is new information or a correction to a previous guess.
- Pending Confirmation Mechanism: When an order is guessed as being fully removed from the book (e.g., fully filled or cancelled), it is not deleted entirely. Instead, it is moved from the active book into a special `pendingConfirmationMap`. This preserves its state, ensuring that a late-arriving L3 event for this order can be correctly matched and reconciled, rather than being treated as an unknown "orphan".
- Ground-Truth Supremacy: When an L3 MODIFY or CANCEL event arrives, the system performs a two-step lookup: first in the active order book, and if not found, in the `pendingConfirmationMap`. If the order is found in either location, the L3 event is treated as the absolute truth. The system's state is forcibly updated to match the L3 event, and a final, correct callback is issued to downstream listeners, to overwriting any previous, incorrect guess.

c. Key Implementation Decisions:
- Price Modification as Cancel-Add: A critical design choice is how to handle `MODIFY` events that change an order's price. To correctly model market mechanics where a price change results in a loss of time priority, our system treats such an event as an atomic Cancel-Add operation: the old order is cancelled, and a new order with the same ID is added at the new price level.
- Orphan Event Handling: If a MODIFY or CANCEL event arrives for an order ID that is completely unknown (not active, not pending confirmation), it is stored in an orphanage map. When the corresponding ADD event for that order eventually arrives, the system immediately applies the stashed events in sequence, ensuring correctness despite extreme data lag.


3. Advanced Topics & Future Optimizations

This implementation provides a logically robust solution. For a real-world, ultra-low-latency production environment, the following enhancements would be the next steps.

a. The Importance of Exchange Timestamps:
The most impactful improvement would be to use the `exchange_timestamp` field present in all data structures. The current system processes events in their order of arrival. A more advanced implementation would use a mechanism (like a timestamp-ordered priority queue) to re-sort events from all three streams into a single, chronologically correct sequence before processing. This would dramatically reduce the need for guessing.

b. Performance Considerations:
- Memory Allocation: The use of standard library containers (`std::map`, `std::list`) provides correctness and ease of use. However, the frequent heap allocations can introduce non-deterministic jitter.
- Potential Optimizations:
    - Intrusive Containers: Replacing `std::list` with an intrusive list (e.g., from Boost) would eliminate per-order memory allocations by storing linking pointers within the `Order` object itself, significantly improving data locality and cache performance.
    - Memory Pooling: A custom memory pool allocator could be used for `Order` objects to pre-allocate a large memory block, making individual allocations and deallocations extremely fast and deterministic.

c. A Note on `l2_qty > l3_qty` Discrepancies:
Our system logs a warning if an L2 snapshot shows more quantity than our internal L3 book. We deliberately chose not to invent ghost orders based on this information, as it could pollute the book with unconfirmable data. This is a conservative design choice that prioritizes the integrity of the order book state.


4. How to Compile and Run

The project uses CMake for building and has been tested on a modern C++20 toolchain.

a. Prerequisites:
- A C++20 compliant compiler (e.g., GCC 10+, Clang 12+)
- CMake (version 3.16 or higher)

b. Compilation:
From the project's root directory:
1.  `mkdir build`
2.  `cd build`
3.  `cmake ..`
4.  `cmake --build .`

c. Running the Tests:
After successful compilation, an executable named `SmartOrderBookApp` will be available in the `build` directory. One can simply run `./SmartOrderBookApp` to test this project. The application will automatically execute a comprehensive suite of unit tests, validating all aspects of the guessing and reconciliation logic. It will report a summary of passed and failed cases and exit with a non-zero status code if any test fails.
