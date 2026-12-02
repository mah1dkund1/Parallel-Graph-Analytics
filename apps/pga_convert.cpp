// Converts a text graph (SNAP edge list or Matrix Market) to the binary cache.
#include <algorithm>
#include <cstdio>
#include <exception>
#include <string>

#include "pga/io.hpp"

namespace {

constexpr const char* usage =
    "usage: pga_convert <input> <output.bin> [options]\n"
    "  --undirected       store every edge in both directions\n"
    "  --compact          renumber vertices 0..n-1, dropping vertices without edges\n"
    "  --random-weights   seeded weights from 1 to 255 (default: the file's weights or 1)\n";

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fputs(usage, stderr);
    return 2;
  }
  try {
    pga::BuildOptions options;
    bool random_weights = false;
    for (int i = 3; i < argc; ++i) {
      const std::string arg = argv[i];
      if (arg == "--undirected") options.symmetrize = true;
      else if (arg == "--compact") options.compact_ids = true;
      else if (arg == "--random-weights") random_weights = true;
      else {
        std::fputs(usage, stderr);
        return 2;
      }
    }
    pga::Graph g = pga::load_graph(argv[1], options);
    if (random_weights) g = pga::with_random_weights(std::move(g));
    pga::save_binary(g, argv[2]);

    pga::edge_t most = 0;
    for (pga::vertex_t v = 0; v < g.num_vertices(); ++v) most = std::max(most, g.out().degree(v));
    std::printf("vertices %u\nedges %llu\ndirected %s\nmax_out_degree %llu\n", g.num_vertices(),
                static_cast<unsigned long long>(g.num_edges()), g.directed() ? "yes" : "no",
                static_cast<unsigned long long>(most));
    return 0;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 2;
  }
}
