// Distributed runner and benchmark. Run under mpirun. Rank 0 computes the serial
// reference from the full graph, frees it, and every rank then works on its part.
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>

#include "common.hpp"
#include "pga/algorithms/bfs.hpp"
#include "pga/algorithms/cc.hpp"
#include "pga/algorithms/pagerank.hpp"
#include "pga/algorithms/sssp.hpp"
#include "pga/backends/mpi.hpp"

namespace {

constexpr const char* usage =
    "usage: mpirun -n R pga_mpi <graph> <algorithm> [options]\n"
    "  --partition block|hash|degree|metis  (default block)\n";

// METIS is slow on big graphs and gives the same answer every time, so the owner
// array is kept next to the graph file (<graph>.metis<parts>) and reused while the
// file is newer than the graph and has the right size.
pga::Partition cached_metis(const std::string& graph_path, int parts, const pga::Graph& full) {
  namespace fs = std::filesystem;
  const bool cacheable = graph_path.ends_with(".bin");
  const std::string path = graph_path + ".metis" + std::to_string(parts);
  const std::size_t bytes = static_cast<std::size_t>(full.num_vertices()) * 2;
  std::error_code ec;
  if (cacheable && fs::exists(path, ec) && fs::file_size(path, ec) == bytes &&
      fs::last_write_time(path, ec) >= fs::last_write_time(graph_path, ec)) {
    pga::Partition p;
    p.kind = pga::PartitionKind::Metis;
    p.parts = parts;
    p.owner.resize(full.num_vertices());
    std::ifstream in(path, std::ios::binary);
    in.read(reinterpret_cast<char*>(p.owner.data()), static_cast<std::streamsize>(bytes));
    if (in) return p;
  }
  pga::Partition p = pga::make_partition(pga::PartitionKind::Metis, parts, full);
  if (cacheable) {
    const std::string tmp = path + ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out.write(reinterpret_cast<const char*>(p.owner.data()), static_cast<std::streamsize>(bytes));
    out.close();
    if (out) fs::rename(tmp, path, ec);
  }
  return p;
}

int run(int argc, char** argv, int rank, int ranks) {
  app::Options o = app::parse(argc, argv);
  o.backend = "mpi";
  if (o.threads == 0) o.threads = 1;
  const pga::PartitionKind kind = pga::parse_partition(o.partition);

  app::Report result;
  result.ranks = ranks;
  app::Reference reference;
  unsigned source = 0;
  pga::Partition metis;  // computed once on rank 0 and sent to the others
  if (rank == 0) {
    const pga::Graph full = app::load(o);
    source = app::pick_source(o, full);
    pga::Partition chosen = kind == pga::PartitionKind::Metis
                                ? cached_metis(o.graph, ranks, full)
                                : pga::make_partition(kind, ranks, full);
    const auto quality = pga::measure_partition(full, chosen);
    if (kind == pga::PartitionKind::Metis) metis = std::move(chosen);
    result.edge_cut = quality.cut_fraction;
    result.partition_imbalance = quality.edge_imbalance;
    std::printf("vertices %u\nedges %llu\ndirected %s\nsource %u\nranks %d\n",
                full.num_vertices(), static_cast<unsigned long long>(full.num_edges()),
                full.directed() ? "yes" : "no", source, ranks);
    reference = app::make_reference(o, full, source);
  }
  MPI_Bcast(&source, 1, MPI_UNSIGNED, 0, MPI_COMM_WORLD);
  if (kind == pga::PartitionKind::Metis) {
    unsigned long long n = metis.owner.size();
    MPI_Bcast(&n, 1, MPI_UNSIGNED_LONG_LONG, 0, MPI_COMM_WORLD);
    metis.kind = kind;
    metis.parts = ranks;
    metis.owner.resize(n);
    MPI_Bcast(metis.owner.data(), static_cast<int>(n), MPI_UINT16_T, 0, MPI_COMM_WORLD);
  }

  // A binary cache is read in parts; text files are read whole and then cut down.
  pga::PartitionedGraph part;
  if (o.graph.ends_with(".bin")) {
    if (o.random_weights) {
      throw std::invalid_argument("add --random-weights when writing the cache, not here");
    }
    part = kind == pga::PartitionKind::Metis
               ? pga::load_binary_partition(o.graph, std::move(metis), rank)
               : pga::load_binary_partition(o.graph, kind, ranks, rank);
  } else {
    const pga::Graph full = app::load(o);
    part.partition = kind == pga::PartitionKind::Metis ? std::move(metis)
                                                       : pga::make_partition(kind, ranks, full);
    part.graph = pga::extract_partition(full, part.partition, rank);
  }
  const pga::Graph& g = part.graph;

  pga::Stats stats;
  const auto policy =
      pga::mpi::make_policy(g, part.partition, MPI_COMM_WORLD, o.threads, &stats);
  for (int i = -o.warmup; i < o.repeat; ++i) {
    stats = {};
    app::Answer answer;
    MPI_Barrier(MPI_COMM_WORLD);
    const double start = pga::wall_seconds();
    if (o.algorithm == "bfs") answer = pga::bfs(policy, g, source);
    else if (o.algorithm == "sssp") answer = pga::sssp(policy, g, source);
    else if (o.algorithm == "cc") answer = pga::connected_components(policy, g);
    else answer = pga::pagerank(policy, g, app::pagerank_options(o));
    const double seconds = pga::wall_seconds() - start;

    // Time and communication time of the slowest rank; work summed over ranks.
    double times[3] = {seconds, stats.comm_seconds, stats.advance_seconds}, slowest[3] = {};
    unsigned long long counts[3] = {stats.edges_inspected, stats.bytes_sent, stats.activations},
                       totals[3] = {};
    double work = static_cast<double>(stats.edges_inspected), busiest = 0;
    MPI_Reduce(times, slowest, 3, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(counts, totals, 3, MPI_UNSIGNED_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&work, &busiest, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    // collect() gives every rank the full answer; all of them must be right.
    int good = 1;
    if (rank == 0) good = app::matches(answer, reference.answer);
    const unsigned long long mine = std::visit(
        [](const auto& values) {
          unsigned long long hash = 14695981039346656037ULL;
          for (const auto& value : values) {
            const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
            for (std::size_t b = 0; b < sizeof value; ++b) {
              hash = (hash ^ bytes[b]) * 1099511628211ULL;
            }
          }
          return hash;
        },
        answer);
    unsigned long long lowest = 0, highest = 0;
    MPI_Allreduce(&mine, &lowest, 1, MPI_UNSIGNED_LONG_LONG, MPI_MIN, MPI_COMM_WORLD);
    MPI_Allreduce(&mine, &highest, 1, MPI_UNSIGNED_LONG_LONG, MPI_MAX, MPI_COMM_WORLD);
    MPI_Bcast(&good, 1, MPI_INT, 0, MPI_COMM_WORLD);
    result.valid = result.valid && good && lowest == highest;

    if (rank == 0 && i >= 0) {
      app::Run measured;
      measured.ms = slowest[0] * 1000.0;
      measured.stats = stats;
      measured.stats.comm_seconds = slowest[1];
      measured.stats.advance_seconds = slowest[2];
      measured.stats.edges_inspected = totals[0];
      measured.stats.bytes_sent = totals[1];
      measured.stats.activations = totals[2];
      // Imbalance across ranks: busiest rank's edges over the average.
      measured.stats.max_thread_edges = busiest;
      measured.stats.mean_thread_edges = static_cast<double>(totals[0]) / ranks;
      result.runs.push_back(measured);
    }
  }
  int status = rank == 0 ? app::report(o, std::move(result), reference.traversed) : 0;
  MPI_Bcast(&status, 1, MPI_INT, 0, MPI_COMM_WORLD);
  return status;
}

}  // namespace

int main(int argc, char** argv) {
  int provided = 0;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
  int rank = 0, ranks = 1;
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  MPI_Comm_size(MPI_COMM_WORLD, &ranks);
  int status = 0;
  try {
    if (provided < MPI_THREAD_FUNNELED) {
      throw std::runtime_error("this MPI library does not support threads");
    }
    status = run(argc, argv, rank, ranks);
  } catch (const std::exception& e) {
    // A failure may leave other ranks waiting in a collective call: stop them all.
    std::fprintf(stderr, "rank %d error: %s\n%s%s", rank, e.what(), usage, app::common_usage);
    MPI_Abort(MPI_COMM_WORLD, 2);
  }
  MPI_Finalize();
  return status;
}
