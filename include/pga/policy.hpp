// Execution policies are tag types. A backend adds one tag here and overloads
// the operators for it in include/pga/backends/. Algorithm code never changes.
#pragma once

namespace pga::policy {

struct Seq {};
inline constexpr Seq seq{};

// To be added: OmpBsp, OmpAsync, OmpSimd, MpiBsp.

}  // namespace pga::policy
