#!/usr/bin/env python3
"""Runs the experiments of the proposal and appends every result to CSV files.

One suite per hypothesis:

  h1  mutex frontier versus lock free frontier, scaling with threads
  h2  OpenMP strong scaling against the best serial code
  h3  vertex mapped versus edge balanced advance
  h4  push versus pull versus automatic direction switching
  h5  asynchronous versus bulk synchronous
  h6  SIMD versus scalar, on one core
  h7  MPI strong scaling and partitioning schemes
  weak  MPI weak scaling on Kronecker graphs
  cluster  MPI over several computers, one rank on each (needs --hostfile)
  onenode  the same ranks and threads as cluster, all on this computer

Results are written to <out>/<suite>.csv. Finished runs are skipped, so an
interrupted session can be started again with the same command. Only the Python
standard library is needed, so the script runs unchanged on a lab machine.

Examples:
  scripts/run_experiments.py --suite h3 --quick        # a few minutes, small graphs
  scripts/run_experiments.py --suite all --out results/laptop
  scripts/run_experiments.py --suite cluster,onenode --hostfile ~/pga-hosts --no-probe
"""
import argparse
import csv
import datetime
import json
import multiprocessing
import os
import platform
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALL_DATASETS = ["web-Google", "roadNet-CA", "soc-LiveJournal1", "com-orkut"]
QUICK_DATASETS = ["web-Google", "roadNet-CA"]
PAGERANK_ITERATIONS = 20  # fixed, so that every run does the same work
KEY_FIELDS = ["dataset", "algorithm", "backend", "threads", "ranks", "balance", "direction",
              "partition", "iterations"]


def cpu_counts():
    """Returns (logical, physical) CPU counts."""
    logical = os.cpu_count() or 1
    physical = logical
    try:
        out = subprocess.run(["lscpu", "-p=CORE,SOCKET"], capture_output=True, text=True,
                             check=True).stdout
        physical = len({line for line in out.splitlines() if not line.startswith("#")}) or logical
    except (OSError, subprocess.CalledProcessError):
        pass
    return logical, physical


def _spin(_):
    """A fixed amount of integer work. Its duration tells how much CPU this process gets."""
    start = time.perf_counter()
    total = 0
    for i in range(1_500_000):
        total += i * i % 7
    return time.perf_counter() - start


def probe(workers):
    """Time of the slowest of `workers` processes doing the same work in parallel, best of 3.

    Other programs on the machine (also on the Windows side of WSL) slow this down, so the
    ratio to the best time ever seen measures how busy the machine is.
    """
    best = None
    with multiprocessing.Pool(workers) as pool:
        for _ in range(3):
            slowest = max(pool.map(_spin, range(workers), chunksize=1))
            best = slowest if best is None else min(best, slowest)
    return best


