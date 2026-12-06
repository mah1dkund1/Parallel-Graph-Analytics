# Verification

State as of 7 December 2026.

## Automated tests

89 tests: 84 unit tests (graph, readers, partitioning, every algorithm on every
backend, thread count, balance and direction option) and 5 MPI tests that run the
same checks on 1, 2, 3, 4 and 7 processes with every partitioning scheme.

| Build | Result |
|---|---|
| Release, warnings as errors | All 89 passed |
| ThreadSanitizer (Clang 18, Archer), without MPI and METIS | All 81 passed, no data race reported |
| MPI tests on three computers, 3 ranks | Passed |
| Undefined behaviour checker | All 86 passed |
| AddressSanitizer and UBSan | The 81 other tests passed; MPI tests are skipped in this build (see decision 23) |
| GitHub Actions on Ubuntu 24.04 | Passed, normal and sanitizer jobs |

Asynchronous tests repeat each case five times, because the order of updates differs
between runs.

## What every test compares

BFS depths, shortest path distances and component labels must equal the serial
baseline exactly. PageRank must be within an L1 distance of 1e-6 after 15 iterations.
Separate validators (not the baseline) check the properties of a correct answer, and
the validators themselves are tested against deliberately wrong answers.

## Check on a real graph

All four algorithms were run on web-Google on every backend (serial, mutex baseline,
OpenMP, SIMD, asynchronous, OpenMP with automatic direction switching, and MPI with
4 processes and each of the three partitioning schemes). Every run matched the serial
answer. This was a correctness check, not a measurement.

## Measured runs

Every measured run is compared with the serial answer: 564 settings on the i7-14700, including
LiveJournal and Orkut, and 140 settings on the cluster. None was wrong.
