#!/usr/bin/env python3
"""Assemble dist/LocaleMaster/ and build dist/LocaleMaster.lha.

Archive contents (drawer LocaleMaster/ plus its drawer icon and readme):
  LocaleMaster.info                Drawer icon for LocaleMaster/
  LocaleMaster.readme              Aminet readme
  LocaleMaster/
    Install-LocaleMaster(.info)    Commodore Installer script
    LocaleMaster.guide(.info)      AmigaGuide documentation
    LocaleMaster.readme(.info)     Readme
    Bin(.info)/                    68000, 68020/030, 68040, 68060 builds
    Icons(.info)/Normal/           LocaleMaster.info (program icon)
    Icons/Tools/                   the suite tools' icons for the cards
    Catalogs/                      LocaleMaster.cd + blank .ct

The tools themselves are not in the archive: LocaleMaster downloads them
from Aminet. Run build_localemaster.ps1 first.
"""

from __future__ import annotations

import os
import shutil
import sys
from typing import List, Tuple


ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN_DIR = os.path.join(ROOT_DIR, "bin")
ICONS_DIR = os.path.join(ROOT_DIR, "Icons")
DIST_ROOT = os.path.join(ROOT_DIR, "dist")
DIST_DRAWER = os.path.join(DIST_ROOT, "LocaleMaster")
LHA_NAME = "LocaleMaster.lha"        # no version in the name: see ReleaseCore/README.md
README_NAME = "LocaleMaster.readme"

BINARIES = ["LocaleMaster", "LocaleMaster_020", "LocaleMaster_040", "LocaleMaster_060"]
TOOL_ICONS = ["CatalogMaster", "FontMaster", "KeymapMaster", "VirtKey", "KeymapSwitch"]

# Archives are built by the shared ReleaseCore archiver (-lh5-, every member
# verified byte for byte): ../ReleaseCore/lharelease.py.
sys.path.insert(0, os.path.join(os.path.dirname(ROOT_DIR), "ReleaseCore"))
from lharelease import build_lha  # noqa: E402


def copy_clean_lf(src: str, dst: str) -> None:
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(src, "rb") as f:
        data = f.read().replace(b"\r\n", b"\n")
    with open(dst, "wb") as f:
        f.write(data)


def copy_required(src: str, dst: str) -> None:
    if not os.path.isfile(src) or os.path.getsize(src) == 0:
        raise FileNotFoundError(f"Missing or empty: {src}")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst)


def main() -> None:
    if os.path.exists(DIST_ROOT):
        shutil.rmtree(DIST_ROOT)
    os.makedirs(DIST_DRAWER)

    # Installer, documentation and their icons
    for txt in ("Install-LocaleMaster", "LocaleMaster.guide", "LocaleMaster.readme"):
        copy_clean_lf(os.path.join(ROOT_DIR, txt), os.path.join(DIST_DRAWER, txt))
    for ico in ("Install-LocaleMaster.info", "LocaleMaster.guide.info", "LocaleMaster.readme.info"):
        copy_required(os.path.join(ROOT_DIR, ico), os.path.join(DIST_DRAWER, ico))

    # Catalogs (the installer copies both)
    for cat in ("LocaleMaster.cd", "LocaleMaster_blank.ct"):
        copy_clean_lf(os.path.join(ROOT_DIR, "Catalogs", cat), os.path.join(DIST_DRAWER, "Catalogs", cat))

    # Bin/
    for b in BINARIES:
        copy_required(os.path.join(BIN_DIR, b), os.path.join(DIST_DRAWER, "Bin", b))

    # Icons/Normal (program icon) and Icons/Tools (card icons, from bin/, where
    # build_localemaster.ps1 collected them from the sibling projects)
    copy_required(os.path.join(ICONS_DIR, "Normal", "LocaleMaster.info"),
                  os.path.join(DIST_DRAWER, "Icons", "Normal", "LocaleMaster.info"))
    for t in TOOL_ICONS:
        copy_required(os.path.join(BIN_DIR, "Icons", "Tools", t + ".info"),
                      os.path.join(DIST_DRAWER, "Icons", "Tools", t + ".info"))

    # Drawer icons & top-level readme
    drawers = os.path.join(ICONS_DIR, "Drawers")
    copy_required(os.path.join(drawers, "LocaleMaster_Drawer.info"), os.path.join(DIST_ROOT, "LocaleMaster.info"))
    for sub in ("Bin", "Icons"):
        copy_required(os.path.join(drawers, f"{sub}.info"), os.path.join(DIST_DRAWER, f"{sub}.info"))
    copy_clean_lf(os.path.join(ROOT_DIR, "LocaleMaster.readme"), os.path.join(DIST_ROOT, README_NAME))

    # Build dist/LocaleMaster.lha
    items: List[Tuple[str, str]] = [
        ("LocaleMaster.info", os.path.join(DIST_ROOT, "LocaleMaster.info")),
        (README_NAME, os.path.join(DIST_ROOT, README_NAME)),
    ]
    for root, _dirs, files in os.walk(DIST_DRAWER):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            items.append((os.path.relpath(full, DIST_ROOT).replace("\\", "/"), full))
    items.sort(key=lambda pair: pair[0].lower())

    # The .lha lives only in dist/: never copy it to the project root.
    build_lha(items, os.path.join(DIST_ROOT, LHA_NAME))
    print(f"Release assembled in {DIST_DRAWER}: {len(items)} archive entries")


if __name__ == "__main__":
    main()
