// Shared by pga_run and pga_mpi: options, reference answers, checking, reporting.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "pga/baselines.hpp"
#include "pga/io.hpp"
#include "pga/policy.hpp"
#include "pga/validate.hpp"

namespace app {

constexpr const char* common_usage =
    "  graph       .bin cache, .mtx, or a SNAP edge list\n"
    "  algorithm   bfs | sssp | cc | pagerank\n"
    "  --threads N          OpenMP threads (0: OpenMP default)\n"
    "  --source N|max       start vertex; max = largest out-degree (default max)\n"
    "  --iterations N       PageRank: run exactly N iterations (default: until converged)\n"
    "  --repeat N           measured runs; the median is reported (default 1)\n"
    "  --warmup N           unmeasured runs first (default 0)\n"
    "  --undirected         add the reverse of every edge (text inputs)\n"
    "  --random-weights     seeded weights from 1 to 255\n"
    "  --dataset NAME       name written to the CSV (default: file name)\n"
    "  --csv FILE           append one result row to FILE\n";

struct Options {
  std::string graph, algorithm, dataset, csv, cache;
  std::string backend = "omp", balance = "edge", direction = "push", partition = "block";
  std::string source = "max";
  int threads = 0, iterations = 0, repeat = 1, warmup = 0;
  bool undirected = false, random_weights = false;
};

inline int to_int(const std::string& text, int minimum) {
  std::size_t used = 0;
  int value = 0;
  try {
    value = std::stoi(text, &used);
  } catch (const std::exception&) {
    used = 0;
  }
  if (used != text.size() || text.empty() || value < minimum) {
    throw std::invalid_argument("expected a number of at least " + std::to_string(minimum) +
                                ", got '" + text + "'");
  }
  return value;
}

inline Options parse(int argc, char** argv) {
  if (argc < 3) throw std::invalid_argument("need a graph and an algorithm");
  Options o;
  o.graph = argv[1];
  o.algorithm = argv[2];
  for (int i = 3; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--undirected") {
      o.undirected = true;
      continue;
    }
    if (arg == "--random-weights") {
      o.random_weights = true;
      continue;
    }
    if (i + 1 >= argc) throw std::invalid_argument("unknown option or missing value: " + arg);
    const std::string value = argv[++i];
    if (arg == "--backend") o.backend = value;
    else if (arg == "--balance") o.balance = value;
    else if (arg == "--direction") o.direction = value;
    else if (arg == "--partition") o.partition = value;
    else if (arg == "--source") o.source = value;
    else if (arg == "--threads") o.threads = to_int(value, 0);
    else if (arg == "--iterations") o.iterations = to_int(value, 1);
    else if (arg == "--repeat") o.repeat = to_int(value, 1);
    else if (arg == "--warmup") o.warmup = to_int(value, 0);
    else if (arg == "--dataset") o.dataset = value;
    else if (arg == "--csv") o.csv = value;
    else if (arg == "--save-cache") o.cache = value;
    else throw std::invalid_argument("unknown option " + arg);
  }
  if (o.algorithm != "bfs" && o.algorithm != "sssp" && o.algorithm != "cc" &&
      o.algorithm != "pagerank") {
    throw std::invalid_argument("unknown algorithm " + o.algorithm);
  }
  if (o.balance != "edge" && o.balance != "vertex") {
    throw std::invalid_argument("--balance must be vertex or edge");
  }
  if (o.direction != "push" && o.direction != "pull" && o.direction != "auto") {
    throw std::invalid_argument("--direction must be push, pull or auto");
  }
  if (o.dataset.empty()) {
    const auto slash = o.graph.find_last_of('/');
    o.dataset = o.graph.substr(slash == std::string::npos ? 0 : slash + 1);
  }
  return o;
}

inline pga::Graph load(const Options& o) {
  pga::BuildOptions build;
  build.symmetrize = o.undirected;
  pga::Graph g = pga::load_graph(o.graph, build);
  if (o.random_weights) g = pga::with_random_weights(std::move(g));
  return g;
}

inline pga::baseline::PageRankOptions pagerank_options(const Options& o) {
  pga::baseline::PageRankOptions result;
  if (o.iterations > 0) {
    result.max_iterations = o.iterations;
    result.tolerance = 0;
  }
  return result;
}

inline pga::vertex_t pick_source(const Options& o, const pga::Graph& g) {
  if (g.num_vertices() == 0) throw std::invalid_argument("the graph has no vertices");
  if (o.source != "max") {
    const int value = to_int(o.source, 0);
    if (static_cast<pga::vertex_t>(value) >= g.num_vertices()) {
      throw std::out_of_range("source is not a vertex");
    }
    return static_cast<pga::vertex_t>(value);
  }
  pga::vertex_t best = 0;
  for (pga::vertex_t v = 1; v < g.num_vertices(); ++v) {
    if (g.out().degree(v) > g.out().degree(best)) best = v;
  }
  return best;
}

// Distances (BFS, SSSP), component labels, or ranks.
using Answer = std::variant<std::vector<std::uint32_t>, std::vector<double>>;

struct Reference {
  Answer answer;
  std::uint64_t traversed = 0;  // edges behind the MTEPS figure
};

