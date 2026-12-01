// Writes a synthetic Graph500 Kronecker graph to a binary cache.
#include <cstdio>
#include <exception>
#include <string>

#include "common.hpp"
#include "pga/generators.hpp"

int main(int argc, char** argv) {
  try {
    if (argc != 3) {
      std::fputs("usage: pga_gen <scale> <output.bin>\n", stderr);
      return 2;
    }
    const auto scale = static_cast<unsigned>(app::to_int(argv[1], 1));
    const pga::Graph g = pga::with_random_weights(pga::gen::kronecker(scale));
    pga::save_binary(g, argv[2]);
    std::printf("vertices %u\nedges %llu\n", g.num_vertices(),
                static_cast<unsigned long long>(g.num_edges()));
    return 0;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 2;
  }
}
