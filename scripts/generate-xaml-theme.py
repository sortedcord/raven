#!/usr/bin/env python3
"""Writes native/upstream/winui/themeresources.xaml: the theme resources of raven-xaml, selected from WinUI (microsoft-ui-xaml, MIT).

The source is a ResourceDictionary of the Windows Runtime's theme resources that WinUI keeps as test data for its XBF tools
(dxaml/test/resources/res/native/tools/XbfResourceDictionaryTest.v2.1.xaml), at a pinned revision whose SHA-256 is checked. Its
ResourceDictionary.ThemeDictionaries (Default, HighContrast and Light) are kept line for line, with their copyright and licence notice;
its styles and templates are left out, as are the entries the test adds that are not theme resources (dur0 to dur4, rb0 to rb4 and
kt0 to kt2). native/upstream/winui/provenance.json records the source, the selection and the hash of what is written.

With --check, the committed file is compared with what the pinned source gives instead of being written."""
import argparse
import hashlib
import json
import re
import sys
import urllib.request
from pathlib import Path

REVISION = "8463f45162149de0ec3ad7df752596893fe3e13e"
PATH = "dxaml/test/resources/res/native/tools/XbfResourceDictionaryTest.v2.1.xaml"
SOURCE = f"https://raw.githubusercontent.com/microsoft/microsoft-ui-xaml/{REVISION}/{PATH}"
DIGEST = "b245eae7fe1b602e0021ee5f4cc7b34eddd08d849dc358cfbe4c7cc082ac8314"
TEST_ENTRY = re.compile(r"""^\s*<(Duration|RepeatBehavior|KeyTime) x:Key='(dur|rb|kt)\d'>.*$""")
ROOT = Path(__file__).resolve().parent.parent
FOLDER = ROOT / "native/upstream/winui"
TARGET = FOLDER / "themeresources.xaml"
PROVENANCE = FOLDER / "provenance.json"


def select(text):
    lines = text.lstrip("\ufeff").splitlines()
    start = next(i for i, line in enumerate(lines) if line.strip() == "<ResourceDictionary.ThemeDictionaries>")
    end = next(i for i, line in enumerate(lines) if line.strip() == "</ResourceDictionary.ThemeDictionaries>")
    root = next(line for line in lines if line.startswith("<ResourceDictionary "))
    kept = [line for line in lines[start:end + 1] if not TEST_ENTRY.match(line)]
    if len(kept) != end + 1 - start - 13:
        raise RuntimeError("the test entries of the source changed")
    return "\n".join(lines[:3] + [root] + kept + ["</ResourceDictionary>", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", type=Path, help="a copy of the pinned source file, instead of downloading it")
    parser.add_argument("--check", action="store_true", help="compare with the committed file instead of writing it")
    args = parser.parse_args()
    data = args.source.read_bytes() if args.source else urllib.request.urlopen(SOURCE).read()
    if hashlib.sha256(data).hexdigest() != DIGEST:
        raise RuntimeError("WinUI source checksum differs")
    selected = select(data.decode("utf-8"))
    provenance = json.dumps({"source_url": SOURCE, "revision": REVISION, "source_sha256": DIGEST, "license": "MIT",
                             "license_url": f"https://raw.githubusercontent.com/microsoft/microsoft-ui-xaml/{REVISION}/LICENSE",
                             "selection": "ResourceDictionary.ThemeDictionaries (Default, HighContrast, Light), without the test's own "
                                          "entries dur0-dur4, rb0-rb4 and kt0-kt2; written by scripts/generate-xaml-theme.py",
                             "selected_sha256": hashlib.sha256(selected.encode()).hexdigest()}, indent=2) + "\n"
    if args.check:
        if TARGET.read_text() != selected or PROVENANCE.read_text() != provenance:
            sys.exit(f"{TARGET} differs from what WinUI {REVISION} gives")
        return
    FOLDER.mkdir(parents=True, exist_ok=True)
    TARGET.write_text(selected)
    PROVENANCE.write_text(provenance)


if __name__ == "__main__":
    main()
