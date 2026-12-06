# Everything needed to build, test, measure, profile and compare, in one place.
#
#   make help                       list the targets
#   make build test                 build and run the 86+ tests
#   make data                       download and convert the datasets (about 750 MB)
#   make experiments CPUS=0-15 MACHINE=my-pc    all suites, results in docs/results/my-pc
#   make perf CPUS=0-15             rerun the perf profiles (needs perf and counter access)
#   make gap CPUS=0-15              run the GAP Benchmark Suite on the same graphs
#   make docker-image               build the toolchain image (when the machine has no compiler)
#   make docker-experiments CPUS=0-15, make docker-perf CPUS=0-15, ... same targets in Docker
#
# Variables (override on the command line):
#   BUILD    build directory                       (default build)
#   DATA     directory with the .bin graphs        (default data)
#   MACHINE  results go to docs/results/$(MACHINE) (default: host name)
#   CPUS     CPU list to restrict measurements to, e.g. 0-15 = 8 P-cores with 2 threads each
#            (taskset on the host, --cpuset-cpus in Docker). Leave empty for no restriction.
#   THREADS  thread counts for the OpenMP suites   (default 1 2 4 8 16)
#   REPEAT   measured repetitions per configuration (default 10; use 3 for a quick trial)
#
# Rules of the project: results of different machines go in different folders, and the
# runner's machine.txt must be corrected by hand when it is run restricted to some CPUs
# (see `make machine-note`). Keep ranks x threads at or below the number of CPUs used.

.RECIPEPREFIX = >
SHELL := /bin/bash

BUILD    ?= build
DATA     ?= data
MACHINE  ?= $(shell hostname)
CPUS     ?=
THREADS  ?= 1 2 4 8 16
REPEAT   ?= 10
OUT      ?= docs/results/$(MACHINE)
PERF_OUT ?= $(BUILD)/perf-out
GAP_DIR  ?= $(BUILD)/gap
GAP_REF  ?= 941462c
IMAGE    ?= pga-build
PHYSICAL ?= 8
LOGICAL  ?= 16

PIN := $(if $(CPUS),taskset -c $(CPUS),)
RUN := $(PIN) python3 scripts/run_experiments.py --build $(BUILD) --data $(DATA) --out $(OUT) \
       --threads $(THREADS) --repeat $(REPEAT)

# A container that runs a command in the repository, as the current user.
DOCKER_CPUS := $(if $(CPUS),--cpuset-cpus=$(CPUS),)
DRUN = docker run --rm -u $$(id -u):$$(id -g) $(DOCKER_CPUS) -e OMP_WAIT_POLICY=passive \
       -v $$PWD:/w -w /w $(IMAGE)

.PHONY: help build test data experiments h1 h2 h3 h4 h5 h6 h7 weak check cluster cluster-check machine-note \
        perf perf-show gap gap-fetch gap-build gap-data gap-run \
        docker-image docker-build docker-test docker-data docker-experiments docker-perf docker-gap \
        clean

help:
> @sed -n '1,/^\.RECIPEPREFIX/p' Makefile | grep '^#' | sed 's/^# \{0,1\}//'

# ---- build and test ----------------------------------------------------------------------
build:
> cmake -B $(BUILD) -DPGA_WERROR=ON
> cmake --build $(BUILD) -j

test: build
> OMP_WAIT_POLICY=passive ctest --test-dir $(BUILD) --output-on-failure < /dev/null \
>   | grep -vE '^ +Start|   Passed'

data:
> scripts/setup_data.sh $(DATA) $(BUILD)

# ---- experiments (one suite per hypothesis; finished rows are skipped on a rerun) -------
experiments: build
> $(RUN) --suite all

h1 h2 h3 h4 h5 h6 h7 weak: build
> $(RUN) --suite $@

