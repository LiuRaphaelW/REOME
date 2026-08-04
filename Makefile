CXX := clang++

TARGETS := order_book_tests spsc_queue_tests controller_tests text_gateway_tests server tcp_client

ORDER_BOOK_OBJECTS := src/Match.o tests/TestMatching.o
QUEUE_OBJECTS := tests/TestSpscQueue.o
CONTROLLER_OBJECTS := src/Match.o src/MatchingEngineController.o tests/TestController.o
TEXT_GATEWAY_OBJECTS := src/TextGateway.o tests/TestTextGateway.o
SERVER_OBJECTS := src/ServerMain.o src/TcpServer.o src/TextGateway.o src/MatchingEngineController.o src/Match.o
CLIENT_OBJECTS := src/TcpClient.o

OBJECTS := $(sort $(ORDER_BOOK_OBJECTS) $(QUEUE_OBJECTS) $(CONTROLLER_OBJECTS) $(TEXT_GATEWAY_OBJECTS) $(SERVER_OBJECTS) $(CLIENT_OBJECTS))
DEPENDENCIES := $(OBJECTS:.o=.d)

CPPFLAGS := -Iinclude -MMD -MP
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g -O0 \
            -fsanitize=address,undefined -fno-omit-frame-pointer -pthread
LDFLAGS := -fsanitize=address,undefined -pthread

.PHONY: all run run-order-book run-queue run-controller run-text-gateway clean

all: $(TARGETS)

order_book_tests: $(ORDER_BOOK_OBJECTS)
	$(CXX) $(ORDER_BOOK_OBJECTS) $(LDFLAGS) -o $@

spsc_queue_tests: $(QUEUE_OBJECTS)
	$(CXX) $(QUEUE_OBJECTS) $(LDFLAGS) -o $@

controller_tests: $(CONTROLLER_OBJECTS)
	$(CXX) $(CONTROLLER_OBJECTS) $(LDFLAGS) -o $@

text_gateway_tests: $(TEXT_GATEWAY_OBJECTS)
	$(CXX) $(TEXT_GATEWAY_OBJECTS) $(LDFLAGS) -o $@

server: $(SERVER_OBJECTS)
	$(CXX) $(SERVER_OBJECTS) $(LDFLAGS) -o $@

tcp_client: $(CLIENT_OBJECTS)
	$(CXX) $(CLIENT_OBJECTS) $(LDFLAGS) -o $@

%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

run: all
	./order_book_tests
	./spsc_queue_tests
	./controller_tests
	./text_gateway_tests

run-order-book: order_book_tests
	./order_book_tests

run-queue: spsc_queue_tests
	./spsc_queue_tests

run-controller: controller_tests
	./controller_tests

run-text-gateway: text_gateway_tests
	./text_gateway_tests

clean:
	rm -f $(TARGETS) $(OBJECTS) $(DEPENDENCIES)

-include $(DEPENDENCIES)