// Bulk synchronous OpenMP backend: lock-free output frontier, vertex or edge
// balanced push.
#pragma once

#include <omp.h>

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstring>
#include <utility>
#include <vector>

#include "pga/backends/seq.hpp"

namespace pga {
namespace omp {

// Frontiers with less work than this run on one thread: starting a team costs
// more than the work. Road networks have thousands of such supersteps.
inline constexpr std::uint64_t serial_work = 1024;

inline int team_size(int requested) { return requested > 0 ? requested : omp_get_max_threads(); }

// A bit set that threads can fill concurrently.
class AtomicBits {
 public:
  explicit AtomicBits(std::size_t bits) : words_((bits + 63) / 64) {}
  // True for exactly one caller per bit.
  bool set(vertex_t v) {
    const std::uint64_t mask = std::uint64_t{1} << (v % 64);
    std::atomic_ref<std::uint64_t> word(words_[v / 64]);
    if (word.load(std::memory_order_relaxed) & mask) return false;
    return (word.fetch_or(mask, std::memory_order_relaxed) & mask) == 0;
  }
  // Zeroes the whole word that holds v. Safe to call from several threads.
  void clear_word(vertex_t v) {
    std::atomic_ref<std::uint64_t>(words_[v / 64]).store(0, std::memory_order_relaxed);
  }

 private:
  std::vector<std::uint64_t> words_;
};

// Joins per-thread buffers into one array without a lock: a prefix sum over the
// buffer sizes gives each thread its offset, then all threads copy at once.
// Call from inside a parallel region, once per thread.
template <class T>
class Concatenator {
 public:
  explicit Concatenator(int max_threads) : offset_(static_cast<std::size_t>(max_threads) + 1) {}
  void merge(const std::vector<T>& local, std::vector<T>& out) {
    const auto id = static_cast<std::size_t>(omp_get_thread_num());
    offset_[id + 1] = local.size();
#pragma omp barrier
#pragma omp single
    {
      const auto team = static_cast<std::size_t>(omp_get_num_threads());
      offset_[0] = 0;
      for (std::size_t t = 0; t < team; ++t) offset_[t + 1] += offset_[t];
      out.resize(offset_[team]);
    }  // implicit barrier
    if (!local.empty()) {
      std::memcpy(out.data() + offset_[id], local.data(), local.size() * sizeof(T));
    }
  }

 private:
  std::vector<std::size_t> offset_;
};

// prefix[i] = number of edges of frontier vertices before position i.
template <class P>
std::vector<edge_t> edge_prefix(const Graph& g, const SparseFrontier& in, int threads) {
  const std::size_t size = in.size();
  std::vector<edge_t> prefix(size + 1, 0);
  std::vector<edge_t> block(static_cast<std::size_t>(threads) + 1, 0);
#pragma omp parallel num_threads(threads) if (size > serial_work)
  {
    const auto id = static_cast<std::size_t>(omp_get_thread_num());
    const auto team = static_cast<std::size_t>(omp_get_num_threads());
    const std::size_t begin = size * id / team;
    const std::size_t end = size * (id + 1) / team;
    edge_t sum = 0;
    for (std::size_t i = begin; i < end; ++i) {
      sum += push_degree<P>(g, in[i]);
      prefix[i + 1] = sum;
    }
    block[id + 1] = sum;
#pragma omp barrier
#pragma omp single
    for (std::size_t t = 0; t < team; ++t) block[t + 1] += block[t];
    for (std::size_t i = begin; i < end; ++i) prefix[i + 1] += block[id];
  }
  return prefix;
}

// Visits edges [first, last) of the push neighbourhood of src, counted across
// the outgoing list and then (for bidirectional programs) the incoming list.
template <class P, class Fn>
void for_edge_range(const Graph& g, vertex_t src, edge_t first, edge_t last, Fn&& fn) {
  edge_t skipped = 0;
  for_each_push_direction<P>(g, [&](const Adjacency& edges) {
    const edge_t degree = edges.degree(src);
    const edge_t from = std::max(first, skipped);
    const edge_t to = std::min(last, skipped + degree);
    for (edge_t i = from; i < to; ++i) {
      const edge_t e = edges.offsets[src] + (i - skipped);
      fn(edges.targets[e], edges.weights[e]);
    }
    skipped += degree;
  });
}

// Per-thread edge counts of one superstep.
class Work {
 public:
  explicit Work(int threads) : edges_(static_cast<std::size_t>(threads)) {}
  void add(std::uint64_t edges) {
    edges_[static_cast<std::size_t>(omp_get_thread_num())].value = edges;
  }
  void record(Stats* stats, bool parallel) const {
    if (!stats) return;
    std::uint64_t total = 0, most = 0;
    for (const Slot& s : edges_) {
      total += s.value;
      most = std::max(most, s.value);
    }
    stats->edges_inspected += total;
    if (parallel) {  // serial supersteps say nothing about balance
      stats->max_thread_edges += static_cast<double>(most);
      stats->mean_thread_edges += static_cast<double>(total) / static_cast<double>(edges_.size());
    }
  }

