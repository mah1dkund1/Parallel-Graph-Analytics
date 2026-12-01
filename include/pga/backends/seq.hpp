// Serial backend. It is the reference implementation of every operator: a new
// backend provides these same overloads for its own policy type.
#pragma once

#include <utility>

#include "pga/frontier.hpp"
#include "pga/graph.hpp"
#include "pga/policy.hpp"
#include "pga/program.hpp"

namespace pga {

// The initial frontier holding one source vertex. (MPI: only its owner adds it.)
inline SparseFrontier make_frontier(policy::Seq, const Graph&, vertex_t source) {
  return SparseFrontier({source});
}

// The initial frontier holding every vertex. (MPI: every owned vertex.)
inline SparseFrontier make_full_frontier(policy::Seq, const Graph& g) {
  SparseFrontier f;
  f.vertices().reserve(g.num_vertices());
  for (vertex_t v = 0; v < g.num_vertices(); ++v) f.add(v);
  return f;
}

// Calls fn(v) for every vertex.
template <class Fn>
void compute(policy::Seq, const Graph& g, Fn&& fn) {
  for (vertex_t v = 0; v < g.num_vertices(); ++v) fn(v);
}

// Keeps the frontier vertices for which keep(v) is true.
template <class Pred>
SparseFrontier filter(policy::Seq, const SparseFrontier& in, Pred&& keep) {
  SparseFrontier out;
  for (vertex_t v : in) {
    if (keep(v)) out.add(v);
  }
  return out;
}

// Push traversal: sends a message along every outgoing edge of the frontier.
// The result holds each activated vertex once.
template <VertexProgram P>
SparseFrontier advance_push(policy::Seq, const Graph& g, const SparseFrontier& in, P& program) {
  SparseFrontier out;
  DenseFrontier added(g.num_vertices());
  const Adjacency& edges = g.out();
  for (vertex_t src : in) {
    for (edge_t e = edges.offsets[src]; e < edges.offsets[src + 1]; ++e) {
      const vertex_t dst = edges.targets[e];
      if (program.apply(dst, program.emit(src, edges.weights[e])) && !added.contains(dst)) {
        added.add(dst);
        out.add(dst);
      }
    }
  }
  return out;
}

// Pull traversal: every vertex that still wants updates reads its incoming
// edges from active sources, and stops once it is satisfied.
template <PullProgram P>
DenseFrontier advance_pull(policy::Seq, const Graph& g, const DenseFrontier& in, P& program) {
  DenseFrontier out(g.num_vertices());
  const Adjacency& edges = g.in();
  for (vertex_t dst = 0; dst < g.num_vertices(); ++dst) {
    for (edge_t e = edges.offsets[dst]; e < edges.offsets[dst + 1] && program.wants(dst); ++e) {
      const vertex_t src = edges.targets[e];
      if (in.contains(src) && program.apply(dst, program.emit(src, edges.weights[e]))) {
        out.add(dst);
      }
    }
  }
  return out;
}

// Loop and convergence condition: advance until no vertex is active. The whole
// loop is chosen by the policy, because the asynchronous backend has no
// supersteps and MPI must test convergence across all ranks.
// Returns the number of supersteps.
template <VertexProgram P>
std::size_t enact(policy::Seq p, const Graph& g, SparseFrontier frontier, P& program) {
  std::size_t supersteps = 0;
  for (; !frontier.empty(); ++supersteps) {
    frontier = advance_push(p, g, frontier, program);
  }
  return supersteps;
}

}  // namespace pga
