#pragma once

#include "common.hpp"

#include <numeric>
#include <utility>

namespace v2 {

// Basic R&R. At each rank, first collect candidates that are already visible
// in a neighbor's settled list. Only unresolved dependencies enter the worklist.
inline Distances basic_rr(const Graph& graph) {
    const int n = graph.n;
    const int m = static_cast<int>(graph.edges.size());
    Distances distance(graph.pairs(), infinity);
    std::vector<int> hops(graph.pairs()), settled_order(graph.pairs());
    SettledPairs settled(n);
    std::vector<int> length(n), last(n, -1), cursor(m), cached_vertex(m, -1);
    std::vector<std::vector<Key>> stacks(n);
    std::vector<Key> top(n);

    auto key_for = [&](int source, int vertex) -> Key {
        const auto index = graph.row(source) + vertex;
        return {distance[index], hops[index], vertex};
    };

    auto settle = [&](int source, int vertex) {
        const auto base = graph.row(source);
        settled.insert(source, vertex);
        settled_order[base + length[source]++] = vertex;
        last[source] = vertex;
        const Real from_distance = distance[base + vertex];
        const int next_hops = hops[base + vertex] + 1;
        for (int i = graph.offset[vertex]; i < graph.offset[vertex + 1]; ++i) {
            const Edge& edge = graph.edges[i];
            if (settled.contains(source, edge.to)) {
                continue;
            }
            const auto index = base + edge.to;
            const Real candidate = from_distance + edge.weight;
            if (candidate < distance[index] ||
                (candidate == distance[index] && next_hops < hops[index])) {
                distance[index] = candidate;
                hops[index] = next_hops;
            }
        }
        auto& stack = stacks[source];
        while (!stack.empty() && settled.contains(source, stack.back().vertex)) {
            stack.pop_back();
        }
        top[source] = stack.empty() ? Key{} : stack.back();
    };

    auto offer = [&](int source, Key candidate) {
        if (!precedes(candidate, top[source])) {
            return false;
        }
        stacks[source].push_back(candidate);
        top[source] = candidate;
        return true;
    };

    auto first_unsettled = [&](int source, int edge) {
        const int neighbor = graph.edges[edge].to;
        int& cached = cached_vertex[edge];
        int& rank = cursor[edge];
        if (cached >= 0) {
            if (cached != last[source]) {
                return cached;
            }
            ++rank;
        }
        const auto base = graph.row(neighbor);
        while (rank < length[neighbor] && settled.contains(source, settled_order[base + rank])) {
            ++rank;
        }
        cached = rank < length[neighbor] ? settled_order[base + rank] : -1;
        return cached;
    };

    std::vector<int> active(n), next_active, worklist;
    std::iota(active.begin(), active.end(), 0);
    for (int source : active) {
        distance[graph.row(source) + source] = 0;
        settle(source, source);
    }
    WaitingEdges waiting(n, m);
    std::vector<unsigned char> queued(n);
    for (int rank = 1; rank < n && !active.empty(); ++rank) {
        std::fill(waiting.first.begin(), waiting.first.end(), -1);
        for (int source : active) {
            Key best = top[source];
            for (int i = graph.offset[source]; i < graph.offset[source + 1]; ++i) {
                const int vertex = first_unsettled(source, i);
                if (vertex >= 0) {
                    const Key candidate = key_for(source, vertex);
                    if (precedes(candidate, best)) {
                        best = candidate;
                    }
                } else if (length[graph.edges[i].to] == rank) {
                    waiting.add(graph.edges[i].to, i);
                }
            }
            offer(source, best);
        }
        for (int source : active) {
            if (waiting.first[source] >= 0 && top[source].exists()) {
                queued[source] = true;
                worklist.push_back(source);
            }
        }
        while (!worklist.empty()) {
            const int neighbor = worklist.back();
            worklist.pop_back();
            queued[neighbor] = false;
            const int vertex = top[neighbor].vertex;
            for (int i = waiting.first[neighbor]; i >= 0; i = waiting.next[i]) {
                const int source = graph.source_of[i];
                if (offer(source, key_for(source, vertex)) &&
                    waiting.first[source] >= 0 && !queued[source]) {
                    worklist.push_back(source);
                    queued[source] = true;
                }
            }
        }
        next_active.clear();
        for (int source : active) {
            if (top[source].exists()) {
                settle(source, top[source].vertex);
                next_active.push_back(source);
            }
        }
        active.swap(next_active);
    }
    return distance;
}

}  // namespace v2
