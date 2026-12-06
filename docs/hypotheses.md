# Verdict on hypotheses H1 to H7

Targets are the ones in Table 7 of the proposal and on slide 11 ("we will report them as
confirmed or rejected, with data"). All numbers come from `docs/results/i7-14700/` (8
performance cores of an i7-14700, threads pinned one per core up to 8, 16 threads = 2 per
core, 10 repeats, medians; every answer checked against the serial baseline). One machine,
shared with other users, so differences of a few percent are not significant. H7 was
also tested on three computers (`docs/results/cluster/`). "Explained" means a measurement supports it; "not
explained" means we have the result but not the cause.

| # | Hypothesis | Verdict |
|---|---|---|
| H1 | mutex frontier stops scaling, lock free keeps scaling to the physical cores | **Confirmed** |
| H2 | at least 5x on 8 cores for BFS and PageRank on soc-LiveJournal1 | **BFS confirmed (13.5x), PageRank rejected (4.2x)** |
| H3 | edge balanced beats vertex mapped on power law graphs, ties on road networks | **Rejected** |
| H4 | direction switching at least 2x on social BFS, little gain on roadNet-CA | **Confirmed on social graphs; on roadNet-CA it is a loss, not "little gain"** |
| H5 | async faster for SSSP and CC on roadNet-CA, not on social graphs | **Rejected (the result is reversed for CC)** |
| H6 | SIMD gives 1.5x to 2x on the PageRank update | **Rejected (0.97x to 1.09x)** |
| H7 | correct on all partitions; over 2x on 4 ranks for PageRank; degree beats block | **Correctness confirmed; 2x rejected except roadNet-CA; degree vs block rejected (tie)** |

## H1: confirmed

Speedup over each design's own 1-thread run (`h1.csv`, BFS and SSSP, 4 graphs). The mutex
frontier is slower at 16 threads than at 1 thread in 6 of 8 cases and never exceeds 2.1x
(best: Orkut SSSP, 2.06x at 8 threads, 1.87x at 16). Lock free is faster at 8 threads than at 4 in all 8 cases and reaches
5.6x to 7.3x at 8 threads on 6 of 8 cases (up to 8.9x at 16 threads, web-Google SSSP).
Examples at 16 threads: web-Google BFS mutex 0.30x against lock free 5.11x; roadNet-CA SSSP
0.15x against 6.46x. Time ratio mutex over lock free at 16 threads: 5.0x (Orkut BFS) to 35.5x
(roadNet-CA SSSP); at 1 thread they are equal (0.83x to 1.12x), except Orkut SSSP 1.83x.
Caveats: lock free BFS on roadNet-CA scales poorly (1.93x at 8 threads, 1.47x at 16), and we
measured whole run time, not advance time alone.

## H2: BFS confirmed, PageRank rejected

soc-LiveJournal1, `omp` (edge balanced, direction auto) against the serial baseline
(`h2.csv`): BFS 13.49x at 8 threads (18.6x at 16); PageRank 4.16x at 8 threads (4.87x at 16,
the extra threads are hyperthreads). The 5x target is met for BFS and missed for PageRank at
the 8 physical cores. Other graphs: Orkut BFS 24.1x, PageRank 5.99x at 8 threads. Connected
components and SSSP on roadNet-CA do not beat the serial code even at 16 threads (cc 0.11x).
Not explained: why PageRank scales worse than BFS (the perf profile of the SIMD run shows
PageRank is limited by cache misses, about 20% of references, which is consistent with a
memory bound loop but was not measured at 8 threads).

## H3: rejected

Edge balanced advance was **not** faster on power law graphs: vertex mapped time over
edge balanced time at 16 threads is 0.76 to 0.93 for BFS, SSSP and CC on web-Google,
LiveJournal and Orkut (edge balanced slower), and 0.99 to 1.05 for PageRank (a tie).
The measured max to mean work ratio does not improve either: BFS on LiveJournal 1.06 with
vertex mapping and 1.16 with edge balancing; only PageRank on LiveJournal improves (1.18 to
1.08). On roadNet-CA the two do not tie: BFS 0.69, SSSP 1.02, CC 1.35, PageRank 0.94.
Supported by a perf profile (LiveJournal CC): edge balanced executes 13% more instructions
and is 18% slower. Why the work ratio of the vertex mapped version is already near 1.0 on
these graphs was not investigated.

