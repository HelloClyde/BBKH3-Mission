"""Rebuild the local native tree from fixed upstream revisions and H3 deltas."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
H2 = "418556f96775e5922ff024945502046b2ca88874"
GBA = "7decf8175db0256be25975954fcc144b3e0b3ada"


def fetch(folder, repo, commit, sparse=None):
    path = ROOT / "vendor" / folder
    def git(*args):
        return subprocess.check_output(["git", "-C", path, *args], text=True).strip()
    if not path.exists():
        subprocess.run(["git", "init", "-q", path], check=True)
        git("remote", "add", "origin", "https://github.com/HelloClyde/" + repo + ".git")
    if not (path / ".git").is_dir():
        raise SystemExit(f"Expected Git checkout at {path}")
    if subprocess.run(["git","-C",path,"cat-file","-e",commit],stderr=subprocess.DEVNULL).returncode:
        if sparse:
            git("sparse-checkout", "set", sparse)
        git("fetch", "--depth=1", "--filter=blob:none", "origin", commit)
        git("checkout", "--detach", commit)
    if git("rev-parse", "HEAD") != commit or git("status", "--porcelain", "--untracked-files=no"):
        raise SystemExit(f"Unexpected checkout at {path}")
    return path


if __name__ == "__main__":
    h2 = fetch("h2", "BBKH2-Mission", H2)
    fetch("gba", "BBKH3-GBA", GBA, "tests")
    if not (h2 / "native").exists():
        subprocess.run([sys.executable, "-B", "prepare.py", "--fetch"], cwd=h2, check=True)
    minimap = h2 / "data/minimap.bin"
    if hashlib.sha256(minimap.read_bytes()).hexdigest() != "1b44220bb5956da6a1fe388a1e6593c8f53172c910420024347e22ab53c05785":
        raise SystemExit("Unexpected minimap data")
    sources = json.loads((ROOT / "patches.json").read_text("utf8"))
    for name, (expected, edits) in sources.items():
        lines = (h2 / "native" / name).read_text("utf8").replace("0x81d","0x104").splitlines(True)
        for start, end, text in reversed(edits):
            lines[start:end] = [text]
        data = "".join(lines).encode()
        dest = ROOT / "native" / name
        if hashlib.sha256(data).hexdigest() != expected:
            raise SystemExit(f"Unexpected source for {name}")
        if dest.exists() and dest.read_bytes() != data:
            raise SystemExit(f"Preserve edits to {dest} before regenerating")
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (ROOT / "data").mkdir(exist_ok=True)
    shutil.copyfile(minimap, ROOT / "data/minimap.bin")
    print(f"Verified {len(sources)} H3 sources")
