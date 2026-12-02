# Results

Everything here comes from the code in this repository. Numbers are only added by
`scripts/run_experiments.py`, which writes one CSV file per suite and a `machine.txt`
that records the hardware, compiler, MPI version, git commit and settings.

| File | Contents | Status |
|---|---|---|
| [verification.md](verification.md) | Tests, CI, and the correctness checks run so far | Current |
| [datasets.md](datasets.md) | The graphs used and how they were converted | Current |
| [preliminary/](preliminary/README.md) | Small trial runs on one graph | **Trial only, not findings** |
| `h1.csv` to `h7.csv`, `weak.csv` | Final experiments | **Not run yet** |

## Layout for final results

```
docs/results/<machine-name>/
    machine.txt        hardware and software used
    h1.csv ... h7.csv  one file per hypothesis suite
    weak.csv           MPI weak scaling
    failures.log       only if a run failed
```

Columns of the CSV files: dataset, algorithm, backend, threads, ranks, balance,
direction, partition, iterations, runs, median/min/max time in ms, millions of
traversed edges per second, supersteps, pull supersteps, edges inspected, activations,
imbalance (busiest thread or rank over the average), advance time, communication time
and share, bytes sent, edge cut, partition imbalance, and `valid` (1 when every run
matched the serial answer).

Hypotheses that need hardware this project's laptop does not have (H2 on 8 physical
cores, multi-node MPI) go into a separate folder named after the lab machine.
