#include "blocked_rr.hpp"
#include "dijkstra.hpp"

#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

template<class Integer>
Integer parse_integer(std::string_view argument) {
    Integer value{};
    const char* end = argument.data() + argument.size();
    const auto parsed = std::from_chars(argument.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::invalid_argument("expected a decimal integer: " + std::string(argument));
    }
    return value;
}

void write_counts(const char* name, const v2::Counts& counts) {
    std::cout << name << ',' << counts.comparisons << ',' << counts.additions
              << ',' << counts.fallbacks << '\n';
}

using Solver = v2::Distances (*)(const v2::Graph&);

void measure_and_verify(const char* name, Solver solve, const v2::Graph& graph,
                        const v2::Distances& reference) {
    v2::counts = {};
    const auto result = solve(graph);
    const auto measured = v2::counts;
    if (result.size() != reference.size()) {
        throw std::runtime_error(std::string(name) + " returned the wrong matrix size");
    }
    for (std::size_t i = 0; i < result.size(); ++i) {
        // Raw values exclude verification from the counters and compare infinities exactly.
        if (reference[i].value != result[i].value) {
            throw std::runtime_error(std::string(name) + " disagrees at source "
                + std::to_string(i / graph.n) + ", target " + std::to_string(i % graph.n));
        }
    }
    write_counts(name, measured);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Usage: benchmark N M SEED\n";
        return 2;
    }
    try {
        const int n = parse_integer<int>(argv[1]);
        const int m = parse_integer<int>(argv[2]);
        const auto seed = parse_integer<std::uint64_t>(argv[3]);
        const v2::Graph graph(v2::sample_graph(n, m, seed));

        v2::counts = {};
        const auto reference = v2::dijkstra<v2::IndexedHeap<2>>(graph);
        write_counts("dijkstra2", v2::counts);
        measure_and_verify("dijkstra4", v2::dijkstra<v2::IndexedHeap<4>>, graph, reference);
        measure_and_verify("dijkstra_fib", v2::dijkstra<v2::FibonacciHeap>, graph, reference);
        measure_and_verify("rr", v2::basic_rr, graph, reference);
        measure_and_verify("blocked32", v2::blocked_rr, graph, reference);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
