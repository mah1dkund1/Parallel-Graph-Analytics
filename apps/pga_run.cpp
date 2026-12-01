// Shared-memory runner and benchmark: loads a graph, runs one algorithm on one
// backend several times, checks every answer against the serial reference.
#include <omp.h>

#include <chrono>
#include <exception>

#include "common.hpp"
#include "pga/algorithms/bfs.hpp"
#include "pga/algorithms/cc.hpp"
#include "pga/algorithms/pagerank.hpp"
#include "pga/algorithms/sssp.hpp"

namespace {

constexpr const char* usage =
    "usage: pga_run <graph> <algorithm> [options]\n"
    "  --backend baseline|seq|mutex|omp|simd|async   (default omp)\n"
    "  --balance vertex|edge          omp, simd (default edge)\n"
    "  --direction push|pull|auto     omp, simd (default push)\n"
    "  --save-cache FILE.bin          write the binary cache; algorithm may be 'cc'\n";

template <class Policy>
app::Answer solve(const app::Options& o, const Policy& policy, const pga::Graph& g,
                  pga::vertex_t source) {
  if (o.algorithm == "bfs") return pga::bfs(policy, g, source);
  if (o.algorithm == "sssp") return pga::sssp(policy, g, source);
  if (o.algorithm == "cc") return pga::connected_components(policy, g);
  return pga::pagerank(policy, g, app::pagerank_options(o));
}

app::Answer run_once(const app::Options& o, const pga::Graph& g, pga::vertex_t source,
                     pga::Stats& stats) {
  namespace policy = pga::policy;
  if (o.backend == "baseline") {
    if (o.algorithm == "bfs") return pga::baseline::bfs(g, source);
    if (o.algorithm == "sssp") return pga::baseline::sssp(g, source);
    if (o.algorithm == "cc") return pga::baseline::connected_components(g);
    return pga::baseline::pagerank(g, app::pagerank_options(o));
  }
  if (o.backend == "seq") return solve(o, policy::Seq{&stats}, g, source);
  if (o.backend == "mutex") return solve(o, policy::PaperMutex{o.threads, &stats}, g, source);
  if (o.backend == "async") {
    policy::OmpAsync p;
    p.threads = o.threads;
    p.stats = &stats;
    return solve(o, p, g, source);
  }
  if (o.backend != "omp" && o.backend != "simd") {
    throw std::invalid_argument("unknown backend " + o.backend);
  }
  policy::OmpSimd p;
  p.threads = o.threads;
  p.stats = &stats;
  p.balance = o.balance == "edge" ? policy::Balance::Edge : policy::Balance::Vertex;
  p.direction = o.direction == "push"   ? policy::Direction::Push
                : o.direction == "pull" ? policy::Direction::Pull
                                        : policy::Direction::Auto;
  if (o.backend == "simd") return solve(o, p, g, source);
  return solve(o, static_cast<const policy::OmpBsp&>(p), g, source);
}

}  // namespace

int main(int argc, char** argv) {
  try {
    app::Options o = app::parse(argc, argv);
    if (o.backend == "baseline" || o.backend == "seq") o.threads = 1;
    else if (o.threads == 0) o.threads = omp_get_max_threads();

    pga::Graph g = app::load(o);
    if (!o.cache.empty()) pga::save_binary(g, o.cache);
    const pga::vertex_t source = app::pick_source(o, g);
    std::printf("vertices %u\nedges %llu\ndirected %s\nsource %u\n", g.num_vertices(),
                static_cast<unsigned long long>(g.num_edges()), g.directed() ? "yes" : "no",
                source);

    const app::Reference reference = app::make_reference(o, g, source);
    app::Report result;
    for (int i = -o.warmup; i < o.repeat; ++i) {
      app::Run run;
      const auto start = std::chrono::steady_clock::now();
      const app::Answer answer = run_once(o, g, source, run.stats);
      run.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                   .count();
      result.valid = result.valid && app::matches(answer, reference.answer);
      if (i >= 0) result.runs.push_back(run);
    }
    return app::report(o, std::move(result), reference.traversed);
  } catch (const std::invalid_argument& e) {
    std::fprintf(stderr, "error: %s\n%s%s", e.what(), usage, app::common_usage);
    return 2;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 2;
  }
}
