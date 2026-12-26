#!/usr/bin/env python3
"""Packs the AI patch archive after dmcr.exe has been built.

    python tools/make_patch_zip.py --version 1.42-ai1

The archive holds only what differs from the original 1.42 release:
dmcr.exe, the LLM bridge and the documentation. Players unpack the original
release and replace dmcr.exe (see docs/INSTALLATION.md).
"""

import argparse
import os
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

BRIDGE_FILES = ["cossacks_llm_bridge.py", "config.example.json", "selftest.py"]
DOC_FILES = ["INSTALLATION.md", "LLM-ANBINDUNG.md", "KI-VERBESSERUNGEN.md"]


def main():
    ap = argparse.ArgumentParser(description="Pack the Cossacks AI patch archive")
    ap.add_argument("--version", required=True, help="version label, e.g. 1.42-ai1")
    ap.add_argument("--exe", default=os.path.join(ROOT, "src", "Testing", "dmcr.exe"),
                    help="path to the built dmcr.exe (default: src/Testing/dmcr.exe)")
    ap.add_argument("--out", default=ROOT, help="folder for the archive (default: repository root)")
    args = ap.parse_args()

    if not os.path.isfile(args.exe):
        sys.exit("dmcr.exe not found at %s - build the Release configuration first" % args.exe)

    files = [(args.exe, "dmcr.exe")]
    files += [(os.path.join(ROOT, "tools", "llm_bridge", n), "llm_bridge/" + n) for n in BRIDGE_FILES]
    files += [(os.path.join(ROOT, "docs", n), "docs/" + n) for n in DOC_FILES]
    missing = [src for src, _ in files if not os.path.isfile(src)]
    if missing:
        sys.exit("missing file(s): " + ", ".join(missing))

    name = "Cossacks142-AI-Patch-%s.zip" % args.version
    path = os.path.join(args.out, name)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for src, arc in files:
            z.write(src, arc)
    print("%s (%d files, %d bytes)" % (path, len(files), os.path.getsize(path)))


if __name__ == "__main__":
    main()
