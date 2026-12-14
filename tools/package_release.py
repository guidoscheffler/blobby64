# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
"""Assemble the redistributable Blobby 64 archive (./dev package).

Runs inside the builder container after a fresh ROM build. The archive holds
the ROM together with everything the licences ask to travel with a binary:
the GPL text, the credits, the third-party licence texts and the complete
corresponding source (this project plus the pinned Libdragon and Tiny3D
sources the ROM is linked from).
"""
import argparse
import hashlib
import io
import re
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path("/work")
LIBDRAGON = Path("/opt/upstream/libdragon")
TINY3D = Path("/opt/upstream/tiny3d")
VERSIONS = Path("/opt/upstream/builder-versions.txt")
REPO_URL = "https://github.com/guidoscheffler/blobby64"

# Repository copy -> the file it must match in the SDK the ROM was linked from.
LICENSE_SOURCES = {
    "licenses/Tiny3D-LICENSE.txt": TINY3D / "LICENSE",
    "licenses/libdragon-LICENSE.md": LIBDRAGON / "LICENSE.md",
    "licenses/FatFs-License.md": LIBDRAGON / "src/fatfs/License.md",
}
# Example projects, SDK tests and the website are not part of the ROM.
LIBDRAGON_EXCLUDES = [":(exclude)examples", ":(exclude)tests", ":(exclude)website"]
TINY3D_EXCLUDES = [":(exclude)examples", ":(exclude)docs"]


def fail(message):
    sys.exit(f"package: {message}")


def git(repo, *args):
    result = subprocess.run(["git", "-c", "safe.directory=*", "-C", str(repo), *args],
                            capture_output=True)
    if result.returncode != 0:
        fail(f"git {' '.join(args)} failed in {repo}: {result.stderr.decode().strip()}")
    return result.stdout


def project_files():
    """Tracked and new files of the working tree, without ignored build output."""
    names = git(ROOT, "ls-files", "-co", "--exclude-standard", "-z").decode().split("\0")
    return sorted(name for name in names if name and (ROOT / name).is_file())


def project_source(version):
    """The working tree the ROM was built from, as .tar.gz bytes."""
    prefix = f"blobby64-{version}-source"
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:gz") as tar:
        for name in project_files():
            tar.add(ROOT / name, arcname=f"{prefix}/{name}", recursive=False)
    return buffer.getvalue()


def sdk_source(repo, name, expected_sha, excludes):
    """A pinned SDK checkout as .tar.gz bytes; refuses a modified checkout."""
    sha = git(repo, "rev-parse", "HEAD").decode().strip()
    if sha != expected_sha:
        fail(f"{name} checkout {sha} does not match the image record {expected_sha}")
    if git(repo, "status", "--porcelain", "--untracked-files=no").strip():
        fail(f"{name} checkout has local changes; its source would not match the ROM")
    prefix = f"{name}-{sha[:12]}"
    data = git(repo, "archive", "--format=tar.gz", f"--prefix={prefix}/", "HEAD", "--", ".", *excludes)
    return prefix, sha, data


