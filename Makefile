CXX := clang++

TARGETS := order_book_tests spsc_queue_tests controller_tests

ORDER_BOOK_OBJECTS := src/Match.o tests/TestMatching.o
QUEUE_OBJECTS := tests/TestSpscQueue.o
CONTROLLER_OBJECTS := src/Match.o src/MatchingEngineController.o tests/TestController.o

OBJECTS := $(sort $(ORDER_BOOK_OBJECTS) $(QUEUE_OBJECTS) $(CONTROLLER_OBJECTS))
DEPENDENCIES := $(OBJECTS:.o=.d)

CPPFLAGS := -Iinclude -MMD -MP
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g -O0 \
            -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS := -fsanitize=address,undefined

.PHONY: all run run-order-book run-queue run-controller clean

all: $(TARGETS)

order_book_tests: $(ORDER_BOOK_OBJECTS)
	$(CXX) $(ORDER_BOOK_OBJECTS) $(LDFLAGS) -o $@

spsc_queue_tests: $(QUEUE_OBJECTS)
	$(CXX) $(QUEUE_OBJECTS) $(LDFLAGS) -o $@

controller_tests: $(CONTROLLER_OBJECTS)
	$(CXX) $(CONTROLLER_OBJECTS) $(LDFLAGS) -o $@

%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

run: all
	./order_book_tests
	./spsc_queue_tests
	./controller_tests

run-order-book: order_book_tests
	./order_book_tests

run-queue: spsc_queue_tests
	./spsc_queue_tests

run-controller: controller_tests
	./controller_tests

clean:
	rm -f $(TARGETS) $(OBJECTS) $(DEPENDENCIES)

-include $(DEPENDENCIES)