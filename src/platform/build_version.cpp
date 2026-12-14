// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
//
// The only translation unit that sees the generated stamp, so a new build
// time recompiles this file and relinks instead of rebuilding the game.
#include "platform/build_version.h"
#include "build_version.gen.h"

extern const char kBuildVersion[] = BLOBBY64_BUILD_VERSION;
