CXX := clang++
CMAKE := cmake

QUICKFIX_SOURCE_DIR := external/quickfix
QUICKFIX_BUILD_DIR := build/quickfix
QUICKFIX_LIBRARY := $(QUICKFIX_BUILD_DIR)/lib/libquickfix.a
QUICKFIX_CPPFLAGS := -isystem $(QUICKFIX_SOURCE_DIR)/src/C++

TARGETS := order_book_tests spsc_queue_tests controller_tests text_gateway_tests \
           fix_message_converter_tests fix_receipt_encoder_tests server tcp_client

ORDER_BOOK_OBJECTS := src/Match.o tests/TestMatching.o
QUEUE_OBJECTS := tests/TestSpscQueue.o
CONTROLLER_OBJECTS := src/Match.o src/MatchingEngineController.o tests/TestController.o
TEXT_GATEWAY_OBJECTS := src/TextGateway.o tests/TestTextGateway.o
FIX_MESSAGE_CONVERTER_TEST_OBJECTS := src/FixMessageConverter.o tests/TestFixMessageConverter.o
FIX_RECEIPT_ENCODER_TEST_OBJECTS := src/FixReceiptEncoder.o tests/TestFixReceiptEncoder.o
FIX_TRANSLATION_OBJECTS := $(FIX_MESSAGE_CONVERTER_TEST_OBJECTS) \
                           $(FIX_RECEIPT_ENCODER_TEST_OBJECTS)
SERVER_OBJECTS := src/ServerMain.o src/TcpServer.o src/TextGateway.o src/MatchingEngineController.o src/Match.o
CLIENT_OBJECTS := src/TcpClient.o

OBJECTS := $(sort $(ORDER_BOOK_OBJECTS) $(QUEUE_OBJECTS) $(CONTROLLER_OBJECTS) \
                  $(TEXT_GATEWAY_OBJECTS) $(FIX_MESSAGE_CONVERTER_TEST_OBJECTS) \
                  $(FIX_RECEIPT_ENCODER_TEST_OBJECTS) \
                  $(SERVER_OBJECTS) $(CLIENT_OBJECTS))
DEPENDENCIES := $(OBJECTS:.o=.d)

CPPFLAGS := -Iinclude -MMD -MP
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g -O0 \
            -fsanitize=address,undefined -fno-omit-frame-pointer -pthread
LDFLAGS := -fsanitize=address,undefined -pthread

.PHONY: all run run-order-book run-queue run-controller run-text-gateway \
        run-fix-translation clean

all: $(TARGETS)

order_book_tests: $(ORDER_BOOK_OBJECTS)
	$(CXX) $(ORDER_BOOK_OBJECTS) $(LDFLAGS) -o $@

spsc_queue_tests: $(QUEUE_OBJECTS)
	$(CXX) $(QUEUE_OBJECTS) $(LDFLAGS) -o $@

controller_tests: $(CONTROLLER_OBJECTS)
	$(CXX) $(CONTROLLER_OBJECTS) $(LDFLAGS) -o $@

text_gateway_tests: $(TEXT_GATEWAY_OBJECTS)
	$(CXX) $(TEXT_GATEWAY_OBJECTS) $(LDFLAGS) -o $@

fix_message_converter_tests: $(FIX_MESSAGE_CONVERTER_TEST_OBJECTS) $(QUICKFIX_LIBRARY)
	$(CXX) $(FIX_MESSAGE_CONVERTER_TEST_OBJECTS) $(QUICKFIX_LIBRARY) $(LDFLAGS) -o $@

fix_receipt_encoder_tests: $(FIX_RECEIPT_ENCODER_TEST_OBJECTS) $(QUICKFIX_LIBRARY)
	$(CXX) $(FIX_RECEIPT_ENCODER_TEST_OBJECTS) $(QUICKFIX_LIBRARY) $(LDFLAGS) -o $@

server: $(SERVER_OBJECTS)
	$(CXX) $(SERVER_OBJECTS) $(LDFLAGS) -o $@

tcp_client: $(CLIENT_OBJECTS)
	$(CXX) $(CLIENT_OBJECTS) $(LDFLAGS) -o $@

%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(FIX_TRANSLATION_OBJECTS): CPPFLAGS += $(QUICKFIX_CPPFLAGS)
$(FIX_TRANSLATION_OBJECTS): $(QUICKFIX_LIBRARY)

$(QUICKFIX_LIBRARY):
	$(CMAKE) -S $(QUICKFIX_SOURCE_DIR) -B $(QUICKFIX_BUILD_DIR) \
		-DQUICKFIX_SHARED_LIBS=OFF \
		-DQUICKFIX_EXAMPLES=OFF \
		-DQUICKFIX_TESTS=OFF \
		-DQUICKFIX_LIB_OUTPUT_DIR=$(abspath $(QUICKFIX_BUILD_DIR)/lib) \
		-DCMAKE_BUILD_TYPE=Debug \
		-DCMAKE_CXX_COMPILER=$(CXX)
	$(CMAKE) --build $(QUICKFIX_BUILD_DIR) --target quickfix --parallel

run: all
	./order_book_tests
	./spsc_queue_tests
	./controller_tests
	./text_gateway_tests
	./fix_message_converter_tests
	./fix_receipt_encoder_tests

run-order-book: order_book_tests
	./order_book_tests

run-queue: spsc_queue_tests
	./spsc_queue_tests

run-controller: controller_tests
	./controller_tests

run-text-gateway: text_gateway_tests
	./text_gateway_tests

run-fix-translation: fix_message_converter_tests fix_receipt_encoder_tests
	./fix_message_converter_tests
	./fix_receipt_encoder_tests

clean:
	rm -f $(TARGETS) $(OBJECTS) $(DEPENDENCIES)
	rm -rf $(QUICKFIX_BUILD_DIR)

-include $(DEPENDENCIES)