// The best serial answer, itself checked by the independent validator.
inline Reference make_reference(const Options& o, const pga::Graph& g, pga::vertex_t source) {
  Reference r;
  pga::validate::Result problem;
  if (o.algorithm == "bfs" || o.algorithm == "sssp") {
    const bool bfs = o.algorithm == "bfs";
    auto dist = bfs ? pga::baseline::bfs(g, source) : pga::baseline::sssp(g, source);
    problem = bfs ? pga::validate::bfs(g, source, dist) : pga::validate::sssp(g, source, dist);
    for (pga::vertex_t v = 0; v < g.num_vertices(); ++v) {
      if (dist[v] != pga::unreached) r.traversed += g.out().degree(v);
    }
    r.answer = std::move(dist);
  } else if (o.algorithm == "cc") {
    auto label = pga::baseline::connected_components(g);
    problem = pga::validate::connected_components(g, label);
    r.traversed = g.num_edges();
    r.answer = std::move(label);
  } else {
    const auto options = pagerank_options(o);
    auto rank = pga::baseline::pagerank(g, options);
    if (o.iterations == 0) problem = pga::validate::pagerank(g, rank);
    r.traversed = g.num_edges() *
                  static_cast<std::uint64_t>(o.iterations > 0 ? o.iterations : 1);
    r.answer = std::move(rank);
  }
  if (problem) throw std::runtime_error("the serial reference failed validation: " + *problem);
  return r;
}

// Integer answers must match exactly, ranks within an L1 distance of 1e-6.
inline bool matches(const Answer& answer, const Answer& reference) {
  if (const auto* exact = std::get_if<std::vector<std::uint32_t>>(&answer)) {
    return *exact == std::get<std::vector<std::uint32_t>>(reference);
  }
  const auto& a = std::get<std::vector<double>>(answer);
  const auto& b = std::get<std::vector<double>>(reference);
  if (a.size() != b.size()) return false;
  double l1 = 0;
  for (std::size_t i = 0; i < a.size(); ++i) l1 += std::abs(a[i] - b[i]);
  return l1 < 1e-6;
}

struct Run {
  double ms = 0;
  pga::Stats stats;
};

struct Report {
  int ranks = 1;
  double edge_cut = 0, partition_imbalance = 1;
  std::vector<Run> runs;
  bool valid = true;
};

// Prints the result and appends it to the CSV file. Returns the exit status.
inline int report(const Options& o, Report r, std::uint64_t traversed) {
  std::sort(r.runs.begin(), r.runs.end(), [](const Run& a, const Run& b) { return a.ms < b.ms; });
  const Run& median = r.runs[r.runs.size() / 2];
  const double ms = r.runs.size() % 2 == 1
                        ? median.ms
                        : (median.ms + r.runs[r.runs.size() / 2 - 1].ms) / 2;
  const pga::Stats& s = median.stats;
  const double mteps = ms > 0 ? static_cast<double>(traversed) / ms / 1000.0 : 0;
  const double comm_share = ms > 0 ? s.comm_seconds * 1000.0 / ms : 0;
  const bool omp_like = o.backend == "omp" || o.backend == "simd";
  const std::string balance = omp_like ? o.balance : "-";
  const std::string direction = omp_like ? o.direction : "-";
  const std::string partition = o.backend == "mpi" ? o.partition : "-";

  std::printf(
      "median_ms %.3f\nmin_ms %.3f\nmax_ms %.3f\nmteps %.2f\nsupersteps %llu\n"
      "edges_inspected %llu\nimbalance %.3f\n",
      ms, r.runs.front().ms, r.runs.back().ms, mteps,
      static_cast<unsigned long long>(s.supersteps),
      static_cast<unsigned long long>(s.edges_inspected), s.imbalance());
  if (o.backend == "mpi") {
    std::printf("comm_share %.3f\nbytes_sent %llu\nedge_cut %.4f\npartition_imbalance %.3f\n",
                comm_share, static_cast<unsigned long long>(s.bytes_sent), r.edge_cut,
                r.partition_imbalance);
  }
  std::printf("valid %s\n", r.valid ? "yes" : "NO");

  if (!o.csv.empty()) {
    const bool fresh = !std::ifstream(o.csv).good();
    std::FILE* file = std::fopen(o.csv.c_str(), "a");
    if (!file) throw std::runtime_error("cannot write " + o.csv);
    if (fresh) {
      std::fputs(
          "dataset,algorithm,backend,threads,ranks,balance,direction,partition,iterations,runs,"
          "median_ms,min_ms,max_ms,mteps,supersteps,pull_supersteps,edges_inspected,activations,"
          "imbalance,advance_ms,comm_ms,comm_share,bytes_sent,edge_cut,partition_imbalance,"
          "valid\n",
          file);
    }
    std::fprintf(file,
                 "%s,%s,%s,%d,%d,%s,%s,%s,%d,%zu,%.4f,%.4f,%.4f,%.3f,%llu,%llu,%llu,%llu,%.4f,"
                 "%.4f,%.4f,%.4f,%llu,%.5f,%.4f,%d\n",
                 o.dataset.c_str(), o.algorithm.c_str(), o.backend.c_str(), o.threads, r.ranks,
                 balance.c_str(), direction.c_str(), partition.c_str(), o.iterations,
                 r.runs.size(), ms, r.runs.front().ms, r.runs.back().ms, mteps,
                 static_cast<unsigned long long>(s.supersteps),
                 static_cast<unsigned long long>(s.pull_supersteps),
                 static_cast<unsigned long long>(s.edges_inspected),
                 static_cast<unsigned long long>(s.activations), s.imbalance(),
                 s.advance_seconds * 1000.0, s.comm_seconds * 1000.0, comm_share,
                 static_cast<unsigned long long>(s.bytes_sent), r.edge_cut, r.partition_imbalance,
                 r.valid ? 1 : 0);
    std::fclose(file);
  }
  return r.valid ? 0 : 1;
}

}  // namespace app
