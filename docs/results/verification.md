# Verification

State as of 2 December 2026, repository at the commit named in the git log.

## Automated tests

86 tests: 81 unit tests (graph, readers, partitioning, every algorithm on every
backend, thread count, balance and direction option) and 5 MPI tests that run the
same checks on 1, 2, 3, 4 and 7 processes with all three partitioning schemes.

| Build | Result |
|---|---|
| Release, warnings as errors | All 86 passed |
| Undefined-behaviour checker | All 86 passed |
| AddressSanitizer and UBSan | The 81 non-MPI tests passed; MPI tests are skipped in this build (see decision 23) |
| GitHub Actions on Ubuntu 24.04 | Passed, normal and sanitizer jobs |

Asynchronous tests repeat each case five times, because the order of updates differs
between runs. ThreadSanitizer has not been run.

## What every test compares

BFS depths, shortest-path distances and component labels must equal the serial
baseline exactly. PageRank must be within an L1 distance of 1e-6 after 15 iterations.
Separate validators (not the baseline) check the properties of a correct answer, and
the validators themselves are tested against deliberately wrong answers.

## Check on a real graph

All four algorithms were run on web-Google on every backend (serial, mutex baseline,
OpenMP, SIMD, asynchronous, OpenMP with automatic direction switching, and MPI with
4 processes and each of the three partitioning schemes). Every run matched the serial
answer. This was a correctness check, not a measurement.

## Not yet verified

- Larger graphs (LiveJournal, Orkut) on every backend.
- Behaviour on more than one machine.
- Data races under ThreadSanitizer.
