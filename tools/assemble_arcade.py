"""Assemble a fresh development tree. Leave release data and recovery sources separate."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BASE = "5d5adbc7e6953990be3184e8614787d93940b713"
MATH = "0d821781da4ed0f20cad4e30e618afab45a08f0f"


def run(*args, cwd=None):
    subprocess.run(args, check=True, cwd=cwd)


def add_shader_headers(gpu, ios):
    folder = ROOT / "shaders"
    for path in sorted(folder.glob("*.spv")):
        stem = path.stem
        variants = {"vk": path}
        if ios:
            import tempfile
            with tempfile.TemporaryDirectory() as td:
                obj = Path(td) / "shader.air"
                lib = Path(td) / "shader.metallib"
                run("xcrun", "-sdk", "iphoneos", "metal", "-std=ios-metal2.3",
                    "-c", path.with_suffix(".metal"), "-o", obj)
                run("xcrun", "-sdk", "iphoneos", "metallib", obj, "-o", lib)
                write_shader(gpu, stem, "mtl", lib)
        write_shader(gpu, stem, "vk", path)


def write_shader(gpu, stem, mode, file):
    raw = file.read_bytes()
    assert raw[:4] == (b"MTLB" if mode == "mtl" else b"\x03\x02#\x07")
    output = gpu / (stem + "_" + mode + ".h")
    with output.open("w") as fp:
        fp.write("alignas(16) static const unsigned char " + stem + "_" + mode + "[] = {\n")
        for n in range(0, len(raw), 24):
            fp.write(",".join(map(str, raw[n:n+24])) + ",\n")
        fp.write("};\n")


def install(tree, ios):
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=tree, text=True).strip()
    if rev != BASE:
        raise ValueError(f"Expected {BASE}, got {rev}")
    if subprocess.check_output(["git", "status", "--porcelain", "--ignore-submodules=none"], cwd=tree):
        raise ValueError("Use a clean checkout to preserve local edits.")
    for folder, patch in [(".", "arcade"), ("thirdparty/plume", "plume"),
                          ("tools/XenosRecomp", "XenosRecomp")]:
        if (ROOT / "patches" / (patch + ".patch")).exists():
            run("git", "apply", "--check", ROOT / "patches" / (patch + ".patch"), cwd=tree/folder)
    for folder, patch in [(".", "arcade"), ("thirdparty/plume", "plume"),
                          ("tools/XenosRecomp", "XenosRecomp")]:
        if (ROOT / "patches" / (patch + ".patch")).exists():
            run("git", "apply", ROOT / "patches" / (patch + ".patch"), cwd=tree/folder)
    shutil.copytree(ROOT / "src", tree, dirs_exist_ok=True)
    for name in ("skipair.py", "route.py"):
        shutil.copy2(ROOT / "tools" / name, tree / "UnleashedRecompLib" / name)
    add_shader_headers(tree/"UnleashedRecomp/gpu", ios)
    if ios:
        dep = tree / "thirdparty/DirectXMath"
        run("git", "clone", "-q", "--depth", "1", "--branch", "oct2024",
            "https://github.com/microsoft/DirectXMath.git", dep)
        assert subprocess.check_output(["git","rev-parse","HEAD"], cwd=dep, text=True).strip() == MATH
        shutil.copy2(ROOT / "ios/sal.h", dep / "Inc/sal.h")
    print("Arcade source tree ready", tree)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout",type=Path)
    parser.add_argument("--ios",action="store_true")
    args=parser.parse_args()
    install(args.checkout.resolve(),args.ios)
