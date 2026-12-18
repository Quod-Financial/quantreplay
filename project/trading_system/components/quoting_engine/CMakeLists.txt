set(COMPONENT_NAME ${PROJECT_NAME}_quoting_engine)

#------------------------------------------------------------------------------#

add_static_library(
  NAME ${COMPONENT_NAME}
  ALIAS ts::quoting_engine
  HEADERS
    ih/actions/ladder_actions.hpp
    ih/ladders/execution_failure.hpp
    ih/ladders/ladder.hpp
    ih/ladders/ladder_book.hpp
    ih/ladders/ladder_validator.hpp
    ih/ladders/tiered_levels.hpp
    ih/market_data/ladder_streamer.hpp
    ih/orders/execution_lookup.hpp
    ih/orders/ladder_order.hpp
    ih/implementation.hpp
    include/quoting_engine/ladder_id_generator.hpp
    include/quoting_engine/quoting_engine.hpp
  SOURCES
    src/actions/ladder_cancellation.cpp
    src/actions/ladder_publication.cpp
    src/actions/order_execution.cpp
    src/ladders/ladder_book.cpp
    src/ladders/ladder_id_generator.cpp
    src/ladders/ladder_validator.cpp
    src/ladders/tiered_levels.cpp
    src/market_data/ladder_streamer.cpp
    src/orders/execution_lookup.cpp
    src/orders/ladder_order.cpp
    src/implementation.cpp
    src/quoting_engine.cpp
  PUBLIC_INCLUDE_DIRECTORIES
    ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE_INCLUDE_DIRECTORIES
    ${CMAKE_CURRENT_SOURCE_DIR}
  PUBLIC_DEPENDENCIES
    ts::common
    ts::idgen
    ts::runtime
    simulator::protocol
  PRIVATE_DEPENDENCIES
    fmt::fmt
    Microsoft.GSL::GSL
    simulator::core
    simulator::middleware
    simulator::log
    tl::expected)

#------------------------------------------------------------------------------#

add_subdirectory(tests)
