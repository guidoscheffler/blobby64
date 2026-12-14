// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once

// Pages of the Credits screen. They carry the notices that must stay with
// the ROM when it is copied without its release archive: authorship, the GPL
// announcement with the warranty disclaimer and the place to get the licence
// and source, and the Tiny3D copyright and permission notice. Keep them in
// step with CREDITS.md and licenses/. The built-in font covers ASCII only,
// hence "Beboek" for Max Bebök. '^' and '$' are text-engine escapes; do not
// use them here.
struct CreditsPage {
    const char* title;
    const char* body;
};

constexpr CreditsPage kCreditsPages[] = {
    {"BLOBBY 64",
     "A port of Blobby Volley 2 v1.1.1 to the Nintendo 64, by Guido Scheffler, 2026.\n"
     "\n"
     "BLOBBY VOLLEY 2 - blobbyvolley.de\n"
     "Programming: Jonathan Sieber, Daniel Knobe, Sven Rech, Erik Schultheis\n"
     "Graphics: Silvio Mummert\n"
     "Beach image: Richard Bertrand\n"
     "CPU scripts: Soeren D. Schulze, ngc92 and the Blobby Volley 2 developers\n"
     "Crazy Volley rules: chameleon\n"
     "Special thanks: Daniel Skoraszewsky"},
    {"LICENSE",
     "Copyright (C) 2006 Jonathan Sieber\n"
     "Copyright (C) 2006 Daniel Knobe\n"
     "Copyright (C) 2010 Soeren D. Schulze\n"
     "Copyright (C) 2026 Guido Scheffler\n"
     "\n"
     "This program is free software; you can redistribute it and/or modify it "
     "under the terms of the GNU General Public License as published by the "
     "Free Software Foundation; either version 2 of the License, or (at your "
     "option) any later version."},
    {"NO WARRANTY",
     "This program is distributed in the hope that it will be useful, but "
     "WITHOUT ANY WARRANTY; without even the implied warranty of "
     "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General "
     "Public License for more details.\n"
     "\n"
     "The license text and the complete source code are in the release archive "
     "and at\n"
     "github.com/guidoscheffler/blobby64\n"
     "The license is also at\n"
     "gnu.org/licenses/old-licenses/gpl-2.0.html"},
    {"THIRD-PARTY SOFTWARE",
     "Tiny3D - Copyright (c) 2023 Max Beboek. MIT License, on the next pages.\n"
     "Libdragon - by its contributors, public domain (Unlicense).\n"
     "FatFs - Copyright (C) ChaN, FatFs license.\n"
     "Font At01 - by GrafxKid, CC0.\n"
     "newlib - Red Hat, Inc. and others, BSD-style licenses.\n"
     "GCC runtime libraries - Free Software Foundation, GPL 3 or later with the "
     "GCC Runtime Library Exception.\n"
     "\n"
     "Unofficial homebrew. Not affiliated with, endorsed or licensed by Nintendo."},
    {"TINY3D LICENSE",
     "Copyright (c) 2023 Max Beboek\n"
     "Permission is hereby granted, free of charge, to any person obtaining a "
     "copy of this software and associated documentation files (the "
     "\"Software\"), to deal in the Software without restriction, including "
     "without limitation the rights to use, copy, modify, merge, publish, "
     "distribute, sublicense, and/or sell copies of the Software, and to "
     "permit persons to whom the Software is furnished to do so, subject to "
     "the following conditions:\n"
     "The above copyright notice and this permission notice shall be included "
     "in all copies or substantial portions of the Software."},
    {"TINY3D LICENSE",
     "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS "
     "OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF "
     "MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN "
     "NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, "
     "DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR "
     "OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE "
     "USE OR OTHER DEALINGS IN THE SOFTWARE."},
};
constexpr int kCreditsPageCount = sizeof(kCreditsPages) / sizeof(kCreditsPages[0]);
