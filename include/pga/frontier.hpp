// The active set. Sparse = list of vertex ids, dense = one bit per vertex.
#pragma once

#include <bit>
#include <utility>
#include <vector>

#include "pga/types.hpp"

namespace pga {

class SparseFrontier {
 public:
  SparseFrontier() = default;
  explicit SparseFrontier(std::vector<vertex_t> vertices) : vertices_(std::move(vertices)) {}

  std::size_t size() const { return vertices_.size(); }
  bool empty() const { return vertices_.empty(); }
  vertex_t operator[](std::size_t i) const { return vertices_[i]; }
  auto begin() const { return vertices_.begin(); }
  auto end() const { return vertices_.end(); }

  // Not thread safe: parallel backends fill per thread buffers and concatenate.
  void add(vertex_t v) { vertices_.push_back(v); }
  void clear() { vertices_.clear(); }
  std::vector<vertex_t>& vertices() { return vertices_; }

 private:
  std::vector<vertex_t> vertices_;
};

class DenseFrontier {
 public:
  explicit DenseFrontier(vertex_t num_vertices)
      : num_vertices_(num_vertices), words_((static_cast<std::size_t>(num_vertices) + 63) / 64) {}

  vertex_t universe() const { return num_vertices_; }
  bool contains(vertex_t v) const { return (words_[v / 64] >> (v % 64)) & 1U; }
  void add(vertex_t v) { words_[v / 64] |= std::uint64_t{1} << (v % 64); }  // not thread safe

  std::size_t size() const {
    std::size_t total = 0;
    for (std::uint64_t word : words_) total += static_cast<std::size_t>(std::popcount(word));
    return total;
  }

  // Raw words, for SIMD and parallel operators.
  std::vector<std::uint64_t>& words() { return words_; }
  const std::vector<std::uint64_t>& words() const { return words_; }

 private:
  vertex_t num_vertices_;
  std::vector<std::uint64_t> words_;
};

inline DenseFrontier to_dense(const SparseFrontier& sparse, vertex_t num_vertices) {
  DenseFrontier dense(num_vertices);
  for (vertex_t v : sparse) dense.add(v);
  return dense;
}

// Ids come out sorted and without duplicates.
inline SparseFrontier to_sparse(const DenseFrontier& dense) {
  SparseFrontier sparse;
  const auto& words = dense.words();
  for (std::size_t i = 0; i < words.size(); ++i) {
    for (std::uint64_t word = words[i]; word != 0; word &= word - 1) {
      sparse.add(static_cast<vertex_t>(i * 64 + std::countr_zero(word)));
    }
  }
  return sparse;
}

}  // namespace pga