# Several computers: see "Running on several computers" in README.md.
HOSTFILE ?= $(HOME)/pga-hosts
cluster-check:
> mpirun --hostfile $(HOSTFILE) --map-by node -n $$(grep -c . $(HOSTFILE)) -x HWLOC_COMPONENTS=-gl hostname

cluster: build
> $(RUN) --suite cluster,onenode --hostfile $(HOSTFILE) --no-probe

check:
> python3 scripts/check_results.py $(OUT)

# The runner reads the core count with lscpu, which ignores taskset and container limits.
machine-note:
> sed -i 's/^physical cores:.*/physical cores: $(PHYSICAL) (restricted to CPUs $(CPUS))/; s/^logical cpus:.*/logical cpus: $(LOGICAL) (restricted)/' $(OUT)/machine.txt

# ---- perf profiles (H6 SIMD, H3 edge balancing, MPI 1 vs 8 ranks) ------------------------
# Native: needs perf and counter access (sudo sysctl kernel.perf_event_paranoid=1, or root).
# Results: $(PERF_OUT). Compare with docs/results/i7-14700/perf.
perf: build
> $(PIN) scripts/perf/profile.sh $(BUILD) $(PERF_OUT) $(DATA)/soc-LiveJournal1.bin

# Prints the results of `make perf`; for the committed ones use
#   make perf-show PERF_OUT=docs/results/i7-14700/perf
perf-show:
> @for x in h6 h3 mpi top; do scripts/perf/show.sh $$x $(PERF_OUT) || exit 1; echo; done

# ---- GAP Benchmark Suite (unmodified) on the same graphs ---------------------------------
gap: gap-fetch gap-build gap-data gap-run

gap-fetch:
> test -d $(GAP_DIR)/gapbs || git clone --depth 1 https://github.com/sbeamer/gapbs.git $(GAP_DIR)/gapbs
> @echo "GAP commit used for the results in the repository: $(GAP_REF); this checkout: $$(git -C $(GAP_DIR)/gapbs log -1 --format=%h)"

gap-build:
> $(MAKE) -C $(GAP_DIR)/gapbs bfs pr cc

# Edge lists without comment lines, from the downloaded SNAP files.
gap-data:
> @for g in web-Google roadNet-CA soc-LiveJournal1 com-orkut; do \
>   test -s $(GAP_DIR)/$$g.el || gzip -dc $(DATA)/raw/$$g*.txt.gz | grep -v '^#' > $(GAP_DIR)/$$g.el; done

gap-run:
> $(PIN) scripts/gap_compare.sh $(GAP_DIR)/gapbs $(GAP_DIR) $(GAP_DIR)/out
> @echo "compare 'Average Time' in $(GAP_DIR)/out with the omp rows of $(OUT)/h2.csv"

# ---- the same inside Docker (no compiler needed on the host) -----------------------------
docker-image:
> docker build -t $(IMAGE) docker

docker-build:
> $(DRUN) make build BUILD=$(BUILD)

docker-test:
> $(DRUN) make test BUILD=$(BUILD)

docker-data:
> $(DRUN) make data BUILD=$(BUILD) DATA=$(DATA)

docker-experiments:
> $(DRUN) make experiments BUILD=$(BUILD) DATA=$(DATA) MACHINE=$(MACHINE) THREADS="$(THREADS)" REPEAT=$(REPEAT)

# perf needs the performance-monitoring capability, which only root gets in a container;
# the results are given back to the current user at the end.
docker-perf:
> docker run --rm $(DOCKER_CPUS) --cap-add=PERFMON --cap-add=SYS_ADMIN -v $$PWD:/w -w /w $(IMAGE) \
>   bash -c 'scripts/perf/profile.sh $(BUILD) $(PERF_OUT) $(DATA)/soc-LiveJournal1.bin; \
>            chown -R $$(stat -c %u:%g .) $(PERF_OUT)'

docker-gap:
> $(DRUN) make gap BUILD=$(BUILD) DATA=$(DATA) GAP_DIR=$(GAP_DIR)

clean:
> rm -rf $(BUILD)
