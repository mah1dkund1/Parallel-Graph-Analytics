// Baseline that follows the design of the paper (Listing 3): a parallel loop
// over the frontier, one std::mutex around the output frontier, atomic updates
// and no duplicate removal. The paper uses std::for_each with a parallel
// execution policy; OpenMP threads replace it here so that thread counts can be
// controlled like in the other backends.
#pragma once

#include <omp.h>

#include <mutex>
#include <vector>

#include "pga/backends/omp.hpp"

namespace pga {

inline SparseFrontier make_frontier(const policy::PaperMutex&, const Graph&, vertex_t source) {
  return SparseFrontier({source});
}

inline SparseFrontier make_full_frontier(const policy::PaperMutex&, const Graph& g) {
  return make_full_frontier(policy::OmpBsp{}, g);
}

template <VertexProgram P>
SparseFrontier advance_push(const policy::PaperMutex& p, const Graph& g, const SparseFrontier& in,
                            P& program) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  const int threads = omp::team_size(p.threads);
  std::mutex mutex;
  SparseFrontier out;
  omp::Work work(threads);
#pragma omp parallel num_threads(threads)
  {
    std::uint64_t inspected = 0;
#pragma omp for schedule(dynamic, 64) nowait
    for (std::size_t i = 0; i < in.size(); ++i) {
      const vertex_t src = in[i];
      for_each_push_direction<P>(g, [&](const Adjacency& edges) {
        for (edge_t e = edges.offsets[src]; e < edges.offsets[src + 1]; ++e) {
          const vertex_t dst = edges.targets[e];
          if (program.apply(dst, program.emit(src, edges.weights[e]))) {
            const std::lock_guard<std::mutex> guard(mutex);
            out.add(dst);
          }
        }
        inspected += edges.degree(src);
      });
    }
    work.add(inspected);
  }
  work.record(p.stats, threads > 1);
  if (p.stats) p.stats->activations += out.size();
  return out;
}

// The paper only gives the push traversal, so the dense operators reuse OpenMP.
template <class Fn>
void compute(const policy::PaperMutex& p, const Graph& g, Fn&& fn) {
  compute(policy::OmpBsp{.threads = p.threads}, g, fn);
}
template <class Fn>
double reduce_sum(const policy::PaperMutex& p, const Graph& g, Fn&& fn) {
  return reduce_sum(policy::OmpBsp{.threads = p.threads}, g, fn);
}
inline void neighbor_sum(const policy::PaperMutex& p, const Graph& g,
                         const std::vector<double>& value, std::vector<double>& sum) {
  neighbor_sum(policy::OmpBsp{.threads = p.threads, .balance = policy::Balance::Vertex,
                              .stats = p.stats},
               g, value, sum);
}
template <class T>
void sync_values(const policy::PaperMutex&, const Graph&, std::vector<T>&) {}
template <class T>
void collect(const policy::PaperMutex&, const Graph&, std::vector<T>&) {}

template <VertexProgram P>
std::size_t enact(const policy::PaperMutex& p, const Graph& g, SparseFrontier frontier,
                  P& program) {
  std::size_t supersteps = 0;
  for (; !frontier.empty(); ++supersteps) {
    frontier = advance_push(p, g, frontier, program);
  }
  if (p.stats) p.stats->supersteps += supersteps;
  return supersteps;
}

}  // namespace pga
