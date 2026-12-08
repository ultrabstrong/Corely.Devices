FROM ubuntu:26.04@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        clang \
        clang-format \
        clang-tidy \
        cmake \
        cppcheck \
        git \
        libclang-rt-dev \
        libmbedtls-dev \
        lld \
        llvm \
        ninja-build \
        python3 \
    && rm -rf /var/lib/apt/lists/*

RUN git config --system --add safe.directory '*'

WORKDIR /work