class Runner:
    def __init__(self, args):
        self.args = args
        self.logical, self.physical = cpu_counts()
        self.run_bin = os.path.join(args.build, "pga_run")
        self.mpi_bin = os.path.join(args.build, "pga_mpi")
        self.gen_bin = os.path.join(args.build, "pga_gen")
        self.hosts = 0
        if args.hostfile:
            with open(args.hostfile) as f:
                self.hosts = sum(1 for line in f if line.strip() and not line.startswith("#"))
        self.failures = 0
        self.ran = 0
        self.skipped = 0
        self.busy = 0
        self.unstable = 0
        # Best probe time ever seen on this machine: the idle reference. It is kept in the
        # results folder, so a later run on a busy machine still compares with an idle one.
        self.baseline_path = os.path.join(args.out, "probe_baseline.json")
        try:
            with open(self.baseline_path) as f:
                self.baseline = json.load(f)["seconds"]
        except (OSError, ValueError, KeyError):
            self.baseline = None

    # --- bookkeeping ------------------------------------------------------------
    def dataset_path(self, name):
        return os.path.join(self.args.data, name + ".bin")

    def available(self, name):
        if os.path.exists(self.dataset_path(name)):
            return True
        if name.startswith("kron"):
            if self.args.dry_run:
                return True  # would be generated
            os.makedirs(self.args.data, exist_ok=True)
            print(f"generating {name}", flush=True)
            subprocess.run([self.gen_bin, name[4:], self.dataset_path(name)], check=True,
                           stdout=subprocess.DEVNULL)
            return True
        print(f"  missing dataset {name}: skipped", flush=True)
        return False

    def finished(self, csv_path):
        if not os.path.exists(csv_path):
            return set()
        with open(csv_path, newline="") as f:
            return {tuple(row[k] for k in KEY_FIELDS) for row in csv.DictReader(f)}

    # --- running ----------------------------------------------------------------
    def env(self, threads, ranks=1):
        env = dict(os.environ)
        # With several MPI ranks every rank would bind its first thread to the same
        # place (all ranks see the same place list), so they would share one core.
        # Ranks are left to the scheduler (mpirun --bind-to none).
        if self.args.pin and ranks == 1:
            env["OMP_PROC_BIND"] = "close"
            env["OMP_PLACES"] = "cores" if threads <= self.physical else "threads"
        return env

    def wait_until_quiet(self, workers, label):
        """Returns True when the machine is quiet enough to measure with `workers` CPUs."""
        if self.args.no_probe or self.args.dry_run:
            return True
        # Always probe with every CPU: even a one thread run suffers from other programs
        # using cores, caches and memory bandwidth, and one probe process would not notice.
        workers = self.logical
        deadline = time.time() + self.args.patience
        while True:
            seconds = probe(workers)
            if self.baseline is None or seconds < self.baseline:
                self.baseline = seconds
                with open(self.baseline_path, "w") as f:
                    json.dump({"seconds": seconds, "workers": workers,
                               "date": datetime.datetime.now().isoformat()}, f)
            best = self.baseline
            if seconds <= best * self.args.noise:
                return True
            if time.time() >= deadline:
                self.busy += 1
                with open(os.path.join(self.args.out, "busy.log"), "a") as f:
                    f.write(f"{datetime.datetime.now().isoformat()} skipped {label}: probe "
                            f"{seconds / best:.2f}x slower than the best seen{chr(10)}")
                print(f"  busy {label}: machine {seconds / best:.2f}x slower than idle, "
                      f"skipped (run again later)", flush=True)
                return False
            time.sleep(5)

    def job(self, suite, dataset, algorithm, backend, threads=1, ranks=1, balance="-",
            direction="-", partition="-"):
        """Runs one configuration unless it is already in the suite's CSV."""
        iterations = PAGERANK_ITERATIONS if algorithm == "pagerank" else 0
        out = os.path.join(self.args.out, suite + ".csv")
        key = (dataset, algorithm, backend, str(threads), str(ranks), balance, direction,
               partition, str(iterations))
        if key in self.done[suite]:
            self.skipped += 1
            return
        cluster = suite == "cluster"
        if cluster and ranks > self.hosts:
            print(f"  skip {key}: needs {ranks} computers, have {self.hosts}", flush=True)
            return
        if not cluster and ranks * threads > self.logical and not self.args.oversubscribe:
            print(f"  skip {key}: needs {ranks * threads} CPUs, have {self.logical}", flush=True)
            return
        if not self.available(dataset):
            return

        tmp = os.path.join(self.args.out, ".attempt.csv")
        common = [self.dataset_path(dataset), algorithm, "--dataset", dataset,
                  "--repeat", str(self.args.repeat), "--warmup", str(self.args.warmup),
                  "--threads", str(threads), "--csv", tmp]
        if iterations:
            common += ["--iterations", str(iterations)]
        if ranks > 1 or backend == "mpi":
            cmd = ["mpirun", "--bind-to", "none", "-n", str(ranks)]
            if cluster:
                # One rank per computer. Open MPI's hwloc hangs under WSL without the variable.
                cmd += ["--hostfile", self.args.hostfile, "--map-by", "node",
                        "-x", "OMP_WAIT_POLICY=passive", "-x", "HWLOC_COMPONENTS=-gl"]
            elif ranks * threads > self.logical:
                cmd.append("--oversubscribe")
            cmd += [self.mpi_bin] + common + ["--partition", partition]
        else:
            cmd = [self.run_bin] + common + ["--backend", backend]
            if balance != "-":
                cmd += ["--balance", balance]
            if direction != "-":
                cmd += ["--direction", direction]
        label = " ".join(str(k) for k in key)
        if not self.wait_until_quiet(ranks * threads, label):
            return
        if self.args.dry_run:
            print("  would run:", " ".join(cmd))
            return

        # A run counts when its repeats agree (the median is close to the fastest repeat),
        # which also shows that nothing disturbed it. Otherwise it is repeated; if no
        # attempt is stable, the fastest median is kept and listed in unstable.log.
        best = None  # (median, csv row text, header text)
        clean = False
        for attempt in range(1, self.args.attempts + 1):
            if os.path.exists(tmp):
                os.remove(tmp)
            start = time.time()
            try:
                result = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL,
                                        env=self.env(threads, ranks if (ranks > 1 or backend == "mpi") else 1), timeout=self.args.timeout)
                ok = result.returncode == 0
                detail = result.stdout[-300:] + result.stderr[-300:]
            except subprocess.TimeoutExpired:
                ok, detail = False, f"timed out after {self.args.timeout}s"
            self.ran += 1
            if not ok or not os.path.exists(tmp):
                print(f"  FAIL {label}  [{time.time() - start:.0f}s]", flush=True)
                self.failures += 1
                with open(os.path.join(self.args.out, "failures.log"), "a") as f:
                    f.write(f"{datetime.datetime.now().isoformat()} {' '.join(cmd)}{chr(10)}"
                            f"{detail}{chr(10)}{chr(10)}")
                return
            with open(tmp, newline="") as f:
                header, row = f.read().splitlines()[:2]
            fields = dict(zip(header.split(","), row.split(",")))
            low, median, high = (float(fields[k]) for k in ("min_ms", "median_ms", "max_ms"))
            stable = median <= self.args.spread * low and high <= 3 * median
            print(f"  {'ok  ' if stable else 'redo'} {label}  [{time.time() - start:.0f}s]"
                  f"{'' if stable else '  unstable (median/min %.2f)' % (median / low)}",
                  flush=True)
            if best is None or median < best[0]:
                best = (median, row, header)
            if stable:
                clean = True
                break
            if attempt < self.args.attempts and not self.wait_until_quiet(
                    ranks * threads, label + " (retry)"):
                break
        if os.path.exists(tmp):
            os.remove(tmp)
        if best is None:
            return
        fresh = not os.path.exists(out)
        with open(out, "a") as f:
            if fresh:
                f.write(best[2] + chr(10))
            f.write(best[1] + chr(10))
        if not clean:
            self.unstable += 1
            with open(os.path.join(self.args.out, "unstable.log"), "a") as f:
                f.write(f"{datetime.datetime.now().isoformat()} {suite} {label}: kept the "
                        f"best of {self.args.attempts} attempts{chr(10)}")

    # --- suites -----------------------------------------------------------------
    def datasets(self):
        if self.args.datasets:
            return self.args.datasets
        return QUICK_DATASETS if self.args.quick else ALL_DATASETS

    def thread_counts(self):
        counts = [t for t in self.args.threads if t <= self.logical or self.args.oversubscribe]
        return counts or [1]

    def top_threads(self):
        return max(self.thread_counts())

    def h1(self):  # the mutex frontier stops scaling, the lock-free one does not
        for d in self.datasets():
            for a in ("bfs", "sssp"):
                for t in self.thread_counts():
                    self.job("h1", d, a, "mutex", t)
                    self.job("h1", d, a, "omp", t, balance="edge", direction="push")

    def h2(self):  # speedup over the best serial code
        for d in self.datasets():
            for a in ("bfs", "sssp", "cc", "pagerank"):
                self.job("h2", d, a, "baseline")
                for t in self.thread_counts():
                    self.job("h2", d, a, "omp", t, balance="edge", direction="auto")

    def h3(self):  # vertex-mapped versus edge-balanced
        t = self.top_threads()
        for d in self.datasets():
            for a in ("bfs", "sssp", "cc", "pagerank"):
                for b in ("vertex", "edge"):
                    self.job("h3", d, a, "omp", t, balance=b, direction="push")

    def h4(self):  # direction optimisation
        t = self.top_threads()
        for d in self.datasets():
            for a in ("bfs", "sssp", "cc"):
                for direction in ("push", "pull", "auto"):
                    self.job("h4", d, a, "omp", t, balance="edge", direction=direction)

    def h5(self):  # asynchronous versus bulk synchronous
        t = self.top_threads()
        for d in self.datasets():
            for a in ("sssp", "cc", "bfs"):
                self.job("h5", d, a, "omp", t, balance="edge", direction="push")
                self.job("h5", d, a, "async", t)

    def h6(self):  # SIMD versus scalar on one core
        for d in self.datasets():
            self.job("h6", d, "pagerank", "omp", 1, balance="edge", direction="push")
            self.job("h6", d, "pagerank", "simd", 1, balance="edge", direction="push")

    def h7(self):  # MPI scaling and partitioning
        for d in self.datasets():
            for a in ("pagerank", "bfs", "sssp", "cc"):
                for p in self.args.partitions:
                    for r in self.args.ranks:
                        self.job("h7", d, a, "mpi", 1, r, partition=p)

    def weak(self):  # problem size grows with the number of ranks
        for r in self.args.ranks:
            scale = self.args.weak_base + r.bit_length() - 1
            for a in ("pagerank", "bfs"):
                for p in self.args.partitions:
                    self.job("weak", f"kron{scale}", a, "mpi", 1, r, partition=p)

    def distributed(self, suite, counts):
        # The split makes no difference with one rank. Small graphs come first, so that an
        # interrupted run still has complete results for them.
        for d in self.datasets():
            for a in ("pagerank", "bfs", "sssp", "cc"):
                for r in counts:
                    for p in self.args.partitions if r > 1 else ["block"]:
                        self.job(suite, d, a, "mpi", self.args.rank_threads, r, partition=p)

    def cluster(self):  # real network
        self.distributed("cluster", range(1, self.hosts + 1))

    def onenode(self):  # no network
        self.distributed("onenode", range(2, self.hosts + 1))

    def machine_info(self):
        def run(*cmd):
            try:
                return subprocess.run(cmd, capture_output=True, text=True).stdout.strip()
            except OSError:
                return "unavailable"
        model = next((line.split(":", 1)[1].strip() for line in
                      open("/proc/cpuinfo") if line.startswith("model name")), "unknown") \
            if os.path.exists("/proc/cpuinfo") else platform.processor()
        memory = next((line.split()[1] for line in open("/proc/meminfo")
                       if line.startswith("MemTotal")), "?") if os.path.exists("/proc/meminfo") else "?"
        lines = [f"date: {datetime.datetime.now().isoformat()}",
                 f"cpu: {model}", f"physical cores: {self.physical}",
                 f"logical cpus: {self.logical}", f"memory kB: {memory}",
                 f"os: {platform.platform()}",
                 f"compiler: {run('c++', '--version').splitlines()[0] if run('c++', '--version') else '?'}",
                 f"mpi: {(run('ompi_info', '--version').splitlines() or run('mpirun', '--version').splitlines() or ['?'])[0]}",
                 f"git commit: {run('git', '-C', ROOT, 'rev-parse', '--short', 'HEAD')}",
                 f"pinning: {'OMP_PROC_BIND=close, OMP_PLACES=cores (threads beyond the core count)' if self.args.pin else 'off'}",
                 f"repeat: {self.args.repeat}, warmup: {self.args.warmup}",
                 f"quiet-machine check: probe at most {self.args.noise}x its best time"
                 if not self.args.no_probe else "quiet-machine check: off"]
        with open(os.path.join(self.args.out, "machine.txt"), "w") as f:
            f.write("\n".join(lines) + "\n")


