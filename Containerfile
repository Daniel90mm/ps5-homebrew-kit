# The compilers, for the PS5's processor and its graphics chip. The build scripts mount the SDK; it is not in here.
#   podman build -t ps5-homebrew:clang-18 -f Containerfile .
FROM docker.io/library/ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends clang-18 lld-18 make && rm -rf /var/lib/apt/lists/* \
 && ln -s /usr/bin/clang-18 /usr/local/bin/clang && ln -s /usr/bin/clang++-18 /usr/local/bin/clang++ \
 && ln -s /usr/bin/ld.lld-18 /usr/local/bin/ld.lld
