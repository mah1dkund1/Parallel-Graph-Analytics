// Distributed backend: MPI between ranks, OpenMP threads inside each rank.
//
// Every rank holds a partition: all vertex ids, but only the edges of the
// vertices it owns. Vertex arrays are full length and indexed by global id, so
// algorithm code needs no index translation; only the owned entries are valid
// until collect() gathers the answer.
//
// All functions that take an MpiBsp are collective: every rank must call them.
#pragma once

#include <mpi.h>
#include <omp.h>

#include <algorithm>
#include <atomic>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "pga/backends/omp.hpp"
#include "pga/partition.hpp"

namespace pga {
namespace mpi {

template <class T>
MPI_Datatype byte_type() {
  static_assert(std::is_trivially_copyable_v<T>);
  // One committed type per element type, so counts are in elements, not bytes.
  static const MPI_Datatype type = [] {
    MPI_Datatype t;
    MPI_Type_contiguous(static_cast<int>(sizeof(T)), MPI_BYTE, &t);
    MPI_Type_commit(&t);
    return t;
  }();
  return type;
}

inline int to_count(std::size_t value) {
  if (value > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    throw std::length_error("message too large for one MPI call");
  }
  return static_cast<int>(value);
}

inline std::vector<int> displacements(const std::vector<int>& counts) {
  std::vector<int> result(counts.size(), 0);
  std::size_t total = 0;
  for (std::size_t r = 0; r < counts.size(); ++r) {
    result[r] = to_count(total);
    total += static_cast<std::size_t>(counts[r]);
  }
  to_count(total);
  return result;
}

// Sends outgoing[r] to rank r and returns everything received, ordered by rank.
template <class T>
std::vector<T> exchange(MPI_Comm comm, const std::vector<std::vector<T>>& outgoing,
                        Stats* stats, std::vector<int>* received_counts = nullptr) {
  ScopedTimer timer(stats ? &stats->comm_seconds : nullptr);
  int rank = 0;
  MPI_Comm_rank(comm, &rank);
  const std::size_t ranks = outgoing.size();
  std::vector<int> send_counts(ranks), receive_counts(ranks);
  for (std::size_t r = 0; r < ranks; ++r) send_counts[r] = to_count(outgoing[r].size());
  MPI_Alltoall(send_counts.data(), 1, MPI_INT, receive_counts.data(), 1, MPI_INT, comm);
  const std::vector<int> send_at = displacements(send_counts);
  const std::vector<int> receive_at = displacements(receive_counts);

  std::vector<T> send;
  send.reserve(static_cast<std::size_t>(send_at.back() + send_counts.back()));
  for (const auto& part : outgoing) send.insert(send.end(), part.begin(), part.end());
  std::vector<T> receive(static_cast<std::size_t>(receive_at.back() + receive_counts.back()));
  MPI_Alltoallv(send.data(), send_counts.data(), send_at.data(), byte_type<T>(), receive.data(),
                receive_counts.data(), receive_at.data(), byte_type<T>(), comm);
  if (stats) {
    stats->bytes_sent +=
        (send.size() - outgoing[static_cast<std::size_t>(rank)].size()) * sizeof(T);
  }
  if (received_counts) *received_counts = receive_counts;
  return receive;
}

// What a rank must send and receive so that it sees the values of the remote
// sources of its incoming edges (its ghost vertices).
struct GhostPlan {
  std::vector<std::vector<vertex_t>> send;     // my vertices that rank r reads
  std::vector<std::vector<vertex_t>> receive;  // rank r's vertices that I read
};

}  // namespace mpi

namespace policy {

struct MpiBsp {
  MPI_Comm comm = MPI_COMM_WORLD;
  const Partition* partition = nullptr;
  int rank = 0;
  int threads = 1;
  Stats* stats = nullptr;
  std::vector<vertex_t> owned;  // sorted
  mpi::GhostPlan ghosts;
};

}  // namespace policy

namespace mpi {

// Builds the policy for one rank. `local` is this rank's part of the graph.
inline policy::MpiBsp make_policy(const Graph& local, const Partition& partition, MPI_Comm comm,
                                  int threads = 1, Stats* stats = nullptr) {
  policy::MpiBsp p;
  p.comm = comm;
  p.partition = &partition;
  p.threads = threads;
  p.stats = stats;
  int ranks = 0;
  MPI_Comm_rank(comm, &p.rank);
  MPI_Comm_size(comm, &ranks);
  if (ranks != partition.parts) {
    throw std::invalid_argument("the partition was made for another number of ranks");
  }
  if (partition.num_vertices() != local.num_vertices()) {
    throw std::invalid_argument("partition does not match the graph");
  }
  p.owned = partition.owned(p.rank);

  p.ghosts.receive.resize(static_cast<std::size_t>(ranks));
  std::vector<std::uint8_t> seen(local.num_vertices(), 0);
  for (vertex_t v : p.owned) {
    for (vertex_t u : local.in().neighbors(v)) {
      const int owner = partition.owner[u];
      if (owner != p.rank && !seen[u]) {
        seen[u] = 1;
        p.ghosts.receive[static_cast<std::size_t>(owner)].push_back(u);
      }
    }
  }
  std::vector<int> counts;
  const std::vector<vertex_t> wanted = exchange(comm, p.ghosts.receive, nullptr, &counts);
  p.ghosts.send.resize(static_cast<std::size_t>(ranks));
  std::size_t at = 0;
  for (std::size_t r = 0; r < p.ghosts.send.size(); ++r) {
    p.ghosts.send[r].assign(wanted.begin() + at, wanted.begin() + at + counts[r]);
    at += static_cast<std::size_t>(counts[r]);
  }
  return p;
}

inline std::uint64_t global_sum(const policy::MpiBsp& p, std::uint64_t value) {
  ScopedTimer timer(p.stats ? &p.stats->comm_seconds : nullptr);
  std::uint64_t total = 0;
  MPI_Allreduce(&value, &total, 1, MPI_UINT64_T, MPI_SUM, p.comm);
  return total;
}

// Atomically replaces slot by combine(slot, message).
template <class P>
void atomic_combine(typename P::message_t& slot, typename P::message_t message) {
  std::atomic_ref<typename P::message_t> ref(slot);
  auto old = ref.load(std::memory_order_relaxed);
  while (true) {
    const auto merged = P::combine(old, message);
    if (merged == old || ref.compare_exchange_weak(old, merged, std::memory_order_relaxed)) return;
  }
}

template <class Message>
struct Update {
  vertex_t vertex;
  Message message;
};

// Buffers reused by every superstep.
template <class P>
struct Outbox {
  explicit Outbox(vertex_t n) : combined(n, P::identity()), touched(n), added(n) {}
  std::vector<typename P::message_t> combined;  // one pending message per remote vertex
  omp::AtomicBits touched;                      // remote vertices with a message
  omp::AtomicBits added;                        // local vertices already in the frontier
};

// One superstep. Local updates are applied at once. Updates for remote vertices
// are merged per destination with combine(), exchanged with MPI_Alltoallv and
// applied by their owner.
template <VertexProgram P>
SparseFrontier superstep(const policy::MpiBsp& p, const Graph& g, const SparseFrontier& in,
                         P& program, Outbox<P>& box) {
  using Message = typename P::message_t;
  const int threads = omp::team_size(p.threads);
  const auto ranks = static_cast<std::size_t>(p.partition->parts);
  const auto& owner = p.partition->owner;
  SparseFrontier out;
  std::vector<vertex_t> remote;
  std::uint64_t inspected = 0;
  {
    ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
    omp::Concatenator<vertex_t> join_local(threads), join_remote(threads);
    // As in the shared-memory backend, tiny supersteps stay on one thread.
    std::uint64_t pending = in.size();
    for (std::size_t i = 0; i < in.size() && pending <= omp::serial_work; ++i) {
      pending += push_degree<P>(g, in[i]);
    }
    const bool parallel = pending > omp::serial_work;
#pragma omp parallel num_threads(threads) reduction(+ : inspected) if (parallel)
    {
      std::vector<vertex_t> local, outgoing;
#pragma omp for schedule(dynamic, 64) nowait
      for (std::size_t i = 0; i < in.size(); ++i) {
        const vertex_t src = in[i];
        for_each_push_direction<P>(g, [&](const Adjacency& edges) {
          for (edge_t e = edges.offsets[src]; e < edges.offsets[src + 1]; ++e) {
            const vertex_t dst = edges.targets[e];
            const Message message = program.emit(src, edges.weights[e]);
            if (owner[dst] == p.rank) {
              if (program.apply(dst, message) && box.added.set(dst)) local.push_back(dst);
            } else {
              atomic_combine<P>(box.combined[dst], message);
              if (box.touched.set(dst)) outgoing.push_back(dst);
            }
          }
          inspected += edges.degree(src);
        });
      }
      join_local.merge(local, out.vertices());
      join_remote.merge(outgoing, remote);
    }
  }

  std::vector<std::vector<Update<Message>>> outgoing(ranks);
  for (vertex_t v : remote) {
    outgoing[owner[v]].push_back({v, box.combined[v]});
    box.combined[v] = P::identity();
    box.touched.clear_word(v);
  }
  const auto incoming = exchange(p.comm, outgoing, p.stats);

  {
    ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
    std::vector<vertex_t> received;
    omp::Concatenator<vertex_t> join(threads);
#pragma omp parallel num_threads(threads) if (incoming.size() > omp::serial_work)
    {
      std::vector<vertex_t> local;
#pragma omp for schedule(static) nowait
      for (std::size_t i = 0; i < incoming.size(); ++i) {
        const vertex_t v = incoming[i].vertex;
        if (program.apply(v, incoming[i].message) && box.added.set(v)) local.push_back(v);
      }
      join.merge(local, received);
    }
    out.vertices().insert(out.vertices().end(), received.begin(), received.end());
    for (vertex_t v : out) box.added.clear_word(v);
  }
  if (p.stats) {
    p.stats->edges_inspected += inspected;
    p.stats->activations += out.size();
  }
  return out;
}

}  // namespace mpi

// Only the owner starts with the source.
inline SparseFrontier make_frontier(const policy::MpiBsp& p, const Graph&, vertex_t source) {
  return p.partition->owner[source] == p.rank ? SparseFrontier({source}) : SparseFrontier();
}

inline SparseFrontier make_full_frontier(const policy::MpiBsp& p, const Graph&) {
  return SparseFrontier(p.owned);
}

template <class Fn>
void compute(const policy::MpiBsp& p, const Graph&, Fn&& fn) {
  const bool parallel = p.owned.size() > omp::serial_work;
#pragma omp parallel for num_threads(omp::team_size(p.threads)) schedule(static) if (parallel)
  for (std::size_t i = 0; i < p.owned.size(); ++i) fn(p.owned[i]);
}

// The sum over all ranks.
template <class Fn>
double reduce_sum(const policy::MpiBsp& p, const Graph&, Fn&& fn) {
  double local = 0;
  const bool parallel = p.owned.size() > omp::serial_work;
#pragma omp parallel for num_threads(omp::team_size(p.threads)) schedule(static) \
    reduction(+ : local) if (parallel)
  for (std::size_t i = 0; i < p.owned.size(); ++i) local += fn(p.owned[i]);
  ScopedTimer timer(p.stats ? &p.stats->comm_seconds : nullptr);
  double total = 0;
  MPI_Allreduce(&local, &total, 1, MPI_DOUBLE, MPI_SUM, p.comm);
  return total;
}

// Fills in the ghost entries of values.
template <class T>
void sync_values(const policy::MpiBsp& p, const Graph&, std::vector<T>& values) {
  std::vector<std::vector<T>> outgoing(p.ghosts.send.size());
  for (std::size_t r = 0; r < outgoing.size(); ++r) {
    outgoing[r].reserve(p.ghosts.send[r].size());
    for (vertex_t v : p.ghosts.send[r]) outgoing[r].push_back(values[v]);
  }
  const std::vector<T> incoming = mpi::exchange(p.comm, outgoing, p.stats);
  std::size_t at = 0;
  for (const auto& ids : p.ghosts.receive) {
    for (vertex_t v : ids) values[v] = incoming[at++];
  }
}

// Sums over the incoming edges of owned vertices. Call sync_values first.
inline void neighbor_sum(const policy::MpiBsp& p, const Graph& g, const std::vector<double>& value,
                         std::vector<double>& sum) {
  ScopedTimer timer(p.stats ? &p.stats->advance_seconds : nullptr);
  std::uint64_t inspected = 0;
  const bool parallel = p.owned.size() > omp::serial_work;
#pragma omp parallel for num_threads(omp::team_size(p.threads)) schedule(dynamic, 256) \
    reduction(+ : inspected) if (parallel)
  for (std::size_t i = 0; i < p.owned.size(); ++i) {
    const auto neighbors = g.in().neighbors(p.owned[i]);
    sum[p.owned[i]] = omp::scalar_sum(value.data(), neighbors.data(), neighbors.size());
    inspected += neighbors.size();
  }
  if (p.stats) p.stats->edges_inspected += inspected;
}

// Gives every rank the owned entries of all ranks.
template <class T>
void collect(const policy::MpiBsp& p, const Graph&, std::vector<T>& values) {
  ScopedTimer timer(p.stats ? &p.stats->comm_seconds : nullptr);
  const auto ranks = static_cast<std::size_t>(p.partition->parts);
  std::vector<T> mine;
  mine.reserve(p.owned.size());
  for (vertex_t v : p.owned) mine.push_back(values[v]);
  std::vector<int> counts(ranks, 0);
  for (std::uint16_t r : p.partition->owner) ++counts[r];
  const std::vector<int> at = mpi::displacements(counts);
  std::vector<T> all(values.size());
  MPI_Allgatherv(mine.data(), mpi::to_count(mine.size()), mpi::byte_type<T>(), all.data(),
                 counts.data(), at.data(), mpi::byte_type<T>(), p.comm);
  // Each rank's block lists its vertices in increasing id order.
  std::vector<int> next = at;
  for (std::size_t v = 0; v < values.size(); ++v) {
    values[v] = all[static_cast<std::size_t>(next[p.partition->owner[v]]++)];
  }
}

// Convergence test: stop when the frontiers of all ranks are empty.
template <VertexProgram P>
std::size_t enact(const policy::MpiBsp& p, const Graph& g, SparseFrontier frontier, P& program) {
  mpi::Outbox<P> box(g.num_vertices());
  std::size_t supersteps = 0;
  while (mpi::global_sum(p, frontier.size()) != 0) {
    frontier = mpi::superstep(p, g, frontier, program, box);
    ++supersteps;
  }
  if (p.stats) p.stats->supersteps += supersteps;
  return supersteps;
}

}  // namespace pga
