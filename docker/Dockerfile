# syntax=docker/dockerfile:1.7
# Multi-stage: base (cacheable toolchain) and dev (interactive development).

FROM ubuntu:26.04 AS base

ENV DEBIAN_FRONTEND=noninteractive \
    CC=gcc-15 \
    CXX=g++-15 \
    PATH=/root/.local/bin:${PATH}

WORKDIR /workspace/smlq_sfw

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        ccache \
        cmake \
        g++-15 \
        gcc-15 \
        git \
        libssl-dev \
        libxml2-dev \
        ninja-build \
        pkg-config \
        python3 \
        python3-pip \
        qrencode \
        zlib1g-dev && \
    python3 -m pip install --break-system-packages --no-cache-dir 'conan>=2,<3' && \
    rm -rf /var/lib/apt/lists/*

# Copy only dependency metadata so source edits do not invalidate this layer.
COPY Makefile VERSION ./
COPY conan/ conan/

RUN make ext-deps PRESET=gcc-15-release CONAN_PROFILE_PATH=conan/profiles/gcc-15 && \
    rm -rf /root/.conan2/p/*/b /root/.conan2/p/*/s

# Development stage inherits the base.
FROM base AS dev

ENV CMAKE_BUILD_TYPE=Debug \
    PRESET=gcc-15-debug \
    CONAN_PROFILE_PATH=conan/profiles/gcc-15

CMD ["bash"]