def main():
    suites = ["h1", "h2", "h3", "h4", "h5", "h6", "h7", "weak", "cluster", "onenode"]
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("--suite", default="all", help="h1..h7, weak, cluster, onenode, or all (default: h1..h7, weak)")
    ap.add_argument("--hostfile", help="Open MPI hostfile for the cluster suites, one line per computer")
    ap.add_argument("--rank-threads", type=int, default=4, help="threads per rank in the cluster suites")
    ap.add_argument("--build", default=os.path.join(ROOT, "build"), help="build directory")
    ap.add_argument("--data", default=os.path.join(ROOT, "data"), help="folder with .bin graphs")
    ap.add_argument("--out", default=os.path.join(ROOT, "results", "local"))
    ap.add_argument("--datasets", nargs="*", help="override the dataset list")
    ap.add_argument("--threads", nargs="*", type=int, default=[1, 2, 4, 8, 16])
    ap.add_argument("--ranks", nargs="*", type=int, default=[1, 2, 4, 8])
    ap.add_argument("--partitions", nargs="*", default=["block", "hash", "degree", "metis"])
    ap.add_argument("--weak-base", type=int, default=18, help="Kronecker scale for 1 rank")
    ap.add_argument("--repeat", type=int, default=10)
    ap.add_argument("--warmup", type=int, default=1)
    ap.add_argument("--timeout", type=int, default=1800, help="seconds per configuration")
    ap.add_argument("--quick", action="store_true", help="small graphs, 3 runs")
    ap.add_argument("--no-pin", dest="pin", action="store_false", help="do not pin threads")
    ap.add_argument("--oversubscribe", action="store_true",
                    help="allow more threads than CPUs (results are then not meaningful)")
    ap.add_argument("--noise", type=float, default=1.25,
                    help="run only while a probe is at most this many times its best time")
    ap.add_argument("--patience", type=int, default=180,
                    help="seconds to wait for a quiet machine before skipping a run")
    ap.add_argument("--attempts", type=int, default=3,
                    help="tries per configuration when a run is disturbed or unstable")
    ap.add_argument("--spread", type=float, default=1.5,
                    help="a run is stable if its median is at most this times its fastest repeat")
    ap.add_argument("--no-probe", action="store_true", help="measure even if the machine is busy")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    if args.quick:
        args.repeat, args.warmup = min(args.repeat, 3), 1
    for path in (args.build, args.data):
        if not os.path.isdir(path):
            sys.exit(f"error: {path} does not exist")
    for binary in ("pga_run", "pga_mpi", "pga_gen"):
        if not os.path.exists(os.path.join(args.build, binary)):
            sys.exit(f"error: {binary} is not built in {args.build}")
    chosen = suites[:-2] if args.suite == "all" else args.suite.split(",")
    unknown = [s for s in chosen if s not in suites]
    if unknown:
        sys.exit(f"error: unknown suite {unknown}; choose from {suites}")
    if not args.hostfile and {"cluster", "onenode"} & set(chosen):
        sys.exit("error: the cluster suites need --hostfile")
    os.makedirs(args.out, exist_ok=True)

    runner = Runner(args)
    runner.done = {s: runner.finished(os.path.join(args.out, s + ".csv")) for s in suites}
    runner.machine_info()
    print(f"{runner.physical} physical cores, {runner.logical} logical CPUs; "
          f"results in {args.out}", flush=True)
    if runner.baseline is None and not (args.no_probe or args.dry_run):
        # The best of many probes catches a quiet moment even if the machine is not idle.
        print("no idle reference yet: measuring it (best of 15 probes)", flush=True)
        runner.baseline = min(probe(runner.logical) for _ in range(15))
        with open(runner.baseline_path, "w") as f:
            json.dump({"seconds": runner.baseline, "workers": runner.logical,
                       "date": datetime.datetime.now().isoformat()}, f)
    start = time.time()
    for name in chosen:
        print(f"== suite {name}", flush=True)
        getattr(runner, name)()
    print(f"done in {time.time() - start:.0f}s: {runner.ran} run, {runner.skipped} already "
          f"finished, {runner.failures} failed, {runner.busy} skipped because the machine "
          f"was busy, {runner.unstable} unstable", flush=True)
    if runner.unstable:
        print(f"{runner.unstable} runs never settled: listed in "
              f"{os.path.join(args.out, 'unstable.log')}")
    if runner.busy:
        print(f"run the same command again to retry them; see {os.path.join(args.out, 'busy.log')}")
    if runner.failures:
        print(f"see {os.path.join(args.out, 'failures.log')}")
    return 1 if runner.failures else 0


if __name__ == "__main__":
    sys.exit(main())
