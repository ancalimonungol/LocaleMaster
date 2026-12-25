#!/usr/bin/env python3
"""Generate LocaleMaster's project and drawer icons.

Interim: the generic artwork (installer, guide, readme, drawer) and the
.info encoders come from FontMaster/tools/make_icons.py, imported from the
sibling project. LocaleMaster's own program icon (Icons/Normal/
LocaleMaster.info) is hand-made for now; its Normal / 4Color / 24Bit set
with new artwork is the next icon task in docs/PLAN.md.

Writes:
  Install-LocaleMaster.info        (Installer, APPNAME=LocaleMaster)
  LocaleMaster.guide.info          (MultiView)
  LocaleMaster.readme.info         (MultiView)
  Icons/Drawers/LocaleMaster_Drawer.info, Bin.info, Icons.info
"""

from __future__ import annotations

import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FM_TOOLS = os.path.join(os.path.dirname(ROOT), "FontMaster", "tools")
sys.path.insert(0, FM_TOOLS)

import make_icons as fm  # noqa: E402  (FontMaster's icon encoders and generic art)


def project_icon(kind_rgba, kind_4c, default_tool, tooltypes=None) -> bytes:
    return fm.make_glow_diskobject(
        kind_rgba(False), kind_rgba(True), kind_4c(False), kind_4c(True),
        do_type=4, stack_size=32768, default_tool=default_tool, tooltypes=tooltypes)


def main() -> None:
    targets = [
        (os.path.join(ROOT, "Install-LocaleMaster.info"),
         project_icon(fm.render_installer_rgba, fm.render_installer_4color, "Installer",
                      ["APPNAME=LocaleMaster", "MINUSER=AVERAGE", "DEFUSER=AVERAGE"])),
        (os.path.join(ROOT, "LocaleMaster.guide.info"),
         project_icon(lambda s: fm.render_doc_rgba("guide", s),
                      lambda s: fm.render_doc_4color("guide", s), "MultiView")),
        (os.path.join(ROOT, "LocaleMaster.readme.info"),
         project_icon(lambda s: fm.render_doc_rgba("readme", s),
                      lambda s: fm.render_doc_4color("readme", s), "MultiView")),
    ]
    for dname, tag in (("LocaleMaster_Drawer", "main"), ("Bin", "bin"), ("Icons", "icons")):
        targets.append((
            os.path.join(ROOT, "Icons", "Drawers", dname + ".info"),
            fm.make_glow_diskobject(
                fm.render_drawer_rgba(tag, False), fm.render_drawer_rgba(tag, True),
                fm.render_drawer_4color(tag, False), fm.render_drawer_4color(tag, True),
                do_type=2, stack_size=32768, has_drawer_data=True)))
    for path, data in targets:
        fm.write_bytes(path, data)
        fm.verify_and_decode_info(path)
        print("Generated %s: %d bytes" % (os.path.relpath(path, ROOT), len(data)))


if __name__ == "__main__":
    main()
