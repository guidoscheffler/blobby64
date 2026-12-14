// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
/*=============================================================================
Link shim for the upstream Blobby Volley 2 physics cross-check harness.

Upstream src/BlobbyDebug.h declares object-counting helpers used by its
ObjectCounter base class (PhysicWorld derives from it). The real
implementation pulls in <map>/<fstream>; for the harness a no-op shim is
enough. The upstream files themselves are compiled verbatim (verbatim copies
in tests/reference/upstream/, GPL-2.0-or-later, see CREDITS.md).
=============================================================================*/
#include "BlobbyDebug.h"

#include <string>
#include <typeinfo>

int count(const std::type_info& type) {
    (void)type;
    return 0;
}
int uncount(const std::type_info& type) {
    (void)type;
    return 0;
}
int count(const std::type_info& type, std::string tag, int num) {
    (void)type;
    (void)tag;
    (void)num;
    return 0;
}
int uncount(const std::type_info& type, std::string tag, int num) {
    (void)type;
    (void)tag;
    (void)num;
    return 0;
}