FROM ubuntu:26.04@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        cmake \
        gcc-arm-none-eabi \
        git \
        libnewlib-arm-none-eabi \
        libstdc++-arm-none-eabi-newlib \
        libusb-1.0-0-dev \
        ninja-build \
        pkg-config \
        python3 \
    && rm -rf /var/lib/apt/lists/*

ARG PICO_SDK_VERSION=2.3.1
ARG PICOTOOL_VERSION=2.3.1

RUN git clone --depth 1 --branch ${PICO_SDK_VERSION} --recurse-submodules --shallow-submodules \
        https://github.com/raspberrypi/pico-sdk.git /opt/pico-sdk

ENV PICO_SDK_PATH=/opt/pico-sdk

RUN git clone --depth 1 --branch ${PICOTOOL_VERSION} https://github.com/raspberrypi/picotool.git /tmp/picotool \
    && cmake -S /tmp/picotool -B /tmp/picotool/build -G Ninja -DPICOTOOL_NO_LIBUSB=0 \
    && cmake --build /tmp/picotool/build \
    && cmake --install /tmp/picotool/build \
    && rm -rf /tmp/picotool

ARG FREERTOS_COMMIT=4f7299d6ea746b27a9dd19e87af568e34bd65b15

RUN git init --quiet /opt/freertos-kernel \
    && git -C /opt/freertos-kernel fetch --depth 1 https://github.com/raspberrypi/FreeRTOS-Kernel.git ${FREERTOS_COMMIT} \
    && git -C /opt/freertos-kernel checkout --quiet FETCH_HEAD

ENV FREERTOS_KERNEL_PATH=/opt/freertos-kernel

RUN git config --system --add safe.directory '*'

WORKDIR /work
