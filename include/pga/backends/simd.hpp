// SIMD backend. It inherits every OpenMP operator and replaces the dense,
// regular kernels, where vector units can help. Sparse traversal runs the same
// scalar code as OmpBsp.
#pragma once

#include <vector>

#include "pga/backends/omp.hpp"

namespace pga {
namespace simd {

// True if the CPU executes AVX2. Without it the kernels fall back to scalar code.
bool has_avx2();

// Sum of values[ids[0..count)] using AVX2 gather. Ids must be below 2^31.
double gather_sum_avx2(const double* values, const vertex_t* ids, std::size_t count);

// Appends the ids of the set bits, skipping empty words four at a time.
void append_set_bits_avx2(const std::uint64_t* words, std::size_t first, std::size_t last,
                          std::vector<vertex_t>& out);

}  // namespace simd

inline void neighbor_sum(const policy::OmpSimd& p, const Graph& g,
                         const std::vector<double>& value, std::vector<double>& sum) {
  if (simd::has_avx2() && g.num_vertices() < (vertex_t{1} << 31)) {
    omp::gather_sum(p, g, value, sum, simd::gather_sum_avx2);
  } else {
    omp::gather_sum(p, g, value, sum, omp::scalar_sum);
  }
}

// fn must be a pure per vertex update: iterations may run in vector lanes.
template <class Fn>
void compute(const policy::OmpSimd& p, const Graph& g, Fn&& fn) {
#pragma omp parallel for simd num_threads(omp::team_size(p.threads)) schedule(static)
  for (vertex_t v = 0; v < g.num_vertices(); ++v) fn(v);
}

template <class Fn>
double reduce_sum(const policy::OmpSimd& p, const Graph& g, Fn&& fn) {
  double total = 0;
#pragma omp parallel for simd num_threads(omp::team_size(p.threads)) schedule(static) \
    reduction(+ : total)
  for (vertex_t v = 0; v < g.num_vertices(); ++v) total += fn(v);
  return total;
}

// Filter in two passes: the predicate is evaluated in vector lanes into a byte
// mask, then the survivors are packed.
template <class Pred>
SparseFrontier filter(const policy::OmpSimd& p, const Graph&, const SparseFrontier& in,
                      Pred&& keep) {
  const int threads = omp::team_size(p.threads);
  std::vector<std::uint8_t> mask(in.size());
  SparseFrontier out;
  omp::Concatenator<vertex_t> concatenate(threads);
#pragma omp parallel num_threads(threads)
  {
    std::vector<vertex_t> local;
#pragma omp for simd schedule(static)
    for (std::size_t i = 0; i < in.size(); ++i) mask[i] = keep(in[i]) ? 1 : 0;
#pragma omp for schedule(static) nowait
    for (std::size_t i = 0; i < in.size(); ++i) {
      if (mask[i]) local.push_back(in[i]);
    }
    concatenate.merge(local, out.vertices());
  }
  return out;
}

namespace simd {

// Dense bitmap to sparse list.
inline SparseFrontier sparse_from(const DenseFrontier& in, int threads) {
  if (!has_avx2()) return omp::sparse_from(in, threads);
  SparseFrontier out;
  omp::Concatenator<vertex_t> concatenate(threads);
  const std::size_t words = in.words().size();
#pragma omp parallel num_threads(threads)
  {
    std::vector<vertex_t> local;
    const auto id = static_cast<std::size_t>(omp_get_thread_num());
    const auto team = static_cast<std::size_t>(omp_get_num_threads());
    append_set_bits_avx2(in.words().data(), words * id / team, words * (id + 1) / team, local);
    concatenate.merge(local, out.vertices());
  }
  return out;
}

}  // namespace simd

inline SparseFrontier to_frontier(const policy::OmpSimd& p, const DenseFrontier& in) {
  return simd::sparse_from(in, omp::team_size(p.threads));
}

}  // namespace pga
