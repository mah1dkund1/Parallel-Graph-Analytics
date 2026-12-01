#include "pga/io.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace pga {
namespace {

constexpr std::array<char, 8> magic{'P', 'G', 'A', 'C', 'S', 'R', '0', '1'};
// Largest usable id: ids and the vertex count must both fit in vertex_t.
constexpr std::uint64_t max_id = std::numeric_limits<vertex_t>::max() - 1;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

// Reads the next unsigned integer of a line and advances past it.
bool next_number(std::string_view& line, std::uint64_t& value) {
  const std::size_t start = line.find_first_not_of(" \t\r,");
  if (start == std::string_view::npos) return false;
  line.remove_prefix(start);
  const auto [end, error] = std::from_chars(line.data(), line.data() + line.size(), value);
  if (error != std::errc{}) fail("expected a non-negative integer near '" + std::string(line) + "'");
  line.remove_prefix(static_cast<std::size_t>(end - line.data()));
  return true;
}

weight_t to_weight(std::uint64_t value) {
  if (value == 0 || value > std::numeric_limits<weight_t>::max()) {
    fail("edge weights must be positive 32-bit integers");
  }
  return static_cast<weight_t>(value);
}

template <class T>
void write_array(std::ofstream& file, const std::vector<T>& values) {
  file.write(reinterpret_cast<const char*>(values.data()),
             static_cast<std::streamsize>(values.size() * sizeof(T)));
}

template <class T>
void read_array(std::ifstream& file, std::vector<T>& values, std::size_t count) {
  values.resize(count);
  file.read(reinterpret_cast<char*>(values.data()),
            static_cast<std::streamsize>(count * sizeof(T)));
}

}  // namespace

Graph read_edge_list(std::istream& in, const BuildOptions& options) {
  std::vector<Edge> edges;
  vertex_t n = 0;
  std::string text;
  while (std::getline(in, text)) {
    std::string_view line = text;
    const std::size_t start = line.find_first_not_of(" \t\r");
    if (start == std::string_view::npos || line[start] == '#' || line[start] == '%') continue;
    std::uint64_t u = 0, v = 0, w = 1;
    if (!next_number(line, u) || !next_number(line, v)) fail("edge line needs two vertex ids");
    next_number(line, w);
    if (u > max_id || v > max_id) fail("vertex id does not fit in 32 bits");
    edges.push_back({static_cast<vertex_t>(u), static_cast<vertex_t>(v), to_weight(w)});
    n = std::max(n, static_cast<vertex_t>(std::max(u, v) + 1));
  }
  return Graph::from_edges(n, std::move(edges), options);
}

Graph read_matrix_market(std::istream& in, BuildOptions options) {
  std::string text;
  if (!std::getline(in, text)) fail("empty Matrix Market file");
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  std::istringstream header(text);
  std::string banner, object, format, field, symmetry;
  header >> banner >> object >> format >> field >> symmetry;
  if (banner != "%%matrixmarket" || object != "matrix" || format != "coordinate") {
    fail("only Matrix Market coordinate matrices are supported");
  }
  if (symmetry != "general") options.symmetrize = true;

  do {
    if (!std::getline(in, text)) fail("Matrix Market size line is missing");
  } while (text.empty() || text[0] == '%');
  std::string_view size_line = text;
  std::uint64_t rows = 0, cols = 0, entries = 0;
  if (!next_number(size_line, rows) || !next_number(size_line, cols) ||
      !next_number(size_line, entries)) {
    fail("bad Matrix Market size line");
  }
  const std::uint64_t n = std::max(rows, cols);
  if (n > max_id) fail("matrix is too large for 32-bit vertex ids");

  std::vector<Edge> edges;
  std::uint64_t read = 0;
  while (read < entries && std::getline(in, text)) {
    std::string_view line = text;
    if (line.find_first_not_of(" \t\r") == std::string_view::npos || line[0] == '%') continue;
    std::uint64_t u = 0, v = 0, w = 1;
    if (!next_number(line, u) || !next_number(line, v)) fail("matrix entry needs two indices");
    if (field == "integer") next_number(line, w);
    if (u == 0 || v == 0 || u > rows || v > cols) fail("matrix index out of range");
    edges.push_back(
        {static_cast<vertex_t>(u - 1), static_cast<vertex_t>(v - 1), to_weight(w)});
    ++read;
  }
  if (read != entries) fail("Matrix Market file ends early");
  return Graph::from_edges(static_cast<vertex_t>(n), std::move(edges), options);
}

void save_binary(const Graph& g, const std::string& path) {
  std::ofstream file(path, std::ios::binary);
  if (!file) fail("cannot write " + path);
  const std::uint64_t n = g.num_vertices();
  const std::uint64_t m = g.num_edges();
  const std::uint8_t directed = g.directed() ? 1 : 0;
  file.write(magic.data(), magic.size());
  file.write(reinterpret_cast<const char*>(&n), sizeof n);
  file.write(reinterpret_cast<const char*>(&m), sizeof m);
  file.write(reinterpret_cast<const char*>(&directed), sizeof directed);
  write_array(file, g.out().offsets);
  write_array(file, g.out().targets);
  write_array(file, g.out().weights);
  file.flush();
  if (!file) fail("error while writing " + path);
}

Graph load_binary(const std::string& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) fail("cannot open " + path);
  const auto size = static_cast<std::uint64_t>(file.tellg());
  file.seekg(0);

  std::array<char, 8> found{};
  std::uint64_t n = 0, m = 0;
  std::uint8_t directed = 0;
  file.read(found.data(), found.size());
  file.read(reinterpret_cast<char*>(&n), sizeof n);
  file.read(reinterpret_cast<char*>(&m), sizeof m);
  file.read(reinterpret_cast<char*>(&directed), sizeof directed);
  if (!file || found != magic) fail(path + " is not a graph cache file");
  // Check the size before allocating, so a damaged header cannot ask for huge arrays.
  constexpr std::uint64_t header = 8 + 8 + 8 + 1;
  const std::uint64_t per_edge = sizeof(vertex_t) + sizeof(weight_t);
  if (n > max_id || m > size / per_edge ||
      size != header + (n + 1) * sizeof(edge_t) + m * per_edge) {
    fail(path + " is truncated or corrupt");
  }
  Adjacency out;
  read_array(file, out.offsets, n + 1);
  read_array(file, out.targets, m);
  read_array(file, out.weights, m);
  if (!file) fail("error while reading " + path);
  return Graph::from_csr(std::move(out), directed != 0);
}

Graph load_graph(const std::string& path, const BuildOptions& options) {
  if (path.ends_with(".bin")) return load_binary(path);  // options were applied when cached
  std::ifstream file(path);
  if (!file) fail("cannot open " + path);
  if (path.ends_with(".mtx")) return read_matrix_market(file, options);
  return read_edge_list(file, options);
}

}  // namespace pga
