#!/usr/bin/env python3
"""Build a Linux guppy.deb with Guppy's own dpkg-deb implementation."""
import argparse
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile


def run(*args, cwd=None):
    """Run a required command and stop on errors."""
    print("+", " ".join(map(str, args)), flush=True)
    subprocess.run(args, cwd=cwd, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    options = parser.parse_args()
    if platform.system() != "Linux":
        parser.error("a Linux build environment is required")

    source = options.source.resolve()
    header = (source / "include" / "version.h").read_text()
    match = re.search(r'^#define\s+VERSION\s+"([^"]+)"', header, re.M)
    if match is None:
        raise RuntimeError("VERSION is missing from include/version.h")
    version = match.group(1)
    arch = subprocess.check_output(
        ["dpkg", "--print-architecture"], text=True).strip()
    destination = source / "dist"
    destination.mkdir(exist_ok=True)
    package = destination / f"guppy_{version}_{arch}.deb"

    with tempfile.TemporaryDirectory(prefix="guppy-deb-") as temporary:
        work = Path(temporary)
        checkout = work / "source"
        ignored = shutil.ignore_patterns(
            ".git", "build", "bin", "dist", "__pycache__", "*.log",
            "*.o", "*.a", "*.d", "*.exe")
        shutil.copytree(source, checkout, ignore=ignored)
        run("make", "-j2", cwd=checkout)

        binary = checkout / "bin" / "guppy"
        if not binary.is_file():
            raise RuntimeError("Linux executable not produced")

        staging = work / "staging"
        bindir = staging / "usr" / "bin"
        control_dir = staging / "DEBIAN"
        bindir.mkdir(parents=True)
        control_dir.mkdir()
        # Install the public development API and its static library.
        include_dir = staging / "usr" / "include" / "guppydisk"
        library_dir = staging / "usr" / "lib" / ("x86_64-linux-gnu" if arch == "amd64" else "aarch64-linux-gnu" if arch == "arm64" else arch + "-linux-gnu")
        include_dir.mkdir(parents=True)
        library_dir.mkdir(parents=True)
        shutil.copy2(checkout / "lib" / "vdisk" / "include" / "vdisk.h", include_dir / "vdisk.h")
        shutil.copy2(checkout / "lib" / "vdisk" / "libvdisk.a", library_dir / "libvdisk.a")
        # Preserve the original include spelling for existing consumers.
        compatibility_header = staging / "usr" / "include"
        shutil.copy2(include_dir / "vdisk.h", compatibility_header / "vdisk.h")
        shutil.copy2(binary, bindir / "guppy")
        os.chmod(bindir / "guppy", 0o755)
        control = (
            "Package: guppy\n"
            f"Version: {version}\n"
            "Section: utils\n"
            "Priority: optional\n"
            f"Architecture: {arch}\n"
            "Maintainer: Guppy Project <guppy@localhost>\n"
            "Description: Guppy disk image and filesystem utility\n"
            " Tools for disk images, partitions, filesystems and archives.\n"
            " Includes the vdisk development header and static library.\n"
        )
        (control_dir / "control").write_text(control)
        run(str(binary), "dpkg-deb", "--build",
            str(staging), str(package), "--xz", cwd=checkout)

    run("dpkg-deb", "--info", str(package))
    run("dpkg-deb", "--contents", str(package))
    print("Package ready:", package)


if __name__ == "__main__":
    main()
