"""Generate the calculator folder locally from a matching CE image. GPL-3.0-only."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
SRC = ROOT / "Source"
VM = SRC / ("vm.exe" if os.name == "nt" else "vm")
DESKTOP = "6a12c9f0e41c6059e784320a9599d7608d7b244d3bb886f73e7eaee301491e7b"
sys.path.insert(0, str(SRC))
import pack
import fastpack


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="Path to CE60_ARM_CHS.bin")
    parser.add_argument("-o", "--output", type=Path, default=ROOT / "CXCE02",
                        help="A new folder for the nine .tns files")
    args = parser.parse_args()
    dest = args.output.resolve()
    if dest.exists():
        parser.error(f"{dest} already exists. Choose a new folder with -o.")
    if not dest.parent.is_dir():
        parser.error(f"Missing parent directory: {dest.parent}")
    if not VM.is_file():
        parser.error(f"Missing {VM.name}. See README.md for build instructions.")
    if not args.image.is_file() or hashlib.sha256(args.image.read_bytes()).hexdigest() != pack.HASH:
        parser.error(f"Expected CE60_ARM_CHS.bin with SHA-256 {pack.HASH}")
    env = {k: v for k, v in os.environ.items() if not k.startswith("VM_")}

    def run(folder, *cmd):
        subprocess.run([str(VM), *cmd], check=True, cwd=folder, env=env,
                       stdout=subprocess.DEVNULL)

    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        tmp = Path(tmp)
        base, out = tmp / "base", tmp / "out"
        print("1/3  Booting the matching image locally...", flush=True)
        (tmp / "image.ram").write_bytes(pack.decode(args.image))
        run(tmp, "boot", "image.ram")
        print("2/3  Preparing the desktop...", flush=True)
        state = (tmp / "snapshot.raw").read_bytes()
        pack.pack(state[pack.META:], state[:pack.META], base, 1)
        del state
        run(base, "advance")
        desktop = base / "desktop.raw"
        if hashlib.sha256(desktop.read_bytes()).hexdigest() != DESKTOP:
            raise SystemExit("Unexpected desktop state. No files were installed.")
        print("3/3  Packing and checking all memory pages...", flush=True)
        fastpack.build(desktop, out, SRC / "hot.txt")
        shutil.copyfile(ROOT / "CXCE" / "WinCE.tns", out / "WinCE.tns")
        run(out, "verify")
        expected = {"State.tns", "WinCE.tns"} | {f"Data{i}.tns" for i in range(7)}
        if {p.name for p in out.iterdir()} != expected:
            raise SystemExit("Unexpected file set. No files were installed.")
        out.rename(dest)
    print(f"Verified. Transfer all 9 files together from {dest}")


if __name__ == "__main__":
    main()
