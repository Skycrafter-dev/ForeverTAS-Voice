// Voice module shim: the input-event limit the input-script parser checks.
#pragma once
#include <cstddef>
namespace forevervalidator::experimental {
inline constexpr std::size_t kMaximumSearchInputEvents = 1024u * 1024u;
}
