add_target_tests(
  TARGET ${COMPONENT_NAME}
  HEADERS
    mocks/trading_reply_receiver_mock.hpp
    test_utils/inline_service.hpp
    test_utils/matchers.hpp
    test_utils/utils.hpp
  UNIT_TESTS
    unit_tests/actions/order_execution_tests.cpp
    unit_tests/ladders/ladder_book_tests.cpp
    unit_tests/ladders/ladder_validator_tests.cpp
    unit_tests/ladders/tiered_levels_tests.cpp
    unit_tests/market_data/ladder_streamer_tests.cpp
    unit_tests/orders/execution_lookup_tests.cpp
    unit_tests/orders/ladder_order_tests.cpp
    unit_tests/quoting_engine_tests.cpp)
