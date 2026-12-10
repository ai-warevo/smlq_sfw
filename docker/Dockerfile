# syntax=docker/dockerfile:1.7@sha256:a57df69d0ea827fb7266491f2813635de6f17269be881f696fbfdf2d83dda33e
# Multi-stage: base (cacheable toolchains and Conan cache) and dev (interactive development).

# Pinned by index digest, not by the moving tag. To move to a newer point release:
#   docker pull ubuntu:26.04 && docker image inspect --format '{{index .RepoDigests 0}}' ubuntu:26.04
# The `# syntax` line above is pinned the same way (the same digest in every Dockerfile here); its bump:
#   docker buildx imagetools inspect docker/dockerfile:1.7
FROM ubuntu:26.04@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd AS base

ENV DEBIAN_FRONTEND=noninteractive \
    CC=gcc-15 \
    CXX=g++-15 \
    PATH=/root/.local/bin:${PATH}

WORKDIR /workspace/smlq_sfw

# Every toolchain the task loop in AGENTS.md names: gcc-15 (the coverage and sanitizer presets, the release binary)
# and clang-22 with libc++ (the gate's preset, `make format`, `make lint`). The clang packages are the CI image's
# (template_cpp/docker/Dockerfile.clang-22-libcxx), so the container lints with CI's clang-tidy. gperf: TDLib's
# configure stops without it and the Conan recipe leaves it to the host on Linux. `make docs`'s doxygen is the
# release tarball below, not apt's 1.15. The symlink: CMake 4.3+ synthesizes
# `import std` for every C++23 try_compile and expects libc++'s module sources two levels above the library it links,
# /lib/share/libc++ on Ubuntu — without them `make deps` fails building fmt from source (same link as the CI image).
RUN apt-get update && \
    apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        ccache \
        clang-22 \
        clang-format-22 \
        clang-tidy-22 \
        curl \
        g++-15 \
        gcc-15 \
        gcovr \
        git \
        gperf \
        libc++-22-dev \
        libc++abi-22-dev \
        libclang-rt-22-dev \
        libssl-dev \
        libxml2-dev \
        lld-22 \
        ninja-build \
        pkg-config \
        python3 \
        python3-pip \
        zlib1g-dev && \
    mkdir -p /lib/share && \
    ln -sfn /usr/lib/llvm-22/share/libc++ /lib/share/libc++ && \
    rm -rf /var/lib/apt/lists/*

# Conan is pinned to the release the repository builds with, not ranged: the lockfile and resolution semantics
# `make deps`, `make ci-lock-check` and `make local-lock` rely on are that release's, so a new Conan is a deliberate
# bump — edit the version here, rebuild the image, then `make test` proves the lock and the suite against it.
RUN python3 -m pip install --break-system-packages --no-cache-dir 'conan==2.35.0'

# CMakeLists.txt requires CMake 4.3 and the Ubuntu package is older, so, like the CI images
# (template_cpp/docker/Dockerfile.base), Kitware's release tarball, checked against its published SHA-256.
RUN curl -sSL -o /tmp/cmake.tar.gz \
        https://github.com/Kitware/CMake/releases/download/v4.5.0/cmake-4.5.0-linux-x86_64.tar.gz && \
    echo '81f0d5b0960fb6adc8197030ffc827fba937640d51e73e39e0e9e40d88c66f6f  /tmp/cmake.tar.gz' | sha256sum -c - && \
    tar -xzf /tmp/cmake.tar.gz -C /opt && rm /tmp/cmake.tar.gz && \
    ln -s /opt/cmake-4.5.0-linux-x86_64/bin/cmake /usr/local/bin/cmake && \
    ln -s /opt/cmake-4.5.0-linux-x86_64/bin/ctest /usr/local/bin/ctest && \
    ln -s /opt/cmake-4.5.0-linux-x86_64/bin/cpack /usr/local/bin/cpack

# Doxygen 1.18 from its release tarball: Ubuntu 26.04 packages 1.15, and `make docs` is verified against 1.18.
# Pinned by SHA-256 like CMake; only the binary is installed (the archive's other ~130 MB are the manual, the
# examples and three more tools). The binary carries its parser statically and links libz/libtinfo/libstdc++/libc.
RUN curl -sSL -o /tmp/doxygen.tar.gz \
        https://github.com/doxygen/doxygen/releases/download/Release_1_18_0/doxygen-1.18.0.linux.bin.tar.gz && \
    echo '14fa81bdc34171edb5f1f02b1d60e74802f0439b77fa44e592565d517d72df90  /tmp/doxygen.tar.gz' | sha256sum -c - && \
    tar -xzf /tmp/doxygen.tar.gz -C /tmp doxygen-1.18.0/bin/doxygen && \
    install -m 0755 /tmp/doxygen-1.18.0/bin/doxygen /usr/local/bin/doxygen && \
    rm -rf /tmp/doxygen.tar.gz /tmp/doxygen-1.18.0

# Copy only dependency metadata so source edits do not invalidate this layer. The Makefile includes mk/, and the
# `make ext-deps` below reads mk/build.mk.
COPY Makefile VERSION ./
COPY mk/ mk/
COPY scripts/ scripts/
COPY conan/ conan/

# TDLib is built Release under every preset (`tdlib/*:build_type=Release` in the Conan profiles), so one build per
# toolchain serves all of them; a preset's first `make deps` then finds the package in the cache.
RUN make ext-deps PRESET=gcc-15-release CONAN_PROFILE_PATH=conan/profiles/gcc-15 && \
    make ext-deps PRESET=clang-22-libcxx-release CONAN_PROFILE_PATH=conan/profiles/clang-22-libcxx && \
    rm -rf /root/.conan2/p/*/b /root/.conan2/p/*/s

# Development stage inherits the base.
FROM base AS dev

ENV CMAKE_BUILD_TYPE=Debug \
    PRESET=gcc-15-debug \
    CONAN_PROFILE_PATH=conan/profiles/gcc-15

CMD ["bash"]
