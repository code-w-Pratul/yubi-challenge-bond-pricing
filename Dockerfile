# YubiBond Engine: build, test and run the sample in a reproducible environment.
#   docker build -t yubibond .
#   docker run --rm yubibond
# The base image is pinned to a version tag (no "latest"). Package versions come from the
# Ubuntu 24.04 archive at build time. NOT BUILT OR RUN: Docker was not available where this
# project was developed, so whether those packages meet the project's needs (C++20 compiler,
# CMake >= 3.20) is unverified. Network access is needed at build time to fetch the pinned
# GoogleTest and nlohmann/json commits.
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build git ca-certificates \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . /src

# Build and test at image build time so a failing test fails the build.
RUN cmake --preset release && cmake --build --preset release && ctest --preset release

# Default command: the same one-command flow (a no-op rebuild, tests, then the sample).
CMD ["./run.sh"]
