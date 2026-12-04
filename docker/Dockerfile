FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends g++ cmake make curl ca-certificates gzip tar python3 openmpi-bin libopenmpi-dev libgtest-dev libmetis-dev util-linux && rm -rf /var/lib/apt/lists/*
# Optional, for perf profiling (run the container with --cap-add=PERFMON --cap-add=SYS_ADMIN):
RUN apt-get update && apt-get install -y --no-install-recommends linux-tools-generic linux-tools-common && rm -rf /var/lib/apt/lists/*
