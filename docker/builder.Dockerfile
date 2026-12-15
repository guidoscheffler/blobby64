# syntax=docker/dockerfile:1
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
FROM ubuntu:26.04
ARG TARGETARCH
ARG BUILD_JOBS=8
ARG LIBDRAGON_REF=preview
ARG TINY3D_REF=main
ARG TOOLCHAIN_TAG=toolchain-continuous-prerelease
ARG TOOLCHAIN_SHA256=""
ENV DEBIAN_FRONTEND=noninteractive
ENV N64_INST=/opt/libdragon
ENV T3D_INST=/opt/upstream/tiny3d
ENV PATH="/opt/libdragon/bin:${PATH}"
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential ca-certificates curl git file python3 xz-utils xxd \
    pkg-config libpng-dev zlib1g-dev libmpc-dev libmpfr-dev libgmp-dev \
    libusb-1.0-0-dev libcurl4-openssl-dev && rm -rf /var/lib/apt/lists/*
# Official Debian toolchain artifacts, native arm64 or amd64. These checksums
# are from the upstream 2026-10-06 release. Override explicitly if upstream
# replaces the moving release tag; do not silently disable verification.
RUN set -eux; \
    case "$TARGETARCH" in \
      arm64) expected=eef4c87b9980e427fb46a99a0886e2bf38fe84fe84a3b8230985fedc89e391ef ;; \
      amd64) expected=6ef5e56e717d36610116202e97717de1a18066d9be58e19167bfcbf0dda0ff00 ;; \
      *) echo "Unsupported architecture: $TARGETARCH" >&2; exit 1 ;; \
    esac; \
    expected="${TOOLCHAIN_SHA256:-$expected}"; \
    curl -fL --retry 3 "https://github.com/n64brew/libdragon/releases/download/${TOOLCHAIN_TAG}/gcc-toolchain-mips64-${TARGETARCH}.deb" -o /tmp/n64-toolchain.deb; \
    echo "$expected  /tmp/n64-toolchain.deb" | sha256sum -c -; \
    dpkg -i /tmp/n64-toolchain.deb; \
    rm /tmp/n64-toolchain.deb; \
    mkdir -p /opt/upstream; \
    printf 'TOOLCHAIN_TAG=%s\nTOOLCHAIN_SHA256=%s\nARCH=%s\n' "$TOOLCHAIN_TAG" "$expected" "$TARGETARCH" > /opt/upstream/builder-versions.txt; \
    mips64-elf-gcc --version
COPY docker/checkout.sh /usr/local/bin/checkout-ref
RUN checkout-ref https://github.com/n64brew/libdragon.git "$LIBDRAGON_REF" /opt/upstream/libdragon \
    && cd /opt/upstream/libdragon \
    && JOBS="$BUILD_JOBS" bash ./build.sh --no-examples \
    && printf 'LIBDRAGON_REF=%s\n' "$(git rev-parse HEAD)" >> /opt/upstream/builder-versions.txt
# Use the local Tiny3D library via its t3d.mk. No Blender or model converter
# is needed for procedurally generated meshes. Add tools inside Docker if needed.
RUN checkout-ref https://github.com/HailToDodongo/tiny3d.git "$TINY3D_REF" "$T3D_INST" \
    && make -C "$T3D_INST" -j"$BUILD_JOBS" \
    && test -s "$T3D_INST/build/libt3d.a" \
    && printf 'TINY3D_REF=%s\n' "$(git -C "$T3D_INST" rev-parse HEAD)" >> /opt/upstream/builder-versions.txt
WORKDIR /work
