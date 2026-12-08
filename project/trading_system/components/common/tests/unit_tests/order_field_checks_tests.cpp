#include <gtest/gtest.h>

#include "common/order_field_checks.hpp"
#include "core/domain/attributes.hpp"
#include "test_utils/utils.hpp"

namespace simulator::trading_system::test {
namespace {

TEST(TradingSystemIsSupportedOrderSide, RejectsUnknownSide) {
  ASSERT_FALSE(is_supported_order_side(invalid_enum_value<Side::Option>()));
}

TEST(TradingSystemIsSupportedOrderSide, AcceptsBuy) {
  ASSERT_TRUE(is_supported_order_side(Side::Option::Buy));
}

TEST(TradingSystemIsSupportedOrderSide, AcceptsSell) {
  ASSERT_TRUE(is_supported_order_side(Side::Option::Sell));
}

TEST(TradingSystemIsSupportedOrderSide, AcceptsSellShort) {
  ASSERT_TRUE(is_supported_order_side(Side::Option::SellShort));
}

TEST(TradingSystemIsSupportedOrderSide, AcceptsSellShortExempt) {
  ASSERT_TRUE(is_supported_order_side(Side::Option::SellShortExempt));
}

}  // namespace
}  // namespace simulator::trading_system::test