## H4: confirmed for social graphs, roadNet-CA is worse than predicted

Push time over automatic time for BFS (`h4.csv`, 16 threads): soc-LiveJournal1 3.19x,
com-orkut 4.96x (both above 2x; edges inspected fall from 234.4 M to 58.4 M on Orkut and from 67.7 M
to 57.0 M on LiveJournal, with 3 of 7 and 5 of 14 supersteps in pull mode). web-Google
1.12x (a web graph, not a social graph; it inspects more edges with switching). roadNet-CA
0.77x: automatic never switched to pull (0 of 727 supersteps) and inspected the same edges
(5.52 M) yet was 30% slower, so the target "little gain" holds only in the sense of no gain; the
cause of the extra time is not explained. Pure pull is bad on
roadNet-CA (0.05x).

## H5: rejected, and reversed for connected components

Bulk synchronous time over async time, 16 threads (`h5.csv`): roadNet-CA SSSP 0.46x and CC
0.55x, so async is **slower** there (it also does more work: SSSP 34.0 M to 49.5 M
activations). On social graphs CC is **much faster** with async: Orkut 2.94x, LiveJournal
3.62x, and the activations drop from 4.86 M to 29 thousand (LiveJournal) and from 3.07 M to
859 (Orkut): without barriers, labels spread in a few passes. SSSP is about equal on social
graphs (0.92x to 0.98x). BFS async is faster on roadNet-CA (2.41x), which was not
hypothesised. The activation counts explain the CC result; why async SSSP does more work on
roadNet-CA was not investigated.

## H6: rejected

PageRank, one thread, scalar over SIMD (`h6.csv`): web-Google 1.01x, roadNet-CA 0.97x,
LiveJournal 1.05x, Orkut 1.09x; the target was 1.5x to 2x. Explained by perf (LiveJournal):
the AVX2 gather version executes 17% fewer instructions but its IPC falls from 0.94 to
0.82, and about 20% of cache references miss in both, so the loop waits on irregular
loads and not on arithmetic. Trial evidence (one profiled run, whole process counters).

## H7: correctness confirmed, speed claims rejected

- **Correct on all partitions: confirmed.** 0 wrong answers in all 256 `h7.csv` rows (block,
  hash, degree, metis) and in the MPI unit tests.
- **Over 2x speedup on 4 ranks for PageRank: rejected, except roadNet-CA.** Speedup over one
  rank with block partitioning: web-Google 1.57x, soc-LiveJournal1 1.29x, com-orkut 1.58x; only
  roadNet-CA reaches 2.64x. METIS gets Orkut to 1.99x, just under the target. This is one
  machine with shared memory transport: the perf profile shows 72% of the time in
  communication at 8 ranks (LiveJournal).
- **Three computers (100 Mbps network): correct but slower.** All 64 runs on 2 or 3 computers
  gave the right answer and all were slower than one computer (PageRank on LiveJournal with
  METIS: 1.7 s on one, 14.3 s on two, 19.7 s on three). Communication takes 96% of the time.
- **Degree balanced beats block: rejected.** Degree was faster in only 22 of 48 pairs
  (graph, algorithm, 2/4/8 ranks), with differences mostly within 10% (extremes 0.81x
  and 1.15x). It does balance the load much better: at 8 ranks the load imbalance on
  LiveJournal falls from 3.26 (block) to 1.03 (degree) and on Orkut from 1.54 to 1.01, but
  the time does not follow.
- Extra, not hypothesised: METIS lowers the edge cut by 66% to 99% against block at 8 ranks
  and is the fastest scheme in 10 of 16 rows; hash is the worst almost everywhere.

## What these verdicts do not cover

A fast network, other CPUs; SSSP was not compared with GAP; the GAP
comparison (`results/i7-14700/gap`) shows our OpenMP backend is 1.5x to 3.3x slower than GAP
on BFS and PageRank, which is relevant when quoting the speedups above (they are speedups
of our own code over our own serial code).
