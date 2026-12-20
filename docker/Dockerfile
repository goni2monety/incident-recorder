FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive

# Toolchain image: arm-none-eabi-gcc (Cortex-M3 target), newlib (printf/stdio),
# srecord (ELF -> HEX/BIN conversions), make, git, python3.
RUN apt-get update && apt-get install -y --no-install-recommends \
        make gcc-arm-none-eabi binutils-arm-none-eabi \
        libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib \
        python3 git ca-certificates srecord \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
