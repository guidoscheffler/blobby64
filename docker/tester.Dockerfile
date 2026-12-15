# syntax=docker/dockerfile:1
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
FROM ubuntu:26.04
ARG ARES_REF=imgui
ARG BUILD_JOBS=8
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential ca-certificates git cmake ninja-build python3 pkg-config \
    && rm -rf /var/lib/apt/lists/*
COPY docker/checkout.sh /usr/local/bin/checkout-ref
RUN checkout-ref https://github.com/HailToDodongo/ares-64.git "$ARES_REF" /opt/upstream/ares-64
# Upstream bug fix (verified 2026-12-11, ares imgui branch b4ead63): nall::Path::user()
# dereferences getpwuid() without a null check, so ares-test segfaults at startup when
# run as a uid that has no /etc/passwd entry (e.g. `docker run --user 501` on macOS,
# where 501 is the host user but not a container user). Without this patch the tester
# container only works as root or as uid 1000. Replace the bare dereference with a
# null-safe fallback; "" is handled by the existing `if(!result) result = ".";` line.
RUN sed -i 's|string result = userinfo->pw_dir;|string result = userinfo ? userinfo->pw_dir : "";|' \
    /opt/upstream/ares-64/nall/nall/path.cpp \
    && grep -q 'userinfo ? userinfo->pw_dir' /opt/upstream/ares-64/nall/nall/path.cpp
WORKDIR /opt/upstream/ares-64
# ARES_BUILD_LOCAL=OFF drops -march=native, so the image does not depend on the
# CPU it was built on. GCC 15 also rejects -march=native on Apple Silicon
# ("no support for 'sme' without 'sve2'").
RUN cmake --preset linux-headless -DENABLE_CCACHE=OFF -DARES_BUILD_LOCAL=OFF \
    && cmake --build build_headless --target ares-test -j"$BUILD_JOBS" \
    && mkdir -p /opt/ares-test \
    && cp build_headless/test-runner/ares-test /opt/ares-test/ \
    && cp -r build_headless/test-runner/Firmware /opt/ares-test/Firmware \
    && ln -s /opt/ares-test/ares-test /usr/local/bin/ares-test \
    && printf 'ARES_REF=%s\n' "$(git rev-parse HEAD)" > /opt/upstream/tester-versions.txt
WORKDIR /work
