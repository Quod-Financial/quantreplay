#include <gmock/gmock.h>

#include "core/tools/trim.hpp"

namespace simulator::core::test {
namespace {

using namespace testing;  // NOLINT

TEST(CoreTrim, ReturnsEmptyTextForEmptyText) {
  ASSERT_THAT(trim(""), IsEmpty());
}

TEST(CoreTrim, ReturnsEmptyTextForTextOfTrimmedCharactersOnly) {
  ASSERT_THAT(trim(" \t\n\v\f\r"), IsEmpty());
}

TEST(CoreTrim, RemovesSurroundingWhitespacesByDefault) {
  ASSERT_THAT(trim(" \t\n\v\f\rtext \t\n\v\f\r"), Eq("text"));
}

TEST(CoreTrim, KeepsInnerWhitespaces) {
  ASSERT_THAT(trim(" inner text "), Eq("inner text"));
}

TEST(CoreTrim, RemovesSurroundingCharactersOfGivenSet) {
  ASSERT_THAT(trim("-+text+-", "+-"), Eq("text"));
}

TEST(CoreTrim, KeepsSurroundingCharacterOutsideGivenSet) {
  ASSERT_THAT(trim(" \vtext\v ", " \t\r\n"), Eq("\vtext\v"));
}

}  // namespace
}  // namespace simulator::core::test
