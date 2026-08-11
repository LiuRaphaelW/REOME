# REOME

REOME is a C++ order matching engine project focused on price-time priority matching, TCP client/server communication, and a separated network-to-engine architecture.

## Features

- Price-time priority order matching
- Limit and market order support
- GTC and IOC time-in-force support
- Order cancellation
- Trade generation with execution quantity and price
- Text-based command gateway
- TCP server and client
- Multi-client server support
- Separate network and matching-engine threads using SPSC queues
- Unit tests for matching, queues, controller behavior, and command parsing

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

## Run Tests

```bash
make run
```

This runs the order book, queue, controller, and text gateway tests.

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

The project currently supports a custom text protocol over TCP. Future improvements may include engine-assigned order IDs, order ownership checks, self-trade prevention, persistence/replay, FIX protocol support, and benchmarking tools.
