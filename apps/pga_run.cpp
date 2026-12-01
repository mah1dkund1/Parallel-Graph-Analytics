// Command-line runner: loads a graph, runs one algorithm, checks the answer.
#include <chrono>
#include <cstdio>
#include <exception>
#include <string>

#include "pga/algorithms/bfs.hpp"
#include "pga/algorithms/sssp.hpp"
#include "pga/baselines.hpp"
#include "pga/io.hpp"
#include "pga/validate.hpp"

namespace {

constexpr const char* usage =
    "usage: pga_run <graph> <algorithm> [options]\n"
    "  graph      .mtx, .bin, or a SNAP edge list\n"
    "  algorithm  bfs | sssp | cc | pagerank\n"
    "  --backend baseline|seq   (default baseline; seq: bfs and sssp only)\n"
    "  --source N               start vertex (default 0)\n"
    "  --undirected             add the reverse of every edge\n"
    "  --random-weights         seeded weights from 1 to 255\n"
    "  --save-cache FILE.bin    write the binary cache after loading\n";

template <class Run, class Check>
int measure(Run run, Check check) {
  const auto start = std::chrono::steady_clock::now();
  const auto result = run();
  const std::chrono::duration<double, std::milli> time = std::chrono::steady_clock::now() - start;
  const auto problem = check(result);
  std::printf("time_ms %.3f\nvalid %s\n", time.count(), problem ? problem->c_str() : "yes");
  return problem ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fputs(usage, stderr);
    return 2;
  }
  try {
    const std::string path = argv[1];
    const std::string algorithm = argv[2];
    std::string backend = "baseline", cache;
    pga::vertex_t source = 0;
    pga::BuildOptions options;
    bool random_weights = false;
    for (int i = 3; i < argc; ++i) {
      const std::string arg = argv[i];
      const bool has_value = i + 1 < argc;
      if (arg == "--backend" && has_value) {
        backend = argv[++i];
      } else if (arg == "--source" && has_value) {
        const unsigned long long value = std::stoull(argv[++i]);
        if (value >= std::numeric_limits<pga::vertex_t>::max()) {
          throw std::out_of_range("source does not fit in a vertex id");
        }
        source = static_cast<pga::vertex_t>(value);
      } else if (arg == "--save-cache" && has_value) {
        cache = argv[++i];
      } else if (arg == "--undirected") {
        options.symmetrize = true;
      } else if (arg == "--random-weights") {
        random_weights = true;
      } else {
        std::fputs(usage, stderr);
        return 2;
      }
    }
    const bool seq = backend == "seq";
    if (!seq && backend != "baseline") throw std::invalid_argument("unknown backend " + backend);

    pga::Graph g = pga::load_graph(path, options);
    if (random_weights) g = pga::with_random_weights(g);
    if (!cache.empty()) pga::save_binary(g, cache);
    std::printf("vertices %u\nedges %llu\ndirected %s\n", g.num_vertices(),
                static_cast<unsigned long long>(g.num_edges()), g.directed() ? "yes" : "no");

    if (algorithm == "bfs") {
      return measure(
          [&] {
            return seq ? pga::bfs(pga::policy::seq, g, source) : pga::baseline::bfs(g, source);
          },
          [&](const auto& r) { return pga::validate::bfs(g, source, r); });
    }
    if (algorithm == "sssp") {
      return measure(
          [&] {
            return seq ? pga::sssp(pga::policy::seq, g, source) : pga::baseline::sssp(g, source);
          },
          [&](const auto& r) { return pga::validate::sssp(g, source, r); });
    }
    if (seq) throw std::invalid_argument(algorithm + " has no seq version yet");
    if (algorithm == "cc") {
      return measure([&] { return pga::baseline::connected_components(g); },
                     [&](const auto& r) { return pga::validate::connected_components(g, r); });
    }
    if (algorithm == "pagerank") {
      return measure([&] { return pga::baseline::pagerank(g); },
                     [&](const auto& r) { return pga::validate::pagerank(g, r); });
    }
    throw std::invalid_argument("unknown algorithm " + algorithm);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 2;
  }
}
