# Build and run in Docker (when the machine has no compiler)

```bash
docker build -t pga-build docker
docker run --rm -u $(id -u):$(id -g) -v $PWD:/w -w /w pga-build bash -c \
  'cmake -B build-docker -DPGA_WERROR=ON && cmake --build build-docker -j'
docker run --rm -u $(id -u):$(id -g) -v $PWD:/w -w /w pga-build bash scripts/setup_data.sh data build-docker
# measurements: restrict to the physical cores, e.g. 8 P-cores with 2 threads each
docker run -d --name run -u $(id -u):$(id -g) --cpuset-cpus=0-15 -e OMP_WAIT_POLICY=passive \
  -v $PWD:/w -w /w pga-build python3 scripts/run_experiments.py --suite all \
  --build build-docker --data data --out docs/results/<machine> --repeat 10
```

`lscpu` ignores the container CPU limit, so the runner reports the host's core count: correct
`machine.txt` by hand. Results of different machines go in different folders.

The same steps are available as Makefile targets: `make docker-image`, `make docker-build`,
`make docker-data`, `make docker-experiments CPUS=0-15 MACHINE=<name>`,
`make docker-perf CPUS=0-15` and `make docker-gap CPUS=0-15`. Run `make help` for details.