 private:
  struct alignas(64) Slot {
    std::uint64_t value = 0;
  };
  std::vector<Slot> edges_;
};

// Push with a reusable duplicate filter. `added` must be clear on entry and is
// clear again on return.
template <VertexProgram P>
SparseFrontier push(const policy::OmpBsp& p, const Graph& g, const SparseFrontier& in, P& program,
                    AtomicBits& added) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  const int threads = team_size(p.threads);
  const bool edge_balanced = p.balance == policy::Balance::Edge;
  std::vector<edge_t> prefix;
  edge_t edges = 0;
  if (edge_balanced) {
    prefix = edge_prefix<P>(g, in, threads);
    edges = prefix.back();
  } else {
    // Only decides whether the superstep is worth a thread team.
    for (std::size_t i = 0; i < in.size() && edges + in.size() <= serial_work; ++i) {
      edges += push_degree<P>(g, in[i]);
    }
  }
  const bool parallel = threads > 1 && edges + in.size() > serial_work;
  // More chunks than threads, handed out dynamically, absorbs uneven cache misses.
  const std::size_t chunks = parallel ? static_cast<std::size_t>(threads) * 8 : 1;

  SparseFrontier out;
  Concatenator<vertex_t> concatenate(threads);
  Work work(threads);
#pragma omp parallel num_threads(threads) if (parallel)
  {
    std::vector<vertex_t> local;
    std::uint64_t inspected = 0;
    const auto visit = [&](vertex_t src, vertex_t dst, weight_t w) {
      if (program.apply(dst, program.emit(src, w)) && added.set(dst)) local.push_back(dst);
    };
    if (edge_balanced) {
#pragma omp for schedule(dynamic, 1) nowait
      for (std::size_t c = 0; c < chunks; ++c) {
        const edge_t first = edges * c / chunks;
        const edge_t last = edges * (c + 1) / chunks;
        if (first == last) continue;
        // The frontier vertex that holds edge `first`.
        std::size_t i = static_cast<std::size_t>(
            std::upper_bound(prefix.begin(), prefix.end(), first) - prefix.begin() - 1);
        for (; i < in.size() && prefix[i] < last; ++i) {
          const vertex_t src = in[i];
          for_edge_range<P>(g, src, first > prefix[i] ? first - prefix[i] : 0, last - prefix[i],
                            [&](vertex_t dst, weight_t w) { visit(src, dst, w); });
        }
        inspected += last - first;
      }
    } else {
#pragma omp for schedule(dynamic, 64) nowait
      for (std::size_t i = 0; i < in.size(); ++i) {
        const vertex_t src = in[i];
        for_each_push_direction<P>(g, [&](const Adjacency& a) {
          for (edge_t e = a.offsets[src]; e < a.offsets[src + 1]; ++e) {
            visit(src, a.targets[e], a.weights[e]);
          }
          inspected += a.degree(src);
        });
      }
    }
    work.add(inspected);
    concatenate.merge(local, out.vertices());
  }
  // Every set bit belongs to an output vertex, so zeroing their words resets the filter.
#pragma omp parallel for num_threads(threads) if (out.size() > serial_work) schedule(static)
  for (std::size_t i = 0; i < out.size(); ++i) added.clear_word(out[i]);
  work.record(p.stats, parallel);
  if (p.stats) p.stats->activations += out.size();
  return out;
}

}  // namespace omp

inline SparseFrontier make_frontier(const policy::OmpBsp&, const Graph&, vertex_t source) {
  return SparseFrontier({source});
}

inline SparseFrontier make_full_frontier(const policy::OmpBsp& p, const Graph& g) {
  SparseFrontier f;
  f.vertices().resize(g.num_vertices());
#pragma omp parallel for num_threads(omp::team_size(p.threads)) schedule(static)
  for (vertex_t v = 0; v < g.num_vertices(); ++v) f.vertices()[v] = v;
  return f;
}

// fn must be safe to call for different vertices at the same time.
template <class Fn>
void compute(const policy::OmpBsp& p, const Graph& g, Fn&& fn) {
#pragma omp parallel for num_threads(omp::team_size(p.threads)) schedule(static)
  for (vertex_t v = 0; v < g.num_vertices(); ++v) fn(v);
}

template <class Fn>
double reduce_sum(const policy::OmpBsp& p, const Graph& g, Fn&& fn) {
  double total = 0;
#pragma omp parallel for num_threads(omp::team_size(p.threads)) schedule(static) \
    reduction(+ : total)
  for (vertex_t v = 0; v < g.num_vertices(); ++v) total += fn(v);
  return total;
}

template <class Pred>
SparseFrontier filter(const policy::OmpBsp& p, const Graph&, const SparseFrontier& in,
                      Pred&& keep) {
  const int threads = omp::team_size(p.threads);
  SparseFrontier out;
  omp::Concatenator<vertex_t> concatenate(threads);
#pragma omp parallel num_threads(threads)
  {
    std::vector<vertex_t> local;
#pragma omp for schedule(static) nowait
    for (std::size_t i = 0; i < in.size(); ++i) {
      if (keep(in[i])) local.push_back(in[i]);
    }
    concatenate.merge(local, out.vertices());
  }
  return out;  // order is preserved: static schedule, buffers joined by thread id
}

template <VertexProgram P>
SparseFrontier advance_push(const policy::OmpBsp& p, const Graph& g, const SparseFrontier& in,
                            P& program) {
  omp::AtomicBits added(g.num_vertices());
  return omp::push(p, g, in, program, added);
}

template <std::derived_from<policy::OmpBsp> Policy, VertexProgram P>
std::size_t enact(const Policy& p, const Graph& g, SparseFrontier frontier, P& program) {
  omp::AtomicBits added(g.num_vertices());
  std::size_t supersteps = 0;

  for (; !frontier.empty(); ++supersteps) {
    frontier = omp::push(p, g, frontier, program, added);
  }
  if (p.stats) p.stats->supersteps += supersteps;
  return supersteps;
}

template <class T>
void sync_values(const policy::OmpBsp&, const Graph&, std::vector<T>&) {}
template <class T>
void collect(const policy::OmpBsp&, const Graph&, std::vector<T>&) {}

}  // namespace pga
