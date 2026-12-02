#pragma once

#include "common.hpp"

#include <algorithm>
#include <cassert>

namespace v2 {

// Both heap types store vertex IDs and look up keys in the current distance row.
template<int Arity>
class IndexedHeap {
    const Real* distance_;
    std::vector<int> heap_;
    std::vector<int> position_;

    void place(int index, int vertex) {
        heap_[index] = vertex;
        position_[vertex] = index;
    }

public:
    IndexedHeap(int n, const Real* distance) : distance_(distance), position_(n, -1) {
        heap_.reserve(n);
    }
    bool empty() const { return heap_.empty(); }

    void offer(int vertex, bool newly_seen) {
        int index = position_[vertex];
        if (newly_seen) {
            index = static_cast<int>(heap_.size());
            heap_.push_back(vertex);
        }
        while (index > 0) {
            const int parent = (index - 1) / Arity;
            if (distance_[heap_[parent]] <= distance_[vertex]) {
                break;
            }
            place(index, heap_[parent]);
            index = parent;
        }
        place(index, vertex);
    }

    int pop_min() {
        const int root = heap_.front();
        const int last = heap_.back();
        heap_.pop_back();
        const int size = static_cast<int>(heap_.size());
        if (size > 0) {
            int index = 0;
            while (Arity * index + 1 < size) {
                int best = Arity * index + 1;
                const int end = std::min(best + Arity, size);
                for (int child = best + 1; child < end; ++child) {
                    if (distance_[heap_[child]] < distance_[heap_[best]]) {
                        best = child;
                    }
                }
                if (distance_[last] <= distance_[heap_[best]]) {
                    break;
                }
                place(index, heap_[best]);
                index = best;
            }
            place(index, last);
        }
        return root;
    }
};

class FibonacciHeap {
    struct Node {
        int left = -1, right = -1, parent = -1, child = -1;
        int degree = 0;
        bool marked = false;
    };

    const Real* distance_;
    std::vector<Node> nodes_;
    std::vector<int> by_degree_;
    int roots_ = -1;
    int minimum_ = -1;

    void insert_in_ring(int& head, int vertex) {
        auto& node = nodes_[vertex];
        if (head < 0) {
            node.left = node.right = vertex;
            head = vertex;
        } else {
            const int tail = nodes_[head].left;
            node.left = tail;
            node.right = head;
            nodes_[tail].right = vertex;
            nodes_[head].left = vertex;
        }
    }

    void remove_from_ring(int& head, int vertex) {
        auto& node = nodes_[vertex];
        if (node.right == vertex) {
            head = -1;
        } else {
            if (head == vertex) {
                head = node.right;
            }
            nodes_[node.left].right = node.right;
            nodes_[node.right].left = node.left;
        }
        node.left = node.right = vertex;
    }

    void add_root(int vertex, bool update_minimum) {
        nodes_[vertex].parent = -1;
        nodes_[vertex].marked = false;
        insert_in_ring(roots_, vertex);
        if (update_minimum && (minimum_ < 0 || distance_[vertex] < distance_[minimum_])) {
            minimum_ = vertex;
        }
    }

    void cut(int vertex, int parent) {
        remove_from_ring(nodes_[parent].child, vertex);
        --nodes_[parent].degree;
        add_root(vertex, true);
    }

    void consolidate() {
        int largest_degree = -1;
        while (roots_ >= 0) {
            int root = roots_;
            remove_from_ring(roots_, root);
            int degree = nodes_[root].degree;
            while (by_degree_[degree] >= 0) {
                int other = by_degree_[degree];
                by_degree_[degree] = -1;
                if (distance_[other] < distance_[root]) {
                    std::swap(root, other);
                }
                nodes_[other].parent = root;
                nodes_[other].marked = false;
                insert_in_ring(nodes_[root].child, other);
                degree = ++nodes_[root].degree;
                assert(degree < static_cast<int>(by_degree_.size()));
            }
            by_degree_[degree] = root;
            largest_degree = std::max(largest_degree, degree);
        }
        for (int degree = 0; degree <= largest_degree; ++degree) {
            if (by_degree_[degree] >= 0) {
                add_root(by_degree_[degree], true);
                by_degree_[degree] = -1;
            }
        }
    }

public:
    FibonacciHeap(int n, const Real* distance)
        : distance_(distance), nodes_(n),
          by_degree_(2 * std::numeric_limits<unsigned>::digits + 2, -1) {}
    bool empty() const { return minimum_ < 0; }

    void offer(int vertex, bool newly_seen) {
        if (newly_seen) {
            add_root(vertex, true);
            return;
        }
        int parent = nodes_[vertex].parent;
        if (parent < 0) {
            if (minimum_ != vertex && distance_[vertex] < distance_[minimum_]) {
                minimum_ = vertex;
            }
            return;
        }
        if (!(distance_[vertex] < distance_[parent])) {
            return;
        }
        cut(vertex, parent);
        while (nodes_[parent].parent >= 0) {
            if (!nodes_[parent].marked) {
                nodes_[parent].marked = true;
                break;
            }
            const int grandparent = nodes_[parent].parent;
            cut(parent, grandparent);
            parent = grandparent;
        }
    }

    int pop_min() {
        const int vertex = minimum_;
        remove_from_ring(roots_, vertex);
        minimum_ = -1;
        while (nodes_[vertex].child >= 0) {
            const int child = nodes_[vertex].child;
            remove_from_ring(nodes_[vertex].child, child);
            add_root(child, false);
        }
        consolidate();
        return vertex;
    }
};

template<class Heap>
Distances dijkstra(const Graph& graph) {
    Distances result(graph.pairs(), infinity);
    enum State : unsigned char { unseen, queued, settled };
    for (int source = 0; source < graph.n; ++source) {
        Real* distance = result.data() + graph.row(source);
        std::vector<State> state(graph.n, unseen);
        Heap heap(graph.n, distance);
        distance[source] = 0;
        state[source] = queued;
        heap.offer(source, true);

        while (!heap.empty()) {
            const int u = heap.pop_min();
            state[u] = settled;
            for (int i = graph.offset[u]; i < graph.offset[u + 1]; ++i) {
                const auto& edge = graph.edges[i];
                if (state[edge.to] == settled) {
                    continue;
                }
                const Real candidate = distance[u] + edge.weight;
                if (candidate < distance[edge.to]) {
                    distance[edge.to] = candidate;
                    heap.offer(edge.to, state[edge.to] == unseen);
                    state[edge.to] = queued;
                }
            }
        }
    }
    return result;
}

}  // namespace v2
