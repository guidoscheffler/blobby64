#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
set -eu
url=$1
ref=$2
dest=$3
mkdir -p "$dest"
git -C "$dest" init -q
git -C "$dest" remote add origin "$url"
git -C "$dest" fetch --depth 1 origin "$ref"
git -C "$dest" checkout --detach FETCH_HEAD
git -C "$dest" submodule update --init --recursive
