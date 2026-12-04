// Run under mpirun with several rank counts. Every algorithm, graph and
// partition must give the serial answer on every rank.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>

#include "pga/algorithms/bfs.hpp"
#include "pga/algorithms/cc.hpp"
#include "pga/algorithms/pagerank.hpp"
#include "pga/algorithms/sssp.hpp"
#include "pga/backends/mpi.hpp"
#include "samples.hpp"

namespace {

int failures = 0;

void check(bool ok, const std::string& what, int rank) {
  if (!ok) {
    ++failures;
    std::fprintf(stderr, "rank %d FAILED: %s\n", rank, what.c_str());
  }
}

void test_all(int rank, int ranks) {
  using pga::PartitionKind;
  const auto graphs = test::sample_graphs();
  for (std::size_t i = 0; i < graphs.size(); ++i) {
    const pga::Graph& g = graphs[i];
    pga::baseline::PageRankOptions options;
    options.tolerance = 0;
    options.max_iterations = 15;
    const auto components = pga::baseline::connected_components(g);
    const auto pagerank = pga::baseline::pagerank(g, options);
    std::vector<PartitionKind> kinds = {PartitionKind::Block, PartitionKind::Hash,
                                        PartitionKind::DegreeBalanced};
    if (pga::metis_available()) kinds.push_back(PartitionKind::Metis);
    for (PartitionKind kind : kinds) {
      const pga::Partition partition = pga::make_partition(kind, ranks, g);
      const pga::Graph local = pga::extract_partition(g, partition, rank);
      for (int threads : {1, 2}) {
        // PGA_TEST_VERBOSE=1 prints progress, to find a slow or stuck case.
        if (rank == 0 && std::getenv("PGA_TEST_VERBOSE")) {
          std::fprintf(stderr, "t=%.2f graph %zu %s threads %d%c", MPI_Wtime(), i,
                       pga::to_string(kind), threads, 10);
        }
        pga::Stats stats;
        const auto p =
            pga::mpi::make_policy(local, partition, MPI_COMM_WORLD, threads, &stats);
        const std::string where = "graph " + std::to_string(i) + ", " + pga::to_string(kind) +
                                  ", " + std::to_string(threads) + " threads: ";
        for (pga::vertex_t source : {pga::vertex_t{0}, g.num_vertices() - 1}) {
          check(pga::bfs(p, local, source) == pga::baseline::bfs(g, source), where + "bfs", rank);
          check(pga::sssp(p, local, source) == pga::baseline::sssp(g, source), where + "sssp",
                rank);
        }
        check(pga::connected_components(p, local) == components, where + "cc", rank);
        const auto found = pga::pagerank(p, local, options);
        double l1 = 0;
        for (std::size_t v = 0; v < found.size(); ++v) l1 += std::abs(found[v] - pagerank[v]);
        check(found.size() == pagerank.size() && l1 < 1e-6, where + "pagerank", rank);
        check(ranks > 1 || stats.bytes_sent == 0, where + "one rank sent data", rank);
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  int provided = 0;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
  int rank = 0, ranks = 1;
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  MPI_Comm_size(MPI_COMM_WORLD, &ranks);
  try {
    test_all(rank, ranks);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "rank %d error: %s\n", rank, e.what());
    MPI_Abort(MPI_COMM_WORLD, 2);
  }
  int total = 0;
  MPI_Allreduce(&failures, &total, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD);
  if (rank == 0) std::printf("%d ranks: %s\n", ranks, total == 0 ? "PASSED" : "FAILED");
  MPI_Finalize();
  return total == 0 ? 0 : 1;
}
