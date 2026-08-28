# REOME

REOME is a C++ order matching engine project focused on price-time priority matching, TCP and FIX 4.4 connectivity, and a separated network-to-engine architecture.

## Features

- Price-time priority order matching
- Limit and market order support
- GTC and IOC time-in-force support
- Order cancellation
- Trade generation with execution quantity and price
- Text-based command gateway
- TCP server and client
- FIX 4.4 order translation, execution-report encoding, and QuickFIX gateway
- QuickFIX acceptor server and demonstration initiator client
- Multi-client server support
- Separate network and matching-engine threads using SPSC queues
- Unit tests for matching, queues, controller behavior, command parsing, FIX translation, session registration, and gateway integration

## Project Structure

```text
include/    Header files
src/        Source files
tests/      Unit tests
external/   Third-party dependencies
```

## Dependencies

- A C++20 compiler (`clang++` by default)
- [QuickFIX](https://github.com/quickfix/quickfix), included as a Git submodule under `external/quickfix`

## Clone

Clone the repository with its submodules:

```bash
git clone --recurse-submodules <repository-url>
cd REOME
```

If you already cloned the repository without submodules, initialize them with:

```bash
git submodule update --init --recursive
```

## Build

Requires a C++20 compiler. The project is currently built with `clang++`.

```bash
make clean
make
```

The Makefile configures and builds the QuickFIX submodule as a static library in `build/quickfix`; it does not compile a hand-selected subset of QuickFIX sources.

## Run Tests

```bash
make run
```

This runs the order book, queue, controller, text gateway, FIX converter/encoder, FIX registry, and FIX gateway tests. To run only the new registry and gateway coverage:

```bash
make run-fix-gateway
```

## Run Server

Start the server:

```bash
./server [port]
```

Start a client in another terminal:

```bash
./tcp_client [ip] [port]
```

You can start multiple clients and submit orders from different terminals.

## FIX 4.4 Server and Client

Build the QuickFIX-backed programs:

```bash
make fix_server fix_client
```

Start the acceptor with the development configuration:

```bash
./fix_server config/fix_acceptor.cfg
```

In another terminal, start the interactive initiator:

```bash
./fix_client config/fix_initiator.cfg
```

The client accepts these commands:

```text
limit <ClOrdID> <buy|sell> <price> <quantity>
market <ClOrdID> <buy|sell> <quantity>
cancel <ClOrdID> <OrigClOrdID> <buy|sell>
quit
```

The development session uses FIX 4.4 with acceptor `SenderCompID=REOME`, initiator `SenderCompID=CLIENT1`, and TCP port `9878`. The acceptor configuration explicitly binds this session to `ClientSessionId=1` and `ClientId=1001`; client identity is never read from an order message.

Both [`config/fix_acceptor.cfg`](config/fix_acceptor.cfg) and [`config/fix_initiator.cfg`](config/fix_initiator.cfg) use QuickFIX in-memory message stores. They are development settings, not production credentials or persistence configuration.

## Text Protocol

Submit an order:

```text
SUBMIT <requestId> <clientId> <orderId> <side> <price> <quantity> <orderType> <timeInForce>
```

Example:

```text
SUBMIT 1 42 100 SELL 50 10 LIMIT GTC
```

Cancel an order:

```text
CANCEL <requestId> <clientId> <orderId>
```

Example:

```text
CANCEL 2 42 100
```

## Example

Client 1:

```text
SUBMIT 1 42 100 SELL 50 10 LIMIT GTC
```

Client 2:

```text
SUBMIT 2 43 101 BUY 50 10 LIMIT GTC
```

The second order crosses with the first order and should produce a trade.

## Current Status

The project supports both the existing custom text protocol and a FIX 4.4 QuickFIX acceptor. The FIX gateway translates new orders and cancellations into the existing SPSC command queue and translates controller receipts and trades into execution reports or cancel rejects, including reports for FIX-owned resting orders.

FIX session bindings, order correlations, execution totals, `ExecID` allocation, and QuickFIX sequence state are in memory. There is no durable message store, resend/replay customization, restart recovery, matching-engine journal, or order-book snapshot yet. Persistence and replay are intentionally deferred to a later milestone. Other future improvements include self-trade prevention and benchmarking tools.
