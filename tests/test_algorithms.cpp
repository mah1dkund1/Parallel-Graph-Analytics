#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <utility>
#include <vector>

#include "pga/algorithms/bfs.hpp"
#include "pga/algorithms/sssp.hpp"
#include "pga/baselines.hpp"
#include "pga/generators.hpp"
#include "pga/validate.hpp"

namespace {

using pga::dist_t;
using pga::Graph;
using pga::vertex_t;
using pga::policy::seq;

std::vector<Graph> sample_graphs() {
  std::vector<Graph> graphs{pga::gen::path(10),          pga::gen::path(10, true),
                            pga::gen::cycle(9, true),    pga::gen::star(20),
                            pga::gen::figure3(),         Graph::from_edges(1, {}),
                            Graph::from_edges(5, {{0, 1}})};
  for (std::uint64_t seed = 0; seed < 10; ++seed) {
    graphs.push_back(pga::gen::random(300, 900, seed, seed % 2 == 0));
  }
  return graphs;
}

TEST(Baselines, Figure3Distances) {
  const Graph g = pga::gen::figure3();
  EXPECT_EQ(pga::baseline::sssp(g, 0), (std::vector<dist_t>{0, 2, 3, 5, 6, 11, 8, 11}));
}

TEST(Baselines, ComponentsIgnoreDirection) {
  const Graph g = Graph::from_edges(5, {{1, 0}, {1, 2}, {4, 3}});
  EXPECT_EQ(pga::baseline::connected_components(g), (std::vector<vertex_t>{0, 0, 0, 3, 3}));
}

TEST(Baselines, PageRankWithDanglingVertex) {
  const Graph g = pga::gen::path(5, true);  // the last vertex has no outgoing edge
  const auto rank = pga::baseline::pagerank(g);
  EXPECT_EQ(pga::validate::pagerank(g, rank), std::nullopt);
  EXPECT_GT(rank[4], rank[0]);
}

TEST(Essentials, MatchesBaselinesFromSeveralSources) {
  for (const Graph& g : sample_graphs()) {
    for (vertex_t source : {vertex_t{0}, g.num_vertices() / 2, g.num_vertices() - 1}) {
      const auto depth = pga::bfs(seq, g, source);
      const auto dist = pga::sssp(seq, g, source);
      EXPECT_EQ(depth, pga::baseline::bfs(g, source));
      EXPECT_EQ(dist, pga::baseline::sssp(g, source));
      EXPECT_EQ(pga::validate::bfs(g, source, depth), std::nullopt);
      EXPECT_EQ(pga::validate::sssp(g, source, dist), std::nullopt);
    }
  }
}

TEST(Essentials, RejectsBadSource) {
  const Graph g = pga::gen::path(3);
  EXPECT_THROW(pga::bfs(seq, g, 3), std::out_of_range);
  EXPECT_THROW(pga::sssp(seq, g, 3), std::out_of_range);
}

TEST(Essentials, PullGivesSameDepthsAsPush) {
  for (const Graph& g : sample_graphs()) {
    std::vector<dist_t> depth(g.num_vertices(), pga::unreached);
    depth[0] = 0;
    pga::BfsProgram program{depth.data()};
    pga::DenseFrontier frontier = pga::to_dense(pga::SparseFrontier({0}), g.num_vertices());
    while (frontier.size() != 0) frontier = pga::advance_pull(seq, g, frontier, program);
    EXPECT_EQ(depth, pga::baseline::bfs(g, 0));
  }
}

// Imitates a backend without barriers or shared memory: messages are queued and
// delivered later in random order, some of them merged with combine. A program
// that passes this does not depend on delivery order.
template <pga::VertexProgram P>
void run_shuffled(const Graph& g, vertex_t source, P& program, std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  std::vector<std::pair<vertex_t, typename P::message_t>> mail;
  const auto send = [&](vertex_t src) {
    const auto targets = g.out().neighbors(src);
    const auto weights = g.out().edge_weights(src);
    for (std::size_t i = 0; i < targets.size(); ++i) {
      mail.emplace_back(targets[i], program.emit(src, weights[i]));
    }
  };
  send(source);
  while (!mail.empty()) {
    std::swap(mail[rng() % mail.size()], mail.back());
    auto [dst, message] = mail.back();
    mail.pop_back();
    for (std::size_t i = 0; i < mail.size(); ++i) {
      if (mail[i].first == dst && rng() % 2 == 0) {
        message = P::combine(message, mail[i].second);
        mail[i] = mail.back();
        mail.pop_back();
        break;
      }
    }
    if (program.apply(dst, message)) send(dst);
  }
}

TEST(Programs, ResultDoesNotDependOnMessageOrder) {
  for (std::uint64_t seed = 0; seed < 8; ++seed) {
    const Graph g = pga::gen::random(80, 240, seed, seed % 2 == 0);
    std::vector<dist_t> depth(g.num_vertices(), pga::unreached), dist = depth;
    depth[0] = dist[0] = 0;
    pga::BfsProgram bfs{depth.data()};
    pga::SsspProgram sssp{dist.data()};
    run_shuffled(g, 0, bfs, seed);
    run_shuffled(g, 0, sssp, seed);
    EXPECT_EQ(depth, pga::baseline::bfs(g, 0));
    EXPECT_EQ(dist, pga::baseline::sssp(g, 0));
  }
}

TEST(Validators, CatchWrongDistances) {
  const Graph g = pga::gen::figure3();
  auto dist = pga::baseline::sssp(g, 0);
  dist[7] += 1;  // too large: an edge can be relaxed
  EXPECT_TRUE(pga::validate::sssp(g, 0, dist).has_value());
  dist[7] -= 2;  // too small: no edge explains it
  EXPECT_TRUE(pga::validate::sssp(g, 0, dist).has_value());
  const std::vector<dist_t> zeros(g.num_vertices(), 0);
  EXPECT_TRUE(pga::validate::sssp(g, 0, zeros).has_value());
  EXPECT_TRUE(pga::validate::bfs(g, 0, zeros).has_value());
}

TEST(Validators, BfsAllowsBackEdgesInDirectedGraphs) {
  // The edge 3 -> 0 joins depths 3 and 0, which is legal when directed.
  const Graph g = pga::gen::cycle(4, true);
  EXPECT_EQ(pga::validate::bfs(g, 0, {0, 1, 2, 3}), std::nullopt);
}

TEST(Validators, Components) {
  const Graph g = Graph::from_edges(4, {{0, 1}, {2, 3}});
  EXPECT_EQ(pga::validate::connected_components(g, {7, 7, 5, 5}), std::nullopt);
  EXPECT_TRUE(pga::validate::connected_components(g, {0, 0, 0, 0}).has_value());
  EXPECT_TRUE(pga::validate::connected_components(g, {0, 1, 2, 2}).has_value());
}

TEST(Validators, PageRank) {
  const Graph g = pga::gen::star(5);
  const std::vector<double> uniform(5, 0.2);
  EXPECT_TRUE(pga::validate::pagerank(g, uniform).has_value());
}

}  // namespace
