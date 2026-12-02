#pragma once

#include "random_graph.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace v2 {

struct Counts {
    std::uint64_t comparisons = 0;
    std::uint64_t additions = 0;
    std::uint64_t fallbacks = 0;
};

// Each process measures one solver at a time. Integer tie-breaks are free.
inline Counts counts;

struct Real {
    double value;
    constexpr Real(double x = 0) : value(x) {}

    static void count_comparison(Real a, Real b) {
        counts.comparisons += std::isfinite(a.value) && std::isfinite(b.value);
    }
    friend bool operator<(Real a, Real b) {
        count_comparison(a, b);
        return a.value < b.value;
    }
    friend bool operator<=(Real a, Real b) {
        count_comparison(a, b);
        return a.value <= b.value;
    }
    friend bool operator==(Real a, Real b) {
        count_comparison(a, b);
        return a.value == b.value;
    }
    friend Real operator+(Real a, Real b) {
        ++counts.additions;
        return a.value + b.value;
    }
};

inline constexpr Real infinity = std::numeric_limits<double>::infinity();
using Distances = std::vector<Real>;

struct Graph {
    int n;
    std::vector<int> offset;
    std::vector<Edge> edges;
    std::vector<int> source_of;

    explicit Graph(const std::vector<std::vector<Edge>>& outgoing)
        : n(static_cast<int>(outgoing.size())), offset(n + 1) {
        for (int u = 0; u < n; ++u) {
            edges.insert(edges.end(), outgoing[u].begin(), outgoing[u].end());
            source_of.insert(source_of.end(), outgoing[u].size(), u);
            offset[u + 1] = static_cast<int>(edges.size());
        }
    }
    std::size_t row(int source) const { return std::size_t(source) * n; }
    std::size_t pairs() const { return std::size_t(n) * n; }
};

struct Key {
    Real distance = infinity;
    int hops = 0;
    int vertex = -1;

    bool exists() const { return vertex >= 0; }
    Key via(double weight) const { return {distance + weight, hops + 1, vertex}; }
};

// Keep the paper benchmark's short-circuit order: < and == are separate
// real comparisons whenever both operands are finite.
inline bool precedes(Key a, Key b) {
    if (a.distance < b.distance) {
        return true;
    }
    if (!(a.distance == b.distance) || !std::isfinite(a.distance.value)) {
        return false;
    }
    return a.hops != b.hops ? a.hops < b.hops : a.vertex < b.vertex;
}

class SettledPairs {
    const std::size_t words_per_row_;
    std::vector<std::uint64_t> bits_;

public:
    explicit SettledPairs(int n)
        : words_per_row_((std::size_t(n) + 63) / 64), bits_(n * words_per_row_) {}

    bool contains(int source, int vertex) const {
        return (bits_[source * words_per_row_ + vertex / 64] >> (vertex % 64)) & 1;
    }
    void insert(int source, int vertex) {
        bits_[source * words_per_row_ + vertex / 64] |= std::uint64_t(1) << (vertex % 64);
    }
};

// At a given rank, these lists group the waiting edges by the vertex
// whose next candidate can resolve them. Edge IDs index next directly.
struct WaitingEdges {
    std::vector<int> first, next;
    WaitingEdges(int n, int m) : first(n, -1), next(m, -1) {}
    void add(int vertex, int edge) {
        next[edge] = first[vertex];
        first[vertex] = edge;
    }
};

}  // namespace v2

