# MPI on three computers

7 December 2026. One MPI rank per computer, 4 threads per rank, median of 5 runs after one
warm up run. 140 rows (76 in `cluster.csv`, 64 in `onenode.csv`), all with a correct answer and
none unstable. The hardware is in [machine.txt](machine.txt). Orkut was left out to save time.

* `cluster.csv`: 1, 2 and 3 computers over the network.
* `onenode.csv`: the same 2 and 3 ranks with 4 threads each, all on the desktop. The difference
  to `cluster.csv` shows the cost of the network (and of the slower laptops).

Median time in ms. PageRank runs 20 iterations. The time includes gathering the answer on
every computer.

| graph | algorithm | 1 computer | 2, block | 2, METIS | 3, block | 3, METIS | 3 ranks on the desktop, METIS | communication share (3, METIS) |
|---|---|---|---|---|---|---|---|---|
| web-Google | pagerank | 129 | 7395 | 699 | 9690 | 964 | 246 | 88% |
| web-Google | bfs | 39 | 618 | 244 | 732 | 353 | 34 | 94% |
| web-Google | sssp | 129 | 2306 | 340 | 2172 | 459 | 100 | 89% |
| web-Google | cc | 129 | 1615 | 335 | 2562 | 438 | 124 | 83% |
| roadNet-CA | pagerank | 225 | 1128 | 922 | 1525 | 1626 | 219 | 91% |
| roadNet-CA | bfs | 267 | 1144 | 1184 | 2138 | 2092 | 297 | 94% |
| roadNet-CA | sssp | 867 | 2080 | 2090 | 3865 | 3217 | 806 | 91% |
| roadNet-CA | cc | 1338 | 2243 | 2291 | 3044 | 3044 | 937 | 81% |
| soc-LiveJournal1 | pagerank | 1701 | 27213 | 14273 | 38920 | 19716 | 1993 | 96% |
| soc-LiveJournal1 | bfs | 396 | 3437 | 2362 | 5219 | 3120 | 409 | 92% |
| soc-LiveJournal1 | sssp | 1920 | 11272 | 8057 | 15958 | 8644 | 1980 | 94% |
| soc-LiveJournal1 | cc | 822 | 4665 | 3613 | 6253 | 4097 | 919 | 89% |

## What this shows

1. **Every run on 2 or 3 computers is slower than on one** (64 of 64).
2. The network is the limit. PageRank on LiveJournal with METIS sends 258 MB over 3 computers,
   86 MB each on average. At 93 Mbps that alone needs about 7 s; one computer needs 1.7 s in all.
3. BFS on roadNet-CA sends only 5 kB with METIS, but needs 727 supersteps, and each one waits
   for the network.
4. METIS matters far more over the network than on one machine: PageRank on web-Google with 3
   computers takes 0.96 s instead of 9.7 s with block (10 times faster), because it cuts 0.8%
   of the edges instead of 67%.

## Network

`network-node1.txt` and `network-node2.txt` hold the iperf3 and ping output. iperf3 uses the
normal Linux clock, which ran 8 percent slow on node0 and 8 percent fast on node2 (decision 27),
so use the receiver line of node1: 93 Mbps. The ping averages are 1.1 and 1.6 ms. The graph
programs use the raw hardware clock, which was correct on all three.
