#pragma once

#include "basic_rr.hpp"

#include <cassert>

namespace v2 {

// Stored by settlement rank, so each edge can advance its cursor monotonically.
// Separate arrays let the cursor scan vertex IDs without touching distances.
class SettledLists {
    const Graph& graph_;
    std::vector<int> vertices_, hops_;
    Distances distances_;

public:
    std::vector<int> length;
    explicit SettledLists(const Graph& graph)
        : graph_(graph), vertices_(graph.pairs()), hops_(graph.pairs()),
          distances_(graph.pairs()), length(graph.n) {}

    int vertex(int source, int rank) const {
        return vertices_[graph_.row(source) + rank];
    }
    Key key(int source, int rank) const {
        const auto i = graph_.row(source) + rank;
        return {distances_[i], hops_[i], vertices_[i]};
    }
    void append(int source, Key entry) {
        const auto i = graph_.row(source) + length[source]++;
        vertices_[i] = entry.vertex;
        hops_[i] = entry.hops;
        distances_[i] = entry.distance;
    }
    Distances distance_matrix() const {
        Distances result(graph_.pairs(), infinity);
        for (int source = 0; source < graph_.n; ++source) {
            for (int rank = 0; rank < length[source]; ++rank) {
                const Key entry = key(source, rank);
                result[graph_.row(source) + entry.vertex] = entry.distance;
            }
        }
        return result;
    }
};

// Return an empty matrix if Report exhausts its propagation budget.
// All work up to this point remains charged when basic R&R takes over.
inline Distances try_blocked_rr(const Graph& graph, std::uint64_t budget) {
    constexpr int block_size = 32;
    const int n = graph.n;
    const int m = static_cast<int>(graph.edges.size());
    SettledLists lists(graph);
    SettledPairs settled(n);
    std::vector<unsigned char> active(n, true), queued(n);
    std::vector<int> last(n, -1), cursor(m);
    std::vector<Key> cached(m), best(n);
    WaitingEdges waiting(n, m);

    auto append = [&](int source, Key entry) {
        if (!entry.exists()) {
            active[source] = false;
            return;
        }
        lists.append(source, entry);
        last[source] = entry.vertex;
        settled.insert(source, entry.vertex);
    };

    auto edge_candidate = [&](int source, int edge) {
        const Edge& arc = graph.edges[edge];
        Key& candidate = cached[edge];
        int& rank = cursor[edge];
        if (candidate.exists()) {
            if (candidate.vertex != last[source]) {
                return candidate;
            }
            ++rank;
        }
        while (rank < lists.length[arc.to] && settled.contains(source, lists.vertex(arc.to, rank))) {
            ++rank;
        }
        candidate = rank == lists.length[arc.to] ? Key{} : lists.key(arc.to, rank).via(arc.weight);
        return candidate;
    };

    for (int source = 0; source < n; ++source) {
        append(source, {0, 0, source});
    }

    std::vector<int> stalled, participants, worklist;
    for (int begin = 1; begin < n; begin += block_size) {
        const int end = std::min(n, begin + block_size);
        stalled.clear();

        // Run: settle consecutive vertices while the visible minimum beats
        // every lower bound from a neighbor whose list is still too short.
        for (int source = 0; source < n; ++source) {
            while (active[source] && lists.length[source] < end) {
                Key visible, lower_bound;
                bool has_unknown = false;
                for (int i = graph.offset[source]; i < graph.offset[source + 1]; ++i) {
                    const Edge& edge = graph.edges[i];
                    const Key candidate = edge_candidate(source, i);
                    if (candidate.exists()) {
                        if (precedes(candidate, visible)) {
                            visible = candidate;
                        }
                    } else if (active[edge.to]) {
                        has_unknown = true;
                        const Key bound = lists.key(edge.to, lists.length[edge.to] - 1).via(edge.weight);
                        if (precedes(bound, lower_bound)) {
                            lower_bound = bound;
                        }
                    }
                }
                if (has_unknown && (!visible.exists() || precedes(lower_bound, visible))) {
                    stalled.push_back(source);
                    break;
                }
                append(source, visible);
            }
        }

        // Report: at a given rank, each unresolved edge waits on a neighbor
        // at that same rank. Propagate improvements backward along those edges.
        for (int rank = begin; rank < end && !stalled.empty(); ++rank) {
            participants.clear();
            for (int source : stalled) {
                if (active[source] && lists.length[source] == rank) {
                    participants.push_back(source);
                    waiting.first[source] = -1;
                }
            }
            for (int source : participants) {
                Key visible;
                for (int i = graph.offset[source]; i < graph.offset[source + 1]; ++i) {
                    const int neighbor = graph.edges[i].to;
                    const Key candidate = edge_candidate(source, i);
                    if (candidate.exists()) {
                        if (precedes(candidate, visible)) {
                            visible = candidate;
                        }
                    } else if (active[neighbor]) {
                        assert(lists.length[neighbor] == rank);
                        waiting.add(neighbor, i);
                    }
                }
                best[source] = visible;
            }
            for (int source : participants) {
                if (waiting.first[source] >= 0 && best[source].exists()) {
                    queued[source] = true;
                    worklist.push_back(source);
                }
            }
            while (!worklist.empty()) {
                const int neighbor = worklist.back();
                worklist.pop_back();
                queued[neighbor] = false;
                const Key next = best[neighbor];
                for (int i = waiting.first[neighbor]; i >= 0; i = waiting.next[i]) {
                    if (budget == 0) {
                        return {};
                    }
                    --budget;
                    const int source = graph.source_of[i];
                    const Key candidate = next.via(graph.edges[i].weight);
                    if (precedes(candidate, best[source])) {
                        best[source] = candidate;
                        if (waiting.first[source] >= 0 && !queued[source]) {
                            queued[source] = true;
                            worklist.push_back(source);
                        }
                    }
                }
            }
            for (int source : participants) {
                append(source, best[source]);
            }
        }
    }
    return lists.distance_matrix();
}

inline Distances blocked_rr(const Graph& graph) {
    const auto budget = 4ULL * graph.n * (graph.n + graph.edges.size());
    auto result = try_blocked_rr(graph, budget);
    if (result.empty()) {
        ++counts.fallbacks;
        return basic_rr(graph);
    }
    return result;
}

}  // namespace v2
