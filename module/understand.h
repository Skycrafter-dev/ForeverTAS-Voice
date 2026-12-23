// The voice module's one entry point: a request document (INTERFACE.md section 4)
// in, a response document (section 5) out. Pure: no I/O, no clock, no globals
// that change between calls.
#pragma once
#include <string>

namespace fvoice {
constexpr int kInterface = 1;
constexpr const char *kModuleVersion = "0.5.0-preview.62r2";
// Capabilities document (section 3); returns {"ok":true} or {"ok":false,"error":...}.
std::string Init(const std::string &capabilities);
bool HasAdvertisedCapability(const std::string &name);
std::string Understand(const std::string &request);
// Module metadata (section 7).
std::string Info();
}  // namespace fvoice
