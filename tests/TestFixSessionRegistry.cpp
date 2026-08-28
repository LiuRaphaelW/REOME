#include "FixSessionRegistry.hpp"

#include <cassert>
#include <iostream>
#include <variant>

namespace {
FIX::SessionID sessionId(const std::string& target) {
    return FIX::SessionID{"FIX.4.4", "REOME", target};
}

DecodedFixNewOrder order(
    const std::string& clOrdId,
    Side side = Side::Buy,
    const std::string& symbol = "REOME"
) {
    return DecodedFixNewOrder{
        clOrdId,
        symbol,
        side,
        10025,
        10,
        OrderType::Limit,
        TimeInForce::GTC
    };
}

DecodedFixCancel cancel(
    const std::string& clOrdId,
    const std::string& origClOrdId,
    Side side = Side::Buy,
    const std::string& symbol = "REOME"
) {
    return DecodedFixCancel{clOrdId, origClOrdId, symbol, side};
}

template<typename Function>
void assertRegistryError(FixRegistryErrorCode code, Function function) {
    bool threw = false;
    try {
        function();
    } catch (const FixRegistryError& error) {
        threw = true;
        assert(error.code() == code);
    }
    assert(threw);
}

void registerAndLogOn(
    FixSessionRegistry& registry,
    const FIX::SessionID& fixSessionId,
    ClientSessionId clientSessionId,
    ClientId clientId
) {
    registry.registerSession(fixSessionId, clientSessionId, clientId);
    registry.setLoggedOn(fixSessionId, true);
}

void testSessionRegistrationAndUnknownSessions() {
    FixSessionRegistry registry;
    const FIX::SessionID configured = sessionId("CLIENT1");
    registry.registerSession(configured, 17, 42);

    auto context = registry.sessionContext(configured);
    assert(context.has_value());
    assert(context->clientSessionId == 17);
    assert(context->clientId == 42);
    assert(!context->loggedOn);
    assert(!registry.sessionContext(sessionId("UNKNOWN")).has_value());

    assertRegistryError(FixRegistryErrorCode::SessionNotLoggedOn, [&] {
        registry.prepareNewOrder(configured, order("A"));
    });
    assertRegistryError(FixRegistryErrorCode::UnknownSession, [&] {
        registry.prepareNewOrder(sessionId("UNKNOWN"), order("A"));
    });
}

void testUniqueIdentifiersAndRequestLookup() {
    FixSessionRegistry registry;
    const FIX::SessionID session = sessionId("CLIENT1");
    registerAndLogOn(registry, session, 17, 42);

    InboundCommand first = registry.prepareNewOrder(session, order("A"));
    InboundCommand second = registry.prepareNewOrder(session, order("B"));
    const auto& firstSubmit = std::get<SubmitOrderCommand>(first.command);
    const auto& secondSubmit = std::get<SubmitOrderCommand>(second.command);

    assert(first.sessionId == 17);
    assert(firstSubmit.order.id == 0);
    assert(firstSubmit.order.clientId == 42);
    assert(firstSubmit.order.clientOrderId != secondSubmit.order.clientOrderId);
    assert(firstSubmit.requestId != secondSubmit.requestId);

    auto request = registry.requestContext(firstSubmit.requestId);
    assert(request.has_value());
    assert(request->kind == FixRequestKind::Submit);
    assert(request->fixSessionId == session);
    assert(request->clientSessionId == 17);
    assert(request->clientId == 42);
    assert(request->clOrdId == "A");
    assert(request->enginePending);
}

void testDuplicateClOrdId() {
    FixSessionRegistry registry;
    const FIX::SessionID session = sessionId("CLIENT1");
    registerAndLogOn(registry, session, 1, 10);
    registry.prepareNewOrder(session, order("A"));

    assertRegistryError(FixRegistryErrorCode::DuplicateClOrdId, [&] {
        registry.prepareNewOrder(session, order("A"));
    });
}

void testCancellationValidation() {
    FixSessionRegistry registry;
    const FIX::SessionID session = sessionId("CLIENT1");
    registerAndLogOn(registry, session, 1, 10);

    assertRegistryError(FixRegistryErrorCode::UnknownOrigClOrdId, [&] {
        registry.prepareCancel(session, cancel("C-UNKNOWN", "UNKNOWN"));
    });

    InboundCommand inbound = registry.prepareNewOrder(session, order("A"));
    const RequestId requestId = std::get<SubmitOrderCommand>(
        inbound.command
    ).requestId;
    registry.associateOrder(requestId, 88);
    registry.setOrderActive(88, true);

    assertRegistryError(FixRegistryErrorCode::SideMismatch, [&] {
        registry.prepareCancel(
            session,
            cancel("C-SIDE", "A", Side::Sell)
        );
    });
    assertRegistryError(FixRegistryErrorCode::SymbolMismatch, [&] {
        registry.prepareCancel(
            session,
            cancel("C-SYMBOL", "A", Side::Buy, "OTHER")
        );
    });

    InboundCommand cancellation = registry.prepareCancel(
        session,
        cancel("C-VALID", "A")
    );
    const auto& command = std::get<CancelCommand>(cancellation.command);
    assert(command.clientOrderId ==
           std::get<SubmitOrderCommand>(inbound.command).order.clientOrderId);
    assert(command.clientId == 10);
    auto request = registry.requestContext(command.requestId);
    assert(request.has_value());
    assert(request->kind == FixRequestKind::Cancel);
    assert(request->clOrdId == "C-VALID");
    assert(request->origClOrdId == "A");
}

void testOrderAssociationActivityAndExecutionState() {
    FixSessionRegistry registry;
    const FIX::SessionID session = sessionId("CLIENT1");
    registerAndLogOn(registry, session, 1, 10);
    InboundCommand inbound = registry.prepareNewOrder(session, order("A"));
    const RequestId requestId = std::get<SubmitOrderCommand>(
        inbound.command
    ).requestId;

    FixOrderContext associated = registry.associateOrder(requestId, 99);
    assert(associated.orderId == 99);
    assert(!associated.active);
    assert(registry.orderContext(99)->clOrdId == "A");

    FixOrderContext active = registry.setOrderActive(99, true);
    assert(active.active);
    FixOrderContext partial = registry.recordTrade(99, 4, 10025);
    assert(partial.active);
    assert(partial.cumulativeQuantity == 4);
    assert(partial.cumulativeNotional == 40100);
    FixOrderContext filled = registry.recordTrade(99, 6, 10020);
    assert(!filled.active);
    assert(filled.cumulativeQuantity == 10);
    assert(filled.cumulativeNotional == 100220);

    registry.finishRequest(requestId);
    assert(!registry.requestContext(requestId)->enginePending);
}

void testIndependentSessionsAndOwnership() {
    FixSessionRegistry registry;
    const FIX::SessionID firstSession = sessionId("CLIENT1");
    const FIX::SessionID secondSession = sessionId("CLIENT2");
    registerAndLogOn(registry, firstSession, 1, 10);
    registerAndLogOn(registry, secondSession, 2, 20);

    InboundCommand first = registry.prepareNewOrder(
        firstSession,
        order("SAME")
    );
    const auto& firstSubmit = std::get<SubmitOrderCommand>(first.command);
    registry.associateOrder(firstSubmit.requestId, 1);
    registry.setOrderActive(1, true);

    assertRegistryError(FixRegistryErrorCode::OwnershipMismatch, [&] {
        registry.prepareCancel(
            secondSession,
            cancel("CROSS-CANCEL", "SAME", Side::Buy)
        );
    });

    InboundCommand second = registry.prepareNewOrder(
        secondSession,
        order("SAME", Side::Sell)
    );
    const auto& secondSubmit = std::get<SubmitOrderCommand>(second.command);
    assert(firstSubmit.order.clientOrderId != secondSubmit.order.clientOrderId);
    assert(firstSubmit.requestId != secondSubmit.requestId);
}
}

int main() {
    testSessionRegistrationAndUnknownSessions();
    testUniqueIdentifiersAndRequestLookup();
    testDuplicateClOrdId();
    testCancellationValidation();
    testOrderAssociationActivityAndExecutionState();
    testIndependentSessionsAndOwnership();

    std::cout << "All FIX session registry tests passed.\n";
}
