// Asynchronous backend (the paper's par_nosync, which it leaves empty). There are
// no supersteps and no barriers: threads take chunks of active vertices from a
// shared worklist, and newly activated vertices go straight back onto it.
#pragma once

#include <omp.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "pga/backends/omp.hpp"

namespace pga {
namespace async {

// A first-in first-out queue of chunks. Threads touch it once per chunk, so the
// lock is rarely contended.
class Worklist {
 public:
  void push(std::vector<vertex_t>&& chunk) {
    const std::lock_guard<std::mutex> guard(mutex_);
    chunks_.push_back(std::move(chunk));
    size_.store(chunks_.size(), std::memory_order_relaxed);
  }
  bool pop(std::vector<vertex_t>& chunk) {
    if (size_.load(std::memory_order_relaxed) == 0) return false;
    const std::lock_guard<std::mutex> guard(mutex_);
    if (chunks_.empty()) return false;
    chunk = std::move(chunks_.front());
    chunks_.pop_front();
    size_.store(chunks_.size(), std::memory_order_relaxed);
    return true;
  }
  std::size_t size() const { return size_.load(std::memory_order_relaxed); }

 private:
  std::mutex mutex_;
  std::deque<std::vector<vertex_t>> chunks_;
  std::atomic<std::size_t> size_{0};
};

}  // namespace async

inline SparseFrontier make_frontier(const policy::OmpAsync&, const Graph&, vertex_t source) {
  return SparseFrontier({source});
}

inline SparseFrontier make_full_frontier(const policy::OmpAsync& p, const Graph& g) {
  return make_full_frontier(policy::OmpBsp{.threads = p.threads}, g);
}

// Runs until no vertex is queued or being processed. Returns 0: there are no
// supersteps.
//
// Correctness of the hand-off: a vertex is on the worklist at most once, tracked
// by a flag. A thread clears the flag (acquire/release exchange) before reading
// the vertex state. A thread that improves the state afterwards finds the flag
// clear and queues the vertex again; one that improved it before the exchange is
// ordered before it, so its write is seen. No update is lost.
template <VertexProgram P>
std::size_t enact(const policy::OmpAsync& p, const Graph& g, SparseFrontier frontier,
                  P& program) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  const int threads = omp::team_size(p.threads);
  const std::size_t chunk = std::max<std::size_t>(1, p.chunk);
  std::vector<std::uint8_t> queued(g.num_vertices(), 0);
  async::Worklist worklist;
  // Vertices queued or in progress. Zero means that no more work can appear.
  std::atomic<std::uint64_t> pending{frontier.size()};
  for (std::size_t begin = 0; begin < frontier.size(); begin += chunk) {
    const std::size_t end = std::min(frontier.size(), begin + chunk);
    std::vector<vertex_t> part(frontier.begin() + begin, frontier.begin() + end);
    for (vertex_t v : part) queued[v] = 1;
    worklist.push(std::move(part));
  }

  omp::Work work(threads);
  std::uint64_t activations = 0;
#pragma omp parallel num_threads(threads) reduction(+ : activations)
  {
    std::vector<vertex_t> input, output;
    std::uint64_t inspected = 0;
    std::size_t counted = 0;  // entries of output already added to pending
    const auto publish = [&] {
      pending.fetch_add(output.size() - counted, std::memory_order_relaxed);
      counted = 0;
      worklist.push(std::move(output));
      output = {};
    };
    while (true) {
      if (!worklist.pop(input)) {
        if (!output.empty()) {
          input.swap(output);  // keep going with our own discoveries
          counted = 0;
        } else if (pending.load(std::memory_order_acquire) == 0) {
          break;
        } else {
          std::this_thread::yield();
          continue;
        }
      }
      for (vertex_t src : input) {
        std::atomic_ref<std::uint8_t>(queued[src]).exchange(0, std::memory_order_acq_rel);
        for_each_push_direction<P>(g, [&](const Adjacency& edges) {
          for (edge_t e = edges.offsets[src]; e < edges.offsets[src + 1]; ++e) {
            const vertex_t dst = edges.targets[e];
            if (program.apply(dst, program.emit(src, edges.weights[e])) &&
                std::atomic_ref<std::uint8_t>(queued[dst])
                        .exchange(1, std::memory_order_acq_rel) == 0) {
              output.push_back(dst);
              ++activations;
              if (output.size() >= chunk) publish();
            }
          }
          inspected += edges.degree(src);
        });
      }
      // Count new work before retiring the old, so pending never drops to zero early.
      pending.fetch_add(output.size() - counted, std::memory_order_relaxed);
      counted = output.size();
      pending.fetch_sub(input.size(), std::memory_order_acq_rel);
      input.clear();
      // Share leftovers if other threads may be starving.
      if (!output.empty() && worklist.size() < static_cast<std::size_t>(threads)) publish();
    }
    work.add(inspected);
  }
  work.record(p.stats, threads > 1);
  if (p.stats) p.stats->activations += activations;
  return 0;
}

// Dense, synchronous work (PageRank) has nothing to gain here and reuses OpenMP.
template <class Fn>
void compute(const policy::OmpAsync& p, const Graph& g, Fn&& fn) {
  compute(policy::OmpBsp{.threads = p.threads}, g, fn);
}
template <class Fn>
double reduce_sum(const policy::OmpAsync& p, const Graph& g, Fn&& fn) {
  return reduce_sum(policy::OmpBsp{.threads = p.threads}, g, fn);
}
inline void neighbor_sum(const policy::OmpAsync& p, const Graph& g,
                         const std::vector<double>& value, std::vector<double>& sum) {
  neighbor_sum(policy::OmpBsp{.threads = p.threads, .stats = p.stats}, g, value, sum);
}
template <class T>
void sync_values(const policy::OmpAsync&, const Graph&, std::vector<T>&) {}
template <class T>
void collect(const policy::OmpAsync&, const Graph&, std::vector<T>&) {}

}  // namespace pga
