FROM mcr.microsoft.com/devcontainers/base:bookworm

# build-essential/clang/gdb: native Linux build and debugging
# libgtk-3-dev/pkg-config:   the Linux launcher GUI
# mingw-w64:                 cross-compiling OpenTyria.exe for Windows
#
# sqlite and the former Python tools are compiled into OpenTyria itself.
RUN apt-get update \
    && export DEBIAN_FRONTEND=noninteractive \
    && apt-get install -y --no-install-recommends \
        build-essential \
        clang \
        gdb \
        libgtk-3-dev \
        make \
        mingw-w64 \
        pkg-config \
    && update-alternatives --set x86_64-w64-mingw32-gcc /usr/bin/x86_64-w64-mingw32-gcc-posix \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/*
