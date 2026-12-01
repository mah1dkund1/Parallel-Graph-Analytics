// Basic types shared by every layer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace pga {

using vertex_t = std::uint32_t;  // vertex id
using edge_t = std::uint64_t;    // edge index (com-Orkut has > 2^27 arcs)
using weight_t = std::uint32_t;  // integer weights, so SSSP results match exactly
using dist_t = std::uint32_t;    // BFS depth or SSSP distance

inline constexpr dist_t unreached = std::numeric_limits<dist_t>::max();

}  // namespace pga
