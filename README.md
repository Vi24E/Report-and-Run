# Sparse APSP operation counts

Benchmark code and experimental results for [*Report-and-Run: A Simple Optimal Algorithm for All-Pairs Shortest Paths in Sparse Graphs*](https://arxiv.org/abs/2612.03886) by Ken-ichi Kawarabayashi and Yu Kohara (arXiv:2612.03886).

Run `python3 run.py --jobs 4` from this directory to reproduce the experiment. It requires a C++17 compiler and Python 3. Set `CXX` to select a compiler. Each worker processes one graph at a time. The default is one worker.

## Inputs

For each of 1,024, 2,048 and 4,096 vertices, use average out-degrees of 1.5, 2, 4 and 8. Draw exactly `m = n × average out-degree` distinct arcs uniformly from the ordered pairs of different vertices. Accept disconnected graphs. Use a separate pseudorandom stream for weights, which are uniform integers from 1 to 10^9 divided by 2²⁰. Visit outgoing arcs in
ascending order of destination ID in every solver.

Use 16 trials in each of the 12 settings. Seeds are consecutive integers starting at 202612020000, in order of size, average out-degree, then trial (0 through 15). Each seed and edge count is recorded in the results.

## Results

- `results.csv` contains the finite-real comparisons, real additions and
  fallback count for each graph and solver. Each of the five solvers uses the same weighted graph. All distances, including unreachable pairs,
  must agree exactly with indexed binary-heap Dijkstra.
- `summary.csv` gives the mean counts per n² over the 16 trials in each
  setting. It retains each of the three Dijkstra implementations separately.
- `tables.md` displays these means to two decimal places in the layout of the manuscript's comparison and addition tables.

The experiment counts comparisons only when both distance operands are finite. Each executed comparison operator is counted separately. Additions count sums of a distance and an edge weight. Graph generation, integer operations and distance-matrix verification are outside the counters. Blocked R&R uses block size 32 and edge caching. If it reaches its propagation budget, the counts include both the attempted blocked run and the basic R&R fallback.

To inspect one graph, build and run the single-instance program:
```sh
c++ -std=c++17 -O3 benchmark.cpp -o benchmark
./benchmark 1024 2048 202612020016
```

Arguments are the vertex count, arc count and seed. The five output rows
give the algorithm name, finite-real comparisons, additions and fallbacks.
