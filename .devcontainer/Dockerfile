FROM mcr.microsoft.com/devcontainers/base:ubuntu

RUN apt-get update && export DEBIAN_FRONTEND=noninteractive \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        clang \
        clangd \
        clang-format \
        curl \
        file \
        g++ \
        g++-aarch64-linux-gnu \
        g++-arm-linux-gnueabihf \
        g++-i686-linux-gnu \
        g++-m68k-linux-gnu \
        g++-powerpc64le-linux-gnu \
        g++-riscv64-linux-gnu \
        g++-s390x-linux-gnu \
        gcc \
        gcc-aarch64-linux-gnu \
        gcc-arm-linux-gnueabihf \
        gcc-i686-linux-gnu \
        gcc-m68k-linux-gnu \
        gcc-powerpc64le-linux-gnu \
        gcc-riscv64-linux-gnu \
        gcc-s390x-linux-gnu \
        gdb-multiarch \
        lldb \
        lld \
        make \
        mingw-w64 \
        proot \
        qemu-user \
    && rm -rf /var/lib/apt/lists/*

# Provide x86_64-w64-mingw32-clang expected by Makefile's check-win-api target
RUN printf '#!/bin/sh\nexec clang --target=x86_64-w64-mingw32 "$@"\n' > /usr/local/bin/x86_64-w64-mingw32-clang \
    && chmod +x /usr/local/bin/x86_64-w64-mingw32-clang
