#include <gtest/gtest.h>

#include <cstdio>
#include <string>

#include "pga/generators.hpp"
#include "pga/io.hpp"
#include "pga/partition.hpp"
#include "samples.hpp"

namespace {

using pga::Graph;
using pga::PartitionKind;
using pga::vertex_t;

constexpr PartitionKind kinds[] = {PartitionKind::Block, PartitionKind::Hash,
                                   PartitionKind::DegreeBalanced
#ifdef PGA_HAVE_METIS
                                   ,
                                   PartitionKind::Metis
#endif
};

TEST(Partition, EveryEdgeBelongsToExactlyOnePart) {
  for (const Graph& g : test::sample_graphs()) {
    for (PartitionKind kind : kinds) {
      for (int parts : {1, 3, 8}) {
        const pga::Partition p = pga::make_partition(kind, parts, g);
        std::size_t vertices = 0;
        pga::edge_t out = 0, in = 0;
        for (int r = 0; r < parts; ++r) {
          const Graph local = pga::extract_partition(g, p, r);
          ASSERT_EQ(local.num_vertices(), g.num_vertices());
          vertices += p.owned(r).size();
          out += local.num_edges();
          in += local.in().num_edges();
          for (vertex_t v : p.owned(r)) {
            ASSERT_EQ(local.out().degree(v), g.out().degree(v));
            ASSERT_EQ(local.in().degree(v), g.in().degree(v));
          }
        }
        EXPECT_EQ(vertices, g.num_vertices());
        EXPECT_EQ(out, g.num_edges());
        EXPECT_EQ(in, g.num_edges());
      }
    }
  }
}

TEST(Partition, CachedPartsMatchExtractedParts) {
  const std::string path = testing::TempDir() + "pga_partition_test.bin";
  for (bool directed : {true, false}) {
    const Graph g = pga::gen::random(500, 3000, 9, directed);
    pga::save_binary(g, path);
    for (PartitionKind kind : kinds) {
      for (int r = 0; r < 3; ++r) {
        const auto p = pga::make_partition(kind, 3, g);
        // The metis scheme needs the edges, so its partition is computed from the graph.
        const auto loaded = kind == PartitionKind::Metis
                                ? pga::load_binary_partition(path, p, r)
                                : pga::load_binary_partition(path, kind, 3, r);
        const Graph expected = pga::extract_partition(g, p, r);
        EXPECT_EQ(loaded.partition.owner, p.owner);
        EXPECT_EQ(loaded.graph.out(), expected.out());
        EXPECT_EQ(loaded.graph.in(), expected.in());
      }
    }
  }
  std::remove(path.c_str());
}

TEST(Partition, DegreeBalancingBeatsBlocksOnASkewedGraph) {
  // All edges sit on the first tenth of the vertices.
  std::vector<pga::Edge> edges;
  for (vertex_t u = 0; u < 100; ++u) {
    for (vertex_t v = 0; v < u; ++v) edges.push_back({u, v});
  }
  const Graph g = Graph::from_edges(1000, std::move(edges));
  const auto block = pga::measure_partition(g, pga::make_partition(PartitionKind::Block, 4, g));
  const auto degree =
      pga::measure_partition(g, pga::make_partition(PartitionKind::DegreeBalanced, 4, g));
  EXPECT_LT(degree.edge_imbalance, block.edge_imbalance);
  EXPECT_LT(degree.edge_imbalance, 1.2);
}

TEST(Partition, RejectsBadArguments) {
  const Graph g = pga::gen::path(4);
  EXPECT_THROW(pga::make_partition(PartitionKind::Block, 0, g), std::invalid_argument);
  EXPECT_THROW(pga::parse_partition("metiss"), std::invalid_argument);
  EXPECT_THROW(pga::make_partition(PartitionKind::Metis, 2, g.out().offsets),
               std::invalid_argument);
}

TEST(Generators, KroneckerIsDeterministicAndSkewed) {
  const Graph a = pga::gen::kronecker(10);
  EXPECT_EQ(a.out(), pga::gen::kronecker(10).out());
  EXPECT_FALSE(a.directed());
  EXPECT_EQ(a.num_vertices(), 1024u);
  pga::edge_t largest = 0;
  for (vertex_t v = 0; v < a.num_vertices(); ++v) {
    largest = std::max(largest, a.out().degree(v));
  }
  EXPECT_GT(largest, 5 * a.num_edges() / a.num_vertices());
}

#ifdef PGA_HAVE_METIS
TEST(Metis, CutsFarFewerEdgesThanHashAndKeepsTheLoadBalanced) {
  // A 40 x 40 grid: a good partition cuts a few lines, a random one cuts most edges.
  std::vector<pga::Edge> edges;
  for (vertex_t y = 0; y < 40; ++y) {
    for (vertex_t x = 0; x < 40; ++x) {
      if (x + 1 < 40) edges.push_back({y * 40 + x, y * 40 + x + 1});
      if (y + 1 < 40) edges.push_back({y * 40 + x, (y + 1) * 40 + x});
    }
  }
  const Graph g = Graph::from_edges(1600, std::move(edges));
  const auto metis = pga::measure_partition(g, pga::make_partition(PartitionKind::Metis, 4, g));
  const auto hash = pga::measure_partition(g, pga::make_partition(PartitionKind::Hash, 4, g));
  EXPECT_LT(metis.cut_fraction, 0.2 * hash.cut_fraction);
  EXPECT_LT(metis.edge_imbalance, 1.1);
}

TEST(Metis, IsDeterministicAndUsesOnlyValidParts) {
  const Graph g = pga::gen::random(2000, 12000, 5, true);
  const auto a = pga::make_partition(PartitionKind::Metis, 5, g);
  const auto b = pga::make_partition(PartitionKind::Metis, 5, g);
  EXPECT_EQ(a.owner, b.owner);
  for (auto owner : a.owner) EXPECT_LT(owner, 5);
}

TEST(Metis, SinglePartOwnsEverything) {
  const Graph g = pga::gen::cycle(10);
  const auto p = pga::make_partition(PartitionKind::Metis, 1, g);
  for (auto owner : p.owner) EXPECT_EQ(owner, 0);
}
#endif

}  // namespace
