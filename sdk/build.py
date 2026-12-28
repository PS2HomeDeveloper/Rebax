import argparse
import concurrent.futures
import os
import subprocess
import sys
import tempfile

TARGETS = {
    "android-arm64-v8a": "aarch64-linux-android21",
    "android-armeabi-v7a": "armv7a-linux-androideabi21",
    "android-x86": "i686-linux-android21",
    "android-x86_64": "x86_64-linux-android21",
    "linux-arm64": "aarch64-linux-gnu",
    "linux-arm": "armv7-linux-gnueabihf",
    "linux-x86": "i686-linux-gnu",
    "linux-x86_64": "x86_64-linux-gnu",
    "windows-arm64": "aarch64-w64-mingw32",
    "windows-arm": "armv7-w64-mingw32",
    "windows-x86": "i686-w64-mingw32",
    "windows-x86_64": "x86_64-w64-mingw32",
    "macos-arm64": "arm64-apple-macos11",
    "macos-x86_64": "x86_64-apple-macos11",
    "ios-arm64": "arm64-apple-ios13.0",
    "ios-simulator-x86_64": "x86_64-apple-ios13.0-simulator",
}


def console_flags(target, root):
    standard = os.path.join(root, "standard")
    graphics = os.path.join(root, "graphics")
    if target == "ps1":
        return [
            "-ffreestanding", "-fno-builtin", "-nostdlib", "-fsigned-char", "-fno-strict-overflow",
            "-msoft-float", "-march=r3000", "-mtune=r3000", "-mabi=32", "-mno-mt", "-mno-llsc",
            "-G0", "-fno-pic", "-mno-abicalls", "-mno-gpopt", "-ffunction-sections", "-fdata-sections",
            "-O2", "-DPSN00BSDK=1", "-DNDEBUG=1", "-Wall",
            "-I" + os.path.join(standard, "include", "libpsn00b"),
            "-I" + os.path.join(graphics, "include", "libpsn00b"),
        ]
    return [
        "-D_EE", "-G0", "-O2", "-Wall",
        "-I" + os.path.join(standard, "ee", "include"),
        "-I" + os.path.join(standard, "common", "include"),
        "-I" + os.path.join(standard, "libc", "include"),
        "-I" + os.path.join(graphics, "include"),
    ]


def platform_flags(target, root, empty):
    standard = os.path.join(root, "standard")
    graphics = os.path.join(root, "graphics")
    family = target.split("-")[0]
    if family == "android":
        return ["--sysroot=" + standard, "-fPIC"]
    if family == "windows":
        return ["--sysroot=" + standard]
    if family == "linux":
        return ["-fPIE", "-nostdlibinc", "-isystem", os.path.join(standard, "include")]
    return [
        "-nostdlibinc", "-isysroot", empty,
        "-isystem", os.path.join(standard, "include"),
        "-F" + os.path.join(standard, "System", "Library", "Frameworks"),
        "-F" + os.path.join(graphics, "System", "Library", "Frameworks"),
    ]


def sources(rebax, kind):
    found = []
    for sub in (os.path.join("api", "src"), os.path.join("systems", "nodes", "src")):
        directory = os.path.join(rebax, sub)
        if not os.path.isdir(directory):
            continue
        for name in sorted(os.listdir(directory)):
            if name.endswith(".c"):
                found.append(os.path.join(directory, name))
    return found


def read_markers(source):
    node = None
    libs = []
    incs = []
    needs = []
    with open(source, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            for marker, target in (("@EXPORT_LIBS:", libs), ("@EXPORT_INCLUDES:", incs)):
                if marker in line:
                    value = line.split(marker, 1)[1].split("*/", 1)[0].strip()
                    if value:
                        target.append(value)
            for header, tag in (('#include "image_loader.h"', "image_loader"), ('#include "engine_context.h"', "engine_context")):
                if header in line and tag not in needs:
                    needs.append(tag)
            if "@EXPORT_UNITS:" in line:
                for value in line.split("@EXPORT_UNITS:", 1)[1].split("*/", 1)[0].split():
                    if value not in needs:
                        needs.append(value)
            if "@NODE" in line and "name=" in line and node is None:
                value = line.split("name=", 1)[1]
                node = value.split()[0].rstrip("*/").strip()
    return node, libs, incs, needs


def compile_one(clang, flags, source, output):
    command = [clang] + flags + ["-c", source, "-o", output]
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if result.stdout:
        print(result.stdout, end="")
    if result.returncode != 0:
        raise RuntimeError("compile failed: " + source)
    return output


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True)
    parser.add_argument("--target", required=True)
    parser.add_argument("--compiler", required=True)
    args = parser.parse_args()
    kind = args.target if args.target in ("ps1", "ps2") else "modern"
    if kind == "modern" and args.target not in TARGETS:
        sys.exit("unknown target: " + args.target)
    triple = TARGETS.get(args.target, args.target)
    root = os.path.abspath(args.root)
    rebax = os.path.join(root, "rebax")
    out = os.path.join(rebax, "obj")
    os.makedirs(out, exist_ok=True)
    include_flags = [
        "-I" + os.path.join(rebax, "include"),
        "-I" + os.path.join(rebax, "api", "include"),
        "-I" + os.path.join(rebax, "api", "src"),
        "-I" + os.path.join(rebax, "systems", "nodes", "src"),
    ]
    with tempfile.TemporaryDirectory() as empty:
        if kind == "modern":
            flags = [
                "--target=" + triple, "-std=c11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-DSDL_MAIN_HANDLED=1",
                "-Os", "-DNDEBUG", "-ffunction-sections", "-fdata-sections",
            ] + platform_flags(args.target, root, empty) + include_flags + [
                "-I" + os.path.join(root, "graphics", "include"),
                "-I" + os.path.join(root, "graphics", "include", "SDL2"),
            ]
        else:
            flags = console_flags(args.target, root) + include_flags
        names = []
        with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as pool:
            jobs = []
            for source in sources(rebax, kind):
                name = os.path.splitext(os.path.basename(source))[0] + ".o"
                names.append(name)
                jobs.append(pool.submit(compile_one, args.compiler, flags, source, os.path.join(out, name)))
            for job in jobs:
                job.result()
    with open(os.path.join(out, "manifest.txt"), "w", encoding="utf-8") as f:
        f.write("target=" + triple + "\n")
        for name in sorted(names):
            f.write("object=" + name + "\n")
    with open(os.path.join(out, "package.txt"), "w", encoding="utf-8") as f:
        for source in sources(rebax, kind):
            unit = os.path.splitext(os.path.basename(source))[0]
            node, libs, incs, needs = read_markers(source)
            if node:
                f.write("node|" + node + "|" + unit + "\n")
            for value in libs:
                f.write("libs|" + unit + "|" + value + "\n")
            for value in incs:
                f.write("incs|" + unit + "|" + value + "\n")
            for value in needs:
                f.write("needs|" + unit + "|" + value + "\n")
    for source in sources(rebax, kind):
        os.remove(source)
    print(len(names), "objects for", args.target)


if __name__ == "__main__":
    main()