def rom_header(rom):
    """Validate the big-endian N64 header and return the ROM title."""
    data = rom.read_bytes()
    if len(data) < 0x10000 or len(data) % 4 or data[:4] != bytes([0x80, 0x37, 0x12, 0x40]):
        fail(f"{rom} is not a big-endian N64 ROM of the expected size")
    title = data[0x20:0x34].decode("ascii", "replace").strip("\0 ")
    if title != "Blobby 64":
        fail(f"unexpected ROM title {title!r}")
    return title, data


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("version")
    version = parser.parse_args().version
    if not re.fullmatch(r"\d{8}\.\d{4}", version):
        fail(f"version {version!r} is not YYYYMMDD.HHMM")

    stamp = (ROOT / "build/n64/build_version.gen.h").read_text()
    if f'"{version}"' not in stamp:
        fail(f"the built ROM carries {stamp.strip()!r}, not version {version}")
    title, rom = rom_header(ROOT / "build/blobby64.z64")
    if version.encode() not in rom:
        fail("the ROM image does not contain the version stamp")

    for repo_copy, sdk_file in LICENSE_SOURCES.items():
        if (ROOT / repo_copy).read_bytes() != sdk_file.read_bytes():
            fail(f"{repo_copy} differs from {sdk_file}; update the copy and CREDITS.md")

    pins = dict(line.split("=", 1) for line in VERSIONS.read_text().split())
    libdragon_name, libdragon_sha, libdragon_tar = sdk_source(
        LIBDRAGON, "libdragon", pins["LIBDRAGON_REF"], LIBDRAGON_EXCLUDES)
    tiny3d_name, tiny3d_sha, tiny3d_tar = sdk_source(
        TINY3D, "tiny3d", pins["TINY3D_REF"], TINY3D_EXCLUDES)

    commit = git(ROOT, "rev-parse", "HEAD").decode().strip()
    dirty = bool(git(ROOT, "status", "--porcelain").strip())
    state = (f"commit {commit} plus uncommitted changes (the included source is the exact build tree)"
             if dirty else f"commit {commit}")
    gcc = subprocess.run(["mips64-elf-gcc", "--version"], capture_output=True,
                         text=True, check=True).stdout.splitlines()[0]

    # Source releases of the compiler runtime linked into the ROM.
    script = (LIBDRAGON / "tools/build-toolchain.sh").read_text()
    tc = {}
    for name in ("BINUTILS_V", "GCC_V", "NEWLIB_V"):
        match = re.search(rf"^{name}=([0-9][0-9.]*)$", script, re.M)
        if not match:
            fail(f"{name} not found in Libdragon's tools/build-toolchain.sh")
        tc[name] = match.group(1)
    if tc["GCC_V"] not in gcc:
        fail(f"build-toolchain.sh names GCC {tc['GCC_V']}, the compiler is {gcc!r}")

    top = f"blobby64-{version}"
    readme = f"""Blobby 64 {version}
{'=' * (10 + len(version))}

A port of Blobby Volley 2 v1.1.1 to the Nintendo 64.
Blobby Volley 2 is by Jonathan Sieber, Daniel Knobe, Sven Rech, Erik
Schultheis, Silvio Mummert and Richard Bertrand (http://blobbyvolley.de,
https://github.com/danielknobe/blobbyvolley2). The Nintendo 64 port is by
Guido Scheffler ({REPO_URL}).

This is an unofficial homebrew program. It is not affiliated with, endorsed
or licensed by Nintendo. It contains no Nintendo code or data.

Contents
--------
blobby64.z64   The ROM (big-endian .z64, internal title "{title}").
               SHA-256 {hashlib.sha256(rom).hexdigest()}
LICENSE        GNU General Public License, version 2.
CREDITS.md     Authors, adapted upstream files and third-party software.
licenses/      Licence texts of the third-party software linked into the ROM.
source/        Complete corresponding source code, see below.

Licence
-------
Blobby 64 is free software; you can redistribute it and/or modify it under
the terms of the GNU General Public License as published by the Free Software
Foundation; either version 2 of the License, or (at your option) any later
version. It is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. See LICENSE for the details.

If you pass the ROM on, pass this whole archive on, or otherwise meet the
source code conditions of section 3 of the licence.

Source code
-----------
source/blobby64-{version}-source.tar.gz
    The Blobby 64 source tree this ROM was built from, including the build
    scripts and container definitions: {state}.
source/{libdragon_name}.tar.gz
    Libdragon, commit {libdragon_sha}
    (https://github.com/n64brew/libdragon), without its example projects,
    tests and website.
source/{tiny3d_name}.tar.gz
    Tiny3D, commit {tiny3d_sha}
    (https://github.com/HailToDodongo/tiny3d), without its example projects
    and documentation.

To rebuild: unpack the Blobby 64 source, install Docker with Compose v2 and
run "./dev setup" and "./dev build". compose.yaml pins the commits above
(see docs/toolchain-lock.txt).

The ROM also contains the compiler's runtime libraries (libgcc, libstdc++,
newlib) from the Libdragon toolchain "{gcc}",
release {pins['TOOLCHAIN_TAG']}, package SHA-256
{pins['TOOLCHAIN_SHA256']} ({pins['ARCH']}).
tools/build-toolchain.sh in the Libdragon source builds that toolchain from
these release sources:
    https://ftp.gnu.org/gnu/gcc/gcc-{tc['GCC_V']}/gcc-{tc['GCC_V']}.tar.gz
        (libgcc, libstdc++)
    https://sourceware.org/pub/newlib/newlib-{tc['NEWLIB_V']}.tar.gz
        (libc, libm)
    https://ftp.gnu.org/gnu/binutils/binutils-{tc['BINUTILS_V']}.tar.gz
        (assembler and linker, not part of the ROM)
"""

    files = {
        "blobby64.z64": rom,
        "README.txt": readme.encode(),
        "LICENSE": (ROOT / "LICENSE").read_bytes(),
        "CREDITS.md": (ROOT / "CREDITS.md").read_bytes(),
        f"source/blobby64-{version}-source.tar.gz": project_source(version),
        f"source/{libdragon_name}.tar.gz": libdragon_tar,
        f"source/{tiny3d_name}.tar.gz": tiny3d_tar,
    }
    for path in sorted((ROOT / "licenses").iterdir()):
        files[f"licenses/{path.name}"] = path.read_bytes()

    out_dir = ROOT / "build/package"
    out_dir.mkdir(parents=True, exist_ok=True)
    archive = out_dir / f"{top}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
        for name, data in files.items():
            bundle.writestr(f"{top}/{name}", data)
    with zipfile.ZipFile(archive) as bundle:
        if bundle.testzip() is not None:
            fail("archive failed its integrity check")
        for info in bundle.infolist():
            print(f"{info.file_size:>10}  {info.filename}")
    print(f"PACKAGE build/package/{archive.name} {archive.stat().st_size} bytes")


if __name__ == "__main__":
    main()
