#!/usr/bin/env python3
"""Regenerate data/deskbot_patch.json from the live repo.

The bundle is what Deskbot Studio serves in the "Fisiere"/"Audit" views and
exports as ZIP/JSON, so it must always mirror the current tree. Metadata that
lives outside the repo files (status, summary, apply/flash steps) is kept in
data/patch_meta.json.

Usage:
  python3 tools/build_patch.py           # rewrite data/deskbot_patch.json
  python3 tools/build_patch.py --check   # fail (CI) if the file is stale
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "data" / "deskbot_patch.json"
META = ROOT / "data" / "patch_meta.json"

# Repo files copied verbatim under their exact repo-relative path in the bundle.
# Bundle paths MUST exist on disk: extracting over a clone updates files in place
# instead of creating a forbidden `deskbot/` duplicate tree that CI rejects.
ROOT_FILES = [
    ".github/workflows/firmware.yml",
    "LICENSE",
    "README.md",
    "create-zip.sh",
]
TREES = [
    ("firmware/idf/", "firmware/idf/"),
    ("docs/", "docs/"),          # PWA-ul de telecomandă (GitHub Pages, text only)
]
EXCLUDE_DIRS = {"build", "__pycache__", ".git", "dist", "node_modules"}
# Binary artifacts and images are not embedded as text in the JSON bundle.
EXCLUDE_SUFFIX = {".o", ".a", ".elf", ".map", ".bin", ".png", ".jpg", ".jpeg"}


def collect() -> dict:
    files: dict = {}
    for rel in ROOT_FILES:
        p = ROOT / rel
        if p.is_file():
            files[rel] = p.read_bytes().decode("utf-8")
    for src_prefix, dst_prefix in TREES:
        assert src_prefix == dst_prefix, "bundle paths must mirror real repo paths"
        base = ROOT / src_prefix
        for p in sorted(base.rglob("*")):
            if not p.is_file():
                continue
            parts = p.relative_to(ROOT).parts
            if any(part in EXCLUDE_DIRS for part in parts):
                continue
            if p.suffix in EXCLUDE_SUFFIX:
                continue
            rel = p.relative_to(ROOT).as_posix()
            dst = dst_prefix + rel[len(src_prefix):]
            assert not dst.startswith("deskbot/") and not dst.startswith("phone/")
            files[dst] = p.read_bytes().decode("utf-8")
    return files


def build() -> dict:
    meta = json.loads(META.read_bytes().decode("utf-8"))
    return {
        "status": meta["status"],
        "licenta": meta["licenta"],
        "rezumat_ro": meta["rezumat_ro"],
        "pasi_aplicare": meta["pasi_aplicare"],
        "cum_compilezi_si_flashezi": meta["cum_compilezi_si_flashezi"],
        "files": collect(),
    }


def main() -> int:
    data = build()
    text = (json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
    if "--check" in sys.argv:
        current = OUT.read_bytes() if OUT.exists() else b""
        if current != text:
            print(
                "FAIL: data/deskbot_patch.json is stale; "
                "run: python3 tools/build_patch.py",
                file=sys.stderr,
            )
            return 1
        print(f"OK: bundle matches the repo ({len(data['files'])} files)")
        return 0
    OUT.write_bytes(text)
    print(f"Wrote data/deskbot_patch.json ({len(data['files'])} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
