// Every algorithm on every shared memory backend, thread count and option must
// give the serial answer.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

#include "pga/algorithms/bfs.hpp"
#include "pga/algorithms/cc.hpp"
#include "pga/algorithms/pagerank.hpp"
#include "pga/algorithms/sssp.hpp"
#include "pga/validate.hpp"
#include "samples.hpp"

namespace {

using pga::Graph;
using pga::vertex_t;
namespace policy = pga::policy;

const std::vector<Graph>& graphs() {
  static const std::vector<Graph> all = test::sample_graphs();
  return all;
}

template <class Policy>
void expect_serial_answers(const Policy& p, int repeats = 1) {
  for (std::size_t i = 0; i < graphs().size(); ++i) {
    const Graph& g = graphs()[i];
    SCOPED_TRACE("graph " + std::to_string(i));
    const auto components = pga::baseline::connected_components(g);
    pga::baseline::PageRankOptions options;
    options.tolerance = 0;
    options.max_iterations = 15;
    const auto rank = pga::baseline::pagerank(g, options);
    for (int r = 0; r < repeats; ++r) {
      for (vertex_t source : {vertex_t{0}, g.num_vertices() - 1}) {
        ASSERT_EQ(pga::bfs(p, g, source), pga::baseline::bfs(g, source));
        ASSERT_EQ(pga::sssp(p, g, source), pga::baseline::sssp(g, source));
      }
      ASSERT_EQ(pga::connected_components(p, g), components);
      const auto found = pga::pagerank(p, g, options);
      double l1 = 0;
      for (std::size_t v = 0; v < rank.size(); ++v) l1 += std::abs(found[v] - rank[v]);
      ASSERT_LT(l1, 1e-6);
    }
  }
}

TEST(Backend, Seq) { expect_serial_answers(policy::Seq{}); }

TEST(Backend, PaperMutex) {
  for (int threads : {1, 4}) expect_serial_answers(policy::PaperMutex{threads, nullptr});
}

class Bsp : public testing::TestWithParam<std::tuple<int, policy::Balance, policy::Direction>> {};

TEST_P(Bsp, MatchesSerial) {
  const auto [threads, balance, direction] = GetParam();
  policy::OmpBsp p;
  p.threads = threads;
  p.balance = balance;
  p.direction = direction;
  expect_serial_answers(p);
}

TEST_P(Bsp, SimdMatchesSerial) {
  const auto [threads, balance, direction] = GetParam();
  policy::OmpSimd p;
  p.threads = threads;
  p.balance = balance;
  p.direction = direction;
  expect_serial_answers(p);
}

INSTANTIATE_TEST_SUITE_P(
    Options, Bsp,
    testing::Combine(testing::Values(1, 2, 8),
                     testing::Values(policy::Balance::Vertex, policy::Balance::Edge),
                     testing::Values(policy::Direction::Push, policy::Direction::Pull,
                                     policy::Direction::Auto)));

class Async : public testing::TestWithParam<std::tuple<int, std::size_t>> {};

// Repeated, because the order of asynchronous updates differs between runs.
TEST_P(Async, MatchesSerial) {
  policy::OmpAsync p;
  p.threads = std::get<0>(GetParam());
  p.chunk = std::get<1>(GetParam());
  expect_serial_answers(p, 5);
}

INSTANTIATE_TEST_SUITE_P(Options, Async,
                         testing::Combine(testing::Values(1, 3, 8),
                                          testing::Values(std::size_t{1}, std::size_t{128})));

TEST(Operators, PushHoldsEachActivatedVertexOnce) {
  const Graph g = pga::gen::random(3000, 60000, 5);
  for (auto balance : {policy::Balance::Vertex, policy::Balance::Edge}) {
    policy::OmpBsp p;
    p.threads = 8;
    p.balance = balance;
    std::vector<pga::dist_t> depth(g.num_vertices(), pga::unreached), expected = depth;
    pga::SparseFrontier all = pga::make_full_frontier(policy::Seq{}, g);
    pga::SparseFrontier half;
    for (vertex_t v = 0; v < g.num_vertices(); v += 2) half.add(v);
    for (vertex_t v : half) depth[v] = expected[v] = 0;
    pga::BfsProgram parallel{depth.data()}, serial{expected.data()};
    auto out = pga::advance_push(p, g, half, parallel);
    auto reference = pga::advance_push(policy::Seq{}, g, half, serial);
    std::sort(out.vertices().begin(), out.vertices().end());
    std::sort(reference.vertices().begin(), reference.vertices().end());
    EXPECT_EQ(out.vertices(), reference.vertices());
    EXPECT_EQ(depth, expected);
  }
}

TEST(Operators, EdgeBalancedSharesAHub) {
  const Graph g = pga::gen::star(100000);
  pga::Stats vertex_stats, edge_stats;
  for (auto* stats : {&vertex_stats, &edge_stats}) {
    policy::OmpBsp p;
    p.threads = 4;
    p.stats = stats;
    p.balance = stats == &edge_stats ? policy::Balance::Edge : policy::Balance::Vertex;
    pga::bfs(p, g, 0);
  }
  EXPECT_EQ(edge_stats.edges_inspected, vertex_stats.edges_inspected);
  // One vertex owns half of all edges, so a thread that takes it does all the
  // work of that superstep. Splitting by edges lets several threads share it.
  EXPECT_GT(vertex_stats.imbalance(), edge_stats.imbalance());
}

TEST(Operators, DirectionSwitchingSkipsEdges) {
  const Graph g = pga::gen::random(20000, 400000, 3, false);
  pga::Stats push, automatic;
  policy::OmpBsp p;
  p.threads = 4;
  p.stats = &push;
  pga::bfs(p, g, 0);
  p.stats = &automatic;
  p.direction = policy::Direction::Auto;
  pga::bfs(p, g, 0);
  EXPECT_GT(automatic.pull_supersteps, 0u);
  EXPECT_LT(automatic.edges_inspected, push.edges_inspected);
}

TEST(Operators, FilterKeepsOrder) {
  const Graph g = pga::gen::path(10000);
  const auto all = pga::make_full_frontier(policy::Seq{}, g);
  const auto even = [](vertex_t v) { return v % 2 == 0; };
  auto expected = pga::filter(policy::Seq{}, g, all, even);
  policy::OmpBsp bsp;
  bsp.threads = 4;
  policy::OmpSimd vectorised;
  vectorised.threads = 4;
  EXPECT_EQ(pga::filter(bsp, g, all, even).vertices(), expected.vertices());
  EXPECT_EQ(pga::filter(vectorised, g, all, even).vertices(), expected.vertices());
}

TEST(Simd, GatherSumMatchesScalar) {
  std::vector<double> values(1000);
  std::iota(values.begin(), values.end(), 0.5);
  std::vector<vertex_t> ids;
  for (std::size_t count = 0; count < 100; ++count) {
    const double expected = pga::omp::scalar_sum(values.data(), ids.data(), ids.size());
    if (pga::simd::has_avx2()) {
      EXPECT_DOUBLE_EQ(pga::simd::gather_sum_avx2(values.data(), ids.data(), ids.size()),
                       expected);
    }
    ids.push_back(static_cast<vertex_t>((count * 37) % values.size()));
  }
}

TEST(Simd, BitmapToListMatchesScalar) {
  for (vertex_t n : {1u, 64u, 255u, 1000u, 100000u}) {
    pga::DenseFrontier dense(n);
    for (vertex_t v = 0; v < n; v += 1 + v / 7) dense.add(v);
    EXPECT_EQ(pga::simd::sparse_from(dense, 4).vertices(), pga::to_sparse(dense).vertices());
  }
}

}  // namespace
