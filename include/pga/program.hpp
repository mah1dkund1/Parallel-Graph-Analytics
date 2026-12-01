// The contract between algorithms and backends.
//
// The paper's edge function reads dist[src] and writes dist[dst] in one step.
// That needs both vertices in the same memory, so it cannot run over MPI. We
// split it in two halves joined by a message:
//
//   emit(src, w)       runs where src lives, only reads the state of src
//   apply(dst, msg)    runs where dst lives, only updates the state of dst
//
// Shared-memory backends call apply right after emit. The message-passing backend
// sends (dst, msg) to the owner of dst and calls apply there. The algorithm code
// is the same in both cases.
#pragma once

#include <concepts>
#include <type_traits>

#include "pga/graph.hpp"

namespace pga {

// Rules every program must follow so that it also works asynchronously:
//   * apply is atomic and returns true if it changed dst (dst becomes active)
//   * apply and combine give the same final state in any delivery order
//   * no global iteration counter: everything needed travels in the message
template <class P>
concept VertexProgram =
    std::is_trivially_copyable_v<typename P::message_t> &&  // can be sent as bytes
    requires(P p, const P cp, vertex_t v, weight_t w, typename P::message_t m) {
      { cp.emit(v, w) } -> std::same_as<typename P::message_t>;
      { p.apply(v, m) } -> std::same_as<bool>;
      // Merges two messages for the same vertex, to shrink MPI traffic.
      { P::combine(m, m) } -> std::same_as<typename P::message_t>;
      // Neutral element: combine(identity(), m) == m.
      { P::identity() } -> std::same_as<typename P::message_t>;
    };

// Extra requirement for pull traversal.
template <class P>
concept PullProgram = VertexProgram<P> && requires(const P p, vertex_t v) {
  // False once v cannot improve any more, so pull can skip it or stop early.
  { p.wants(v) } -> std::same_as<bool>;
};

// A program may declare `static constexpr bool bidirectional = true` to send
// messages along incoming edges too (weakly connected components).
template <class P>
constexpr bool is_bidirectional() {
  if constexpr (requires { P::bidirectional; }) return P::bidirectional;
  return false;
}

// A program may declare `static constexpr bool early_exit = true` when one
// update per vertex is final in level-synchronous order (BFS). Direction
// switching then expects pull to stop after the first active neighbour.
template <class P>
constexpr bool has_early_exit() {
  if constexpr (requires { P::early_exit; }) return P::early_exit;
  return false;
}

// Calls fn(adjacency) for each direction a push from a vertex follows.
template <class P, class Fn>
void for_each_push_direction(const Graph& g, Fn&& fn) {
  fn(g.out());
  if (is_bidirectional<P>() && g.directed()) fn(g.in());
}

// Edges a push from v follows.
template <class P>
edge_t push_degree(const Graph& g, vertex_t v) {
  edge_t d = g.out().degree(v);
  if (is_bidirectional<P>() && g.directed()) d += g.in().degree(v);
  return d;
}

}  // namespace pga
