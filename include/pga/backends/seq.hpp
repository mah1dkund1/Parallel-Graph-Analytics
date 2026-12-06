// Serial backend. It is the reference implementation of every operator: other
// backends provide these same functions for their own policy type.
//
//   make_frontier, make_full_frontier   initial active set
//   compute, reduce_sum                 per vertex work
//   filter, advance_push, advance_pull  frontier operators
//   neighbor_sum                        dense gather over incoming edges
//   sync_values, collect                make remote values visible (MPI only)
//   enact                               loop and convergence condition
#pragma once

#include <time.h>

#include <chrono>
#include <utility>
#include <vector>

#include "pga/frontier.hpp"
#include "pga/graph.hpp"
#include "pga/policy.hpp"
#include "pga/program.hpp"

namespace pga {

// Seconds since an arbitrary start. On Linux this is the raw hardware clock: the normal
// one is sped up or slowed down by time synchronisation, under WSL2 by up to 8 percent.
inline double wall_seconds() {
#ifdef CLOCK_MONOTONIC_RAW
  timespec now{};
  clock_gettime(CLOCK_MONOTONIC_RAW, &now);
  return static_cast<double>(now.tv_sec) + static_cast<double>(now.tv_nsec) * 1e-9;
#else
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
#endif
}

// Adds the life time of the object to a counter, if there is one.
class ScopedTimer {
 public:
  explicit ScopedTimer(double* total) : total_(total), start_(wall_seconds()) {}
  ~ScopedTimer() {
    if (total_) *total_ += wall_seconds() - start_;
  }
  ScopedTimer(const ScopedTimer&) = delete;
  ScopedTimer& operator=(const ScopedTimer&) = delete;

 private:
  double* total_;
  double start_;
};

// The initial frontier holding one source vertex.
inline SparseFrontier make_frontier(const policy::Seq&, const Graph&, vertex_t source) {
  return SparseFrontier({source});
}

// The initial frontier holding every vertex.
inline SparseFrontier make_full_frontier(const policy::Seq&, const Graph& g) {
  SparseFrontier f;
  f.vertices().reserve(g.num_vertices());
  for (vertex_t v = 0; v < g.num_vertices(); ++v) f.add(v);
  return f;
}

// Calls fn(v) for every vertex.
template <class Fn>
void compute(const policy::Seq&, const Graph& g, Fn&& fn) {
  for (vertex_t v = 0; v < g.num_vertices(); ++v) fn(v);
}

// Returns the sum of fn(v) over every vertex.
template <class Fn>
double reduce_sum(const policy::Seq&, const Graph& g, Fn&& fn) {
  double total = 0;
  for (vertex_t v = 0; v < g.num_vertices(); ++v) total += fn(v);
  return total;
}

// Keeps the frontier vertices for which keep(v) is true.
template <class Pred>
SparseFrontier filter(const policy::Seq&, const Graph&, const SparseFrontier& in, Pred&& keep) {
  SparseFrontier out;
  for (vertex_t v : in) {
    if (keep(v)) out.add(v);
  }
  return out;
}

// Push traversal: sends a message along every outgoing edge of the frontier.
// The result holds each activated vertex once.
template <VertexProgram P>
SparseFrontier advance_push(const policy::Seq& p, const Graph& g, const SparseFrontier& in,
                            P& program) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  SparseFrontier out;
  DenseFrontier added(g.num_vertices());
  std::uint64_t inspected = 0;
  for (vertex_t src : in) {
    for_each_push_direction<P>(g, [&](const Adjacency& edges) {
      for (edge_t e = edges.offsets[src]; e < edges.offsets[src + 1]; ++e) {
        const vertex_t dst = edges.targets[e];
        if (program.apply(dst, program.emit(src, edges.weights[e])) && !added.contains(dst)) {
          added.add(dst);
          out.add(dst);
        }
      }
      inspected += edges.degree(src);
    });
  }
  if (p.stats) {
    p.stats->edges_inspected += inspected;
    p.stats->activations += out.size();
  }
  return out;
}

// Pull traversal: every vertex that still wants updates reads its incoming
// edges from active sources, and stops once it is satisfied.
template <PullProgram P>
DenseFrontier advance_pull(const policy::Seq& p, const Graph& g, const DenseFrontier& in,
                           P& program) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  DenseFrontier out(g.num_vertices());
  std::uint64_t inspected = 0;
  for (vertex_t dst = 0; dst < g.num_vertices(); ++dst) {
    const auto gather = [&](const Adjacency& edges) {
      for (edge_t e = edges.offsets[dst]; e < edges.offsets[dst + 1] && program.wants(dst); ++e) {
        const vertex_t src = edges.targets[e];
        ++inspected;
        if (in.contains(src) && program.apply(dst, program.emit(src, edges.weights[e]))) {
          out.add(dst);
        }
      }
    };
    gather(g.in());
    if (is_bidirectional<P>() && g.directed()) gather(g.out());
  }
  if (p.stats) p.stats->edges_inspected += inspected;
  return out;
}

// sum[v] = sum of value[u] over the incoming edges (u, v).
inline void neighbor_sum(const policy::Seq& p, const Graph& g, const std::vector<double>& value,
                         std::vector<double>& sum) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  const Adjacency& in = g.in();
  for (vertex_t v = 0; v < g.num_vertices(); ++v) {
    double total = 0;
    for (vertex_t u : in.neighbors(v)) total += value[u];
    sum[v] = total;
  }
  if (p.stats) p.stats->edges_inspected += in.num_edges();
}

// Shared memory: every value is already visible and the result is complete.
template <class T>
void sync_values(const policy::Seq&, const Graph&, std::vector<T>&) {}
template <class T>
void collect(const policy::Seq&, const Graph&, std::vector<T>&) {}

// Loop and convergence condition: advance until no vertex is active. The whole
// loop is chosen by the policy, because the asynchronous backend has no
// supersteps and MPI must test convergence across all ranks.
// Returns the number of supersteps.
template <VertexProgram P>
std::size_t enact(const policy::Seq& p, const Graph& g, SparseFrontier frontier, P& program) {
  std::size_t supersteps = 0;
  for (; !frontier.empty(); ++supersteps) {
    frontier = advance_push(p, g, frontier, program);
  }
  if (p.stats) p.stats->supersteps += supersteps;
  return supersteps;
}

}  // namespace pga
