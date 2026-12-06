# YubiBond Engine: build, test and run the sample in a reproducible Linux environment.
#
#   docker build -t yubibond .
#   docker run --rm yubibond                                   # tests + price data/sample_bonds.json
#   docker run --rm -v "$PWD/my:/data" yubibond ./run.sh /data/requests.json   # price your own file
#
# Pinning:
#   * base image: ubuntu:24.04 pinned by its multi-arch index digest (read from Docker Hub on 2026-12-06);
#   * C++ dependencies: fixed archives verified by SHA-256 in CMakeLists.txt (downloaded at build time);
#   * apt packages: NOT version-pinned. They come from the Ubuntu 24.04 archive at build time.
# VERIFICATION: Docker was not available where this was written. The image is built and run only by
# the GitHub Actions workflow (.github/workflows/ci.yml); see its result for evidence.
FROM ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
 && apt-get install -y --no-install-recommends build-essential cmake ninja-build ca-certificates \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . /src

# Build and test at image build time so a failing test fails the build.
RUN chmod +x run.sh \
 && cmake --preset release && cmake --build --preset release && ctest --preset release

# Default command: the same one-command flow (a no-op rebuild, tests, then the sample).
CMD ["./run.sh"]
