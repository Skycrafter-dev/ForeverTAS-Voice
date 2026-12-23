#pragma once
// The most work one request may take. The host stops the module at its fuel limit, which loses the request, and
// disables voice after a few of those; a request that asks for more than this is refused in words well before.
//
// The count is qtliteWork (qtlite.h), so the limit falls at the same place on every machine. Once it is reached the
// entry points of the parsers (ParseLocalIntent, ParseLocalProgram, MatchFrames, NormalizeSpoken, post052::Parse ...)
// answer nothing, and fvoice::Understand replaces whatever came out by a refusal. Four readings of a real command need
// at most about 270'000; at the limit a request has used up to about 40M of the 60M fuel. tests/request_cost.py holds
// the worst cases.
#include <QString>
#include <cstdint>

namespace fvoice {
constexpr std::uint64_t kMostWork = 290'000;
// The most steps in one answer (INTERFACE.md section 5): the app takes a longer program for a fault of the module.
constexpr int kMostSteps = 16;
inline constexpr char kTooMuchWork[] = "That is too much at once. Say one command at a time. Nothing changed.";
inline bool OutOfWork() { return qtliteWork > kMostWork; }
inline void StopWork() { if (!OutOfWork()) qtliteWork = kMostWork + 1; }
}  // namespace fvoice
