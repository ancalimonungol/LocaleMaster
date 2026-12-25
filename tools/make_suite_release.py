#!/usr/bin/env python3
"""Build the single Aminet-ready all-in-one LocaleMaster_Suite.lha + .readme.

Bundles the complete AmigaOS 3.2/3.3 localisation & typography suite:
  - LocaleMaster    (suite launcher & Aminet updater, 68000/020/040/060)
  - CatalogMaster   (AI-assisted catalog editor & compiler, 68000/020/040/060 + CatComp + Languages)
  - FontMaster      (bitmap & outline font studio, 68000/020/040/060 + FPU builds)
  - KeymapMaster    (interactive keymap editor, 68000/020/040/060 + 35 keyboard layouts)
  - VirtKey Suite   (VirtKey, VKLayoutEditor, KeymapSwitch, ActivityLEDs + Developer SDK)
  - Shared Classes  (visualkeyboard.gadget 000/020/040/060, toolbar.gadget, flyout.class,
                     marquee.gadget, OS 3.3 ScreenGadgets, and SYS:Prefs/{Toolbar,Flyout,Marquee})

Outputs into LocaleMaster/dist/:
  LocaleMaster_Suite.lha
  LocaleMaster_Suite.readme
"""

from __future__ import annotations

import os
import shutil
import sys
from pathlib import Path
from typing import List, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
WS = ROOT_DIR.parent
MS_ROOT = WS / "magic-skinner-ag"
CM_ROOT = WS / "CatalogMaster"
FM_ROOT = WS / "FontMaster"
KM_ROOT = WS / "KeymapMaster"

sys.path.insert(0, str(WS / "ReleaseCore"))
sys.path.insert(0, str(MS_ROOT / "tools"))

from lharelease import build_lha  # noqa: E402
import package_linux as pl  # noqa: E402

DIST_ROOT = ROOT_DIR / "dist"
SUITE_NAME = "LocaleMaster_Suite"
SUITE_DIR = DIST_ROOT / SUITE_NAME


def copy_lf(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    data = src.read_bytes().replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    dst.write_bytes(data)


def copy_req(src: Path, dst: Path) -> None:
    if not src.is_file() or src.stat().st_size == 0:
        raise FileNotFoundError(f"Missing or empty required file: {src}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def make_suite_readme() -> str:
    return """Short:        Complete AmigaOS localisation suite (Catalog/Font/Keymap/VirtKey)
Author:       Orhun Kabakli <ancalimon@gmail.com>
Uploader:     ancalimon@gmail.com
Type:         util/misc
Version:      1.0
Architecture: m68k-amigaos >= 3.2
Requires:     AmigaOS 3.2+ ReAction, 68000+ (optional: AmiSSL, codesets.library, ttengine.library)
Distribution: Aminet

LocaleMaster Suite 1.0 brings together the entire AmigaOS 3.2/3.3 localisation,
typography, and keyboard-layout toolchain in one unified Aminet-ready archive
with a single Commodore Installer / MagicInstaller script.

Included Applications:
----------------------
1. LocaleMaster 1.0 (68000, 68020/030, 68040, 68060)
   Central ReAction launcher and Aminet update manager for the suite.

2. CatalogMaster 1.0 (68000, 68020/030, 68040, 68060 + CatComp + Languages/)
   Full-featured .cd/.ct/.catalog editor, compiler, and optional AI translation
   assistant with shipped terminology & prompt packs for 60+ languages, real
   toolbar.gadget with overflow & mouse-wheel flyout menus, and marquee.gadget.

3. FontMaster 1.0 (68000, 68020/030, 68040, 68060 + FPU variants)
   Amiga bitmap & outline font studio with FreeType 2 / TTEngine import,
   kerning & accent editors, glyph batch tools, real toolbar.gadget + flyout
   menus, and cross-platform export.

4. KeymapMaster 1.0 (68000, 68020/030, 68040, 68060 + 35 keyboard layouts)
   Interactive Amiga keymap editor with dead-key matrix, Windows .klc import,
   live test bench, real toolbar.gadget + flyout menus, and visualkeyboard.gadget.

5. VirtKey Suite 1.0 (68000, 68020/030, 68040, 68060 + Standalone & Lite)
   On-screen virtual keyboard commodity (VirtKey), interactive layout editor
   (VKLayoutEditor), lightweight keymap switcher (KeymapSwitch), drive/network
   activity monitor (ActivityLEDs), OS 3.3 ScreenGadgets, and Developer SDK.

6. Shared BOOPSI Classes & Prefs (installed once into SYS:Classes & SYS:Prefs)
   - Classes/Gadgets/visualkeyboard.gadget (68000, 020/030, 040, 060)
   - Classes/Gadgets/toolbar.gadget 1.0  + SYS:Prefs/Toolbar
   - Classes/flyout.class 1.0            + SYS:Prefs/Flyout
   - Classes/Gadgets/marquee.gadget 1.0  + SYS:Prefs/Marquee
   - Classes/ScreenGadgets/{virtkey,keymapswitch,activityleds}.screengadget

Installation:
-------------
Unpack LocaleMaster_Suite.lha and double-click Install-LocaleMasterSuite.
The installer automatically detects your CPU and FPU, lets you select which
components to install, previews all three icon styles (GlowIcons, Classic
4-Color, 24-Bit Dual-PNG) side-by-side under MagicInstaller (and works 100%
on stock AmigaOS C:Installer), installs the shared classes once, and registers
every tool in ENVARC:LocaleMaster/Paths/ so LocaleMaster launches them at once.
"""


def make_suite_installer() -> str:
    return """; $VER: Install-LocaleMasterSuite 1.0 (25.12.2026)
; Unified AmigaOS 3.2/3.3 Installer script for LocaleMaster Suite 1.0
; 100% compatible with stock C:Installer and enhanced for MagicInstaller.

(set @app-name "LocaleMaster Suite")

(welcome
  "Welcome to LocaleMaster Suite 1.0!\\n\\n"
  "Installs LocaleMaster, CatalogMaster, FontMaster, KeymapMaster, "
  "VirtKey & shared BOOPSI classes."
)
(complete 0)

; ---- CPU & FPU Detection ---------------------------------------------------
(set #cpu_str (database "cpu"))
(set #fpu_str (database "fpu"))
(set #def_cpu 0)
(if (OR (= #cpu_str "68020") (= #cpu_str "68030")) (set #def_cpu 1))
(if (= #cpu_str "68040") (set #def_cpu 2))
(if (= #cpu_str "68060") (set #def_cpu 3))

(set #cpu_choice
  (askchoice
    (prompt ("Detected CPU: %s (FPU: %s).\\n\\nSelect CPU build for the suite:" #cpu_str #fpu_str))
    (help "Selects the optimised CPU binaries for LocaleMaster, CatalogMaster, FontMaster, KeymapMaster, VirtKey, VKLayoutEditor, and visualkeyboard.gadget.")
    (choices "68000 / 68010" "68020 / 68030" "68040" "68060")
    (default #def_cpu)
  )
)

(set #cpu_suf "")
(set #cpu_label "68000")
(if (= #cpu_choice 1) ((set #cpu_suf "_020") (set #cpu_label "68020 / 68030")))
(if (= #cpu_choice 2) ((set #cpu_suf "_040") (set #cpu_label "68040")))
(if (= #cpu_choice 3) ((set #cpu_suf "_060") (set #cpu_label "68060")))

(set #use_fpu 0)
(if (> #cpu_choice 0)
  (set #use_fpu
    (askbool
      (prompt ("Detected FPU: %s.\\n\\nInstall the FPU-accelerated build of FontMaster?" #fpu_str))
      (help "Requires a hardware or emulated 68881/68882/040/060 FPU. Choose No if your CPU has no FPU (e.g. 68LC040/68LC060).")
      (default 0)
    )
  )
)

; ---- Component Selection ---------------------------------------------------
(set #comps
  (askoptions
    (prompt "Choose which LocaleMaster Suite components to install:")
    (help "All components are selected by default. Shared classes install into SYS:Classes and SYS:Prefs.")
    (choices
      "LocaleMaster (Suite Launcher)"
      "CatalogMaster (Catalog Studio)"
      "FontMaster (Font Studio)"
      "KeymapMaster (Keymap Editor)"
      "VirtKey, KeymapSwitch & ActivityLEDs"
      "Shared Classes & Prefs (SYS:)"
    )
    (default 63)
  )
)

; ---- Icon Style (with MagicInstaller side-by-side preview) -----------------
(if @magicinstaller-version
  (
    (set #mi_preview_mode "icons-grid")
    (set #mi_preview_0 "CatalogMaster/Icons/Normal/CatalogMaster.info|FontMaster/Icons/Normal/FontMaster.info")
    (set #mi_preview_1 "CatalogMaster/Icons/4Color/CatalogMaster.info|FontMaster/Icons/4Color/FontMaster.info")
    (set #mi_preview_2 "CatalogMaster/Icons/24Bit/CatalogMaster.info|FontMaster/Icons/24Bit/FontMaster.info")
  )
)
(set #icon_style
  (askchoice
    (prompt "Choose which icon style to install for the suite:")
    (help "Normal: AmigaOS 3.2/3.5/3.9 GlowIcons.\\n4Color: Classic Kickstart 2.0/3.x icons.\\n24Bit: True 32-bit Dual-PNG icons for RTG / OS4 / PeterK icon.library.")
    (choices
      "Normal (AmigaOS 3.2+ GlowIcons)"
      "4Color (Classic Kickstart 2.0/3.x)"
      "24Bit (32-bit Dual-PNG icons)"
    )
    (default 0)
  )
)
(set #icon_sub "Normal")
(if (= #icon_style 1) (set #icon_sub "4Color"))
(if (= #icon_style 2) (set #icon_sub "24Bit"))

; ---- Destination Drawer ----------------------------------------------------
(set @default-dest "SYS:Tools")
(if (<> (getenv "LocaleMaster/InstallDir") "")
  (set @default-dest (getenv "LocaleMaster/InstallDir"))
)
(set #dest_parent
  (askdir
    (prompt "Where should the LocaleMaster suite drawer be created?")
    (help "Creates (or updates) a LocaleMaster drawer here containing LocaleMaster and each selected tool in its own sub-drawer.")
    (default @default-dest)
  )
)
(set #lm_dir (tackon #dest_parent "LocaleMaster"))
(set @default-dest #lm_dir)
(if (not (exists #lm_dir)) (makedir #lm_dir))
(if (AND (exists "LocaleMaster/Icons/Drawers/LocaleMaster_Drawer.info") (not (exists (tackon #dest_parent "LocaleMaster.info"))))
  (copyfiles
    (source "LocaleMaster/Icons/Drawers/LocaleMaster_Drawer.info")
    (dest #dest_parent)
    (newname "LocaleMaster.info")
  )
)
(if (not (exists "ENVARC:LocaleMaster")) (makedir "ENVARC:LocaleMaster"))
(if (not (exists "ENVARC:LocaleMaster/Paths")) (makedir "ENVARC:LocaleMaster/Paths"))
(if (not (exists "ENV:LocaleMaster")) (makedir "ENV:LocaleMaster"))
(if (not (exists "ENV:LocaleMaster/Paths")) (makedir "ENV:LocaleMaster/Paths"))
(complete 10)

; ---- 1. LocaleMaster Launcher ----------------------------------------------
(if (BITAND #comps 1)
  (
    (copyfiles
      (prompt ("Installing LocaleMaster (%s)..." #cpu_label))
      (source (cat "LocaleMaster/Bin/LocaleMaster" #cpu_suf))
      (dest #lm_dir)
      (newname "LocaleMaster")
    )
    (copyfiles
      (source "LocaleMaster/Icons/Normal/LocaleMaster.info")
      (dest #lm_dir)
    )
    (if (not (exists (tackon #lm_dir "Icons"))) (makedir (tackon #lm_dir "Icons")))
    (copyfiles (source "LocaleMaster/Icons/Tools") (dest (tackon #lm_dir "Icons/Tools")) (all))
    (if (not (exists (tackon #lm_dir "Catalogs"))) (makedir (tackon #lm_dir "Catalogs")))
    (copyfiles (source "LocaleMaster/Catalogs") (dest (tackon #lm_dir "Catalogs")) (all))
    (copyfiles (source "LocaleMaster/LocaleMaster.guide") (dest #lm_dir))
    (copyfiles (source "LocaleMaster/LocaleMaster.guide.info") (dest #lm_dir))
    (copyfiles (source "LocaleMaster/LocaleMaster.readme") (dest #lm_dir))
    (copyfiles (source "LocaleMaster/LocaleMaster.readme.info") (dest #lm_dir))
    (copyfiles (source "LocaleMaster_Suite.readme") (dest #lm_dir))
    (textfile (dest "ENVARC:LocaleMaster/Paths/LocaleMaster") (append (tackon #lm_dir "LocaleMaster")))
    (textfile (dest "ENV:LocaleMaster/Paths/LocaleMaster") (append (tackon #lm_dir "LocaleMaster")))
  )
)
(complete 25)

; ---- 2. CatalogMaster ------------------------------------------------------
(if (BITAND #comps 2)
  (
    (set #cm_dir (tackon #lm_dir "CatalogMaster"))
    (if (not (exists #cm_dir)) (makedir #cm_dir))
    (if (not (exists (tackon #lm_dir "CatalogMaster.info")))
      (copyfiles
        (source "CatalogMaster/Icons/Drawers/CatalogMaster_Drawer.info")
        (dest #lm_dir)
        (newname "CatalogMaster.info")
      )
    )
    (copyfiles
      (prompt ("Installing CatalogMaster (%s)..." #cpu_label))
      (source (cat "CatalogMaster/Bin/CatalogMaster" #cpu_suf))
      (dest #cm_dir)
      (newname "CatalogMaster")
    )
    (copyfiles
      (source (cat "CatalogMaster/Icons/" #icon_sub "/CatalogMaster.info"))
      (dest #cm_dir)
    )
    (copyfiles (source "CatalogMaster/Bin/CatComp") (dest #cm_dir))
    (copyfiles (source "CatalogMaster/CatalogMaster.guide") (dest #cm_dir))
    (copyfiles (source "CatalogMaster/CatalogMaster.guide.info") (dest #cm_dir))
    (copyfiles (source "CatalogMaster/Tutorial.txt") (dest #cm_dir))
    (copyfiles (source "CatalogMaster/Tutorial.txt.info") (dest #cm_dir))
    (copyfiles (source "CatalogMaster/CatalogMaster.readme") (dest #cm_dir))
    (copyfiles (source "CatalogMaster/CatalogMaster.readme.info") (dest #cm_dir))
    (if (not (exists (tackon #cm_dir "Languages"))) (makedir (tackon #cm_dir "Languages")))
    (copyfiles (source "CatalogMaster/Languages") (dest (tackon #cm_dir "Languages")) (all))
    (if (not (exists (tackon #cm_dir "Projects"))) (makedir (tackon #cm_dir "Projects")))
    (copyfiles (source "CatalogMaster/Projects") (dest (tackon #cm_dir "Projects")) (all))
    (textfile (dest "ENVARC:LocaleMaster/Paths/CatalogMaster") (append (tackon #cm_dir "CatalogMaster")))
    (textfile (dest "ENV:LocaleMaster/Paths/CatalogMaster") (append (tackon #cm_dir "CatalogMaster")))
  )
)
(complete 45)

; ---- 3. FontMaster ---------------------------------------------------------
(if (BITAND #comps 4)
  (
    (set #fm_dir (tackon #lm_dir "FontMaster"))
    (if (not (exists #fm_dir)) (makedir #fm_dir))
    (if (not (exists (tackon #lm_dir "FontMaster.info")))
      (copyfiles
        (source "FontMaster/Icons/Drawers/FontMaster_Drawer.info")
        (dest #lm_dir)
        (newname "FontMaster.info")
      )
    )
    (set #fm_bin (cat "FontMaster/Bin/FontMaster" #cpu_suf))
    (if (AND (> #cpu_choice 0) (= #use_fpu 1))
      (set #fm_bin (cat "FontMaster/Bin/FontMaster" #cpu_suf "_fpu"))
    )
    (copyfiles
      (prompt ("Installing FontMaster (%s)..." #cpu_label))
      (source #fm_bin)
      (dest #fm_dir)
      (newname "FontMaster")
    )
    (copyfiles
      (source (cat "FontMaster/Icons/" #icon_sub "/FontMaster.info"))
      (dest #fm_dir)
    )
    (copyfiles (source "FontMaster/FontMaster.guide") (dest #fm_dir))
    (copyfiles (source "FontMaster/FontMaster.guide.info") (dest #fm_dir))
    (copyfiles (source "FontMaster/FontMaster.readme") (dest #fm_dir))
    (copyfiles (source "FontMaster/FontMaster.readme.info") (dest #fm_dir))
    (if (exists "FontMaster/Catalogs/FontMaster.cd")
      (
        (if (not (exists (tackon #fm_dir "Catalogs"))) (makedir (tackon #fm_dir "Catalogs")))
        (copyfiles (source "FontMaster/Catalogs/FontMaster.cd") (dest (tackon #fm_dir "Catalogs")))
      )
    )
    (textfile (dest "ENVARC:LocaleMaster/Paths/FontMaster") (append (tackon #fm_dir "FontMaster")))
    (textfile (dest "ENV:LocaleMaster/Paths/FontMaster") (append (tackon #fm_dir "FontMaster")))
  )
)
(complete 60)

; ---- 4. KeymapMaster -------------------------------------------------------
(if (BITAND #comps 8)
  (
    (set #km_dir (tackon #lm_dir "KeymapMaster"))
    (if (not (exists #km_dir)) (makedir #km_dir))
    (if (not (exists (tackon #lm_dir "KeymapMaster.info")))
      (copyfiles
        (source "KeymapMaster/Icons/Drawers/KeymapMaster_Drawer.info")
        (dest #lm_dir)
        (newname "KeymapMaster.info")
      )
    )
    (copyfiles
      (prompt ("Installing KeymapMaster (%s)..." #cpu_label))
      (source (cat "KeymapMaster/Bin/KeymapMaster" #cpu_suf))
      (dest #km_dir)
      (newname "KeymapMaster")
    )
    (copyfiles
      (source (cat "KeymapMaster/Icons/" #icon_sub "/KeymapMaster.info"))
      (dest #km_dir)
    )
    (copyfiles (source "KeymapMaster/KeymapMaster.guide") (dest #km_dir))
    (copyfiles (source "KeymapMaster/KeymapMaster.guide.info") (dest #km_dir))
    (copyfiles (source "KeymapMaster/KeymapMaster.readme") (dest #km_dir))
    (copyfiles (source "KeymapMaster/KeymapMaster.readme.info") (dest #km_dir))
    (if (not (exists (tackon #km_dir "Layouts"))) (makedir (tackon #km_dir "Layouts")))
    (copyfiles (source "KeymapMaster/Layouts") (dest (tackon #km_dir "Layouts")) (all))
    (if (exists "KeymapMaster/Catalogs")
      (
        (if (not (exists (tackon #km_dir "Catalogs"))) (makedir (tackon #km_dir "Catalogs")))
        (copyfiles (source "KeymapMaster/Catalogs") (dest (tackon #km_dir "Catalogs")) (all))
      )
    )
    (textfile (dest "ENVARC:LocaleMaster/Paths/KeymapMaster") (append (tackon #km_dir "KeymapMaster")))
    (textfile (dest "ENV:LocaleMaster/Paths/KeymapMaster") (append (tackon #km_dir "KeymapMaster")))
  )
)
(complete 75)

; ---- 5. VirtKey, VKLayoutEditor, KeymapSwitch & ActivityLEDs ---------------
(if (BITAND #comps 16)
  (
    (set #vk_dir (tackon #lm_dir "VirtKey"))
    (if (not (exists #vk_dir)) (makedir #vk_dir))
    (if (not (exists (tackon #lm_dir "VirtKey.info")))
      (copyfiles
        (source "VirtKey/Icons/Drawers/VirtKey_Drawer.info")
        (dest #lm_dir)
        (newname "VirtKey.info")
      )
    )
    (copyfiles
      (prompt ("Installing VirtKey (%s)..." #cpu_label))
      (source (cat "VirtKey/Bin/VirtKey" #cpu_suf))
      (dest #vk_dir)
      (newname "VirtKey")
    )
    (copyfiles (source (cat "VirtKey/Icons/" #icon_sub "/VirtKey.info")) (dest #vk_dir))
    (copyfiles
      (source (cat "VirtKey/Bin/VKLayoutEditor" #cpu_suf))
      (dest #vk_dir)
      (newname "VKLayoutEditor")
    )
    (copyfiles (source (cat "VirtKey/Icons/" #icon_sub "/VKLayoutEditor.info")) (dest #vk_dir))
    (copyfiles (source "VirtKey/Bin/KeymapSwitch") (dest #vk_dir))
    (copyfiles (source (cat "VirtKey/Icons/" #icon_sub "/KeymapSwitch.info")) (dest #vk_dir))
    (copyfiles (source "VirtKey/Bin/ActivityLEDs") (dest #vk_dir))
    (copyfiles (source (cat "VirtKey/Icons/" #icon_sub "/ActivityLEDs.info")) (dest #vk_dir))
    (copyfiles (source "VirtKey/VirtKey.guide") (dest #vk_dir))
    (copyfiles (source "VirtKey/VirtKey.guide.info") (dest #vk_dir))
    (copyfiles (source "VirtKey/VirtKey.readme") (dest #vk_dir))
    (copyfiles (source "VirtKey/VirtKey.readme.info") (dest #vk_dir))
    (if (exists "VirtKey/Catalogs")
      (
        (if (not (exists (tackon #vk_dir "Catalogs"))) (makedir (tackon #vk_dir "Catalogs")))
        (copyfiles (source "VirtKey/Catalogs") (dest (tackon #vk_dir "Catalogs")) (all))
      )
    )
    (if (exists "VirtKey/Developer")
      (
        (if (not (exists (tackon #vk_dir "Developer"))) (makedir (tackon #vk_dir "Developer")))
        (copyfiles (source "VirtKey/Developer") (dest (tackon #vk_dir "Developer")) (all))
      )
    )
    (textfile (dest "ENVARC:LocaleMaster/Paths/VirtKey") (append (tackon #vk_dir "VirtKey")))
    (textfile (dest "ENV:LocaleMaster/Paths/VirtKey") (append (tackon #vk_dir "VirtKey")))
    (textfile (dest "ENVARC:LocaleMaster/Paths/KeymapSwitch") (append (tackon #vk_dir "KeymapSwitch")))
    (textfile (dest "ENV:LocaleMaster/Paths/KeymapSwitch") (append (tackon #vk_dir "KeymapSwitch")))
  )
)
(complete 88)

; ---- 6. Shared BOOPSI Classes, Layouts & Prefs Editors ---------------------
(if (BITAND #comps 32)
  (
    (if (not (exists "SYS:Classes")) (makedir "SYS:Classes"))
    (if (not (exists "SYS:Classes/Gadgets")) (makedir "SYS:Classes/Gadgets"))
    (if (not (exists "SYS:Prefs")) (makedir "SYS:Prefs"))
    (if (not (exists "SYS:Prefs/Presets")) (makedir "SYS:Prefs/Presets"))
    (if (not (exists "SYS:Prefs/Presets/VisualKeyboard")) (makedir "SYS:Prefs/Presets/VisualKeyboard"))

    ; Replace any pre-release 2.0..2.3 toolbar/flyout/marquee class versions
    (set #pre_lo 131072)
    (set #pre_hi 131075)
    (if (exists "SYS:Classes/Gadgets/toolbar.gadget")
      (if (and (>= (getversion "SYS:Classes/Gadgets/toolbar.gadget") #pre_lo) (<= (getversion "SYS:Classes/Gadgets/toolbar.gadget") #pre_hi))
        (delete "SYS:Classes/Gadgets/toolbar.gadget" (optional "force"))
      )
    )
    (if (exists "SYS:Classes/flyout.class")
      (if (and (>= (getversion "SYS:Classes/flyout.class") #pre_lo) (<= (getversion "SYS:Classes/flyout.class") #pre_hi))
        (delete "SYS:Classes/flyout.class" (optional "force"))
      )
    )
    (if (exists "SYS:Classes/Gadgets/marquee.gadget")
      (if (and (>= (getversion "SYS:Classes/Gadgets/marquee.gadget") #pre_lo) (<= (getversion "SYS:Classes/Gadgets/marquee.gadget") #pre_hi))
        (delete "SYS:Classes/Gadgets/marquee.gadget" (optional "force"))
      )
    )

    (copylib
      (prompt ("Installing visualkeyboard.gadget (%s)..." #cpu_label))
      (source (cat "Classes/Gadgets/visualkeyboard" #cpu_suf ".gadget"))
      (dest "SYS:Classes/Gadgets")
      (newname "visualkeyboard.gadget")
    )
    (copylib (prompt "Installing toolbar.gadget 1.0...") (source "Classes/Gadgets/toolbar.gadget") (dest "SYS:Classes/Gadgets"))
    (copylib (prompt "Installing marquee.gadget 1.0...") (source "Classes/Gadgets/marquee.gadget") (dest "SYS:Classes/Gadgets"))
    (copylib (prompt "Installing flyout.class 1.0...") (source "Classes/flyout.class") (dest "SYS:Classes"))
    (copyfiles (source "KeymapMaster/Layouts") (dest "SYS:Prefs/Presets/VisualKeyboard") (all))

    (if (exists "Prefs/Toolbar")
      (
        (copylib (source "Prefs/Toolbar") (dest "SYS:Prefs"))
        (if (AND (exists "Prefs/Toolbar.info") (not (exists "SYS:Prefs/Toolbar.info")))
          (copyfiles (source "Prefs/Toolbar.info") (dest "SYS:Prefs"))
        )
      )
    )
    (if (exists "Prefs/Flyout")
      (
        (copylib (source "Prefs/Flyout") (dest "SYS:Prefs"))
        (if (AND (exists "Prefs/Flyout.info") (not (exists "SYS:Prefs/Flyout.info")))
          (copyfiles (source "Prefs/Flyout.info") (dest "SYS:Prefs"))
        )
      )
    )
    (if (exists "Prefs/Marquee")
      (
        (copylib (source "Prefs/Marquee") (dest "SYS:Prefs"))
        (if (AND (exists "Prefs/Marquee.info") (not (exists "SYS:Prefs/Marquee.info")))
          (copyfiles (source "Prefs/Marquee.info") (dest "SYS:Prefs"))
        )
      )
    )

    ; Install OS 3.3 ScreenGadgets when SYS:Classes/ScreenGadgets exists
    (if (= (exists "SYS:Classes/ScreenGadgets" (noreq)) 2)
      (
        (copylib (source "Classes/ScreenGadgets/virtkey.screengadget") (dest "SYS:Classes/ScreenGadgets"))
        (copylib (source "Classes/ScreenGadgets/keymapswitch.screengadget") (dest "SYS:Classes/ScreenGadgets"))
        (copylib (source "Classes/ScreenGadgets/activityleds.screengadget") (dest "SYS:Classes/ScreenGadgets"))
      )
    )
  )
)

(complete 100)
(exit
  ("LocaleMaster Suite 1.0 (%s) has been installed to %s.\\n\\n" #cpu_label #lm_dir)
  "Launch LocaleMaster to access CatalogMaster, FontMaster, KeymapMaster, VirtKey and KeymapSwitch."
)
"""


def main() -> None:
    DIST_ROOT.mkdir(parents=True, exist_ok=True)
    if SUITE_DIR.exists():
        shutil.rmtree(SUITE_DIR)
    SUITE_DIR.mkdir(parents=True)

    # Top-level installer, icon & Aminet readme
    inst_path = SUITE_DIR / "Install-LocaleMasterSuite"
    pl.write_lf_file(inst_path, make_suite_installer())
    pl.check_installer_script(inst_path)
    copy_req(ROOT_DIR / "Install-LocaleMaster.info", SUITE_DIR / "Install-LocaleMasterSuite.info")

    readme_text = make_suite_readme()
    pl.write_lf_file(SUITE_DIR / f"{SUITE_NAME}.readme", readme_text)
    copy_req(ROOT_DIR / "LocaleMaster.readme.info", SUITE_DIR / f"{SUITE_NAME}.readme.info")
    pl.write_lf_file(DIST_ROOT / f"{SUITE_NAME}.readme", readme_text)
    copy_req(ROOT_DIR / "Icons" / "Drawers" / "LocaleMaster_Drawer.info", DIST_ROOT / f"{SUITE_NAME}.info")

    # 1. LocaleMaster
    lm_dst = SUITE_DIR / "LocaleMaster"
    for b in ("LocaleMaster", "LocaleMaster_020", "LocaleMaster_040", "LocaleMaster_060"):
        copy_req(ROOT_DIR / "bin" / b, lm_dst / "Bin" / b)
    for txt in ("LocaleMaster.guide", "LocaleMaster.readme"):
        copy_lf(ROOT_DIR / txt, lm_dst / txt)
    for ico in ("LocaleMaster.guide.info", "LocaleMaster.readme.info"):
        copy_req(ROOT_DIR / ico, lm_dst / ico)
    for cat in ("LocaleMaster.cd", "LocaleMaster_blank.ct"):
        copy_lf(ROOT_DIR / "Catalogs" / cat, lm_dst / "Catalogs" / cat)
    copy_req(ROOT_DIR / "Icons" / "Normal" / "LocaleMaster.info", lm_dst / "Icons" / "Normal" / "LocaleMaster.info")
    copy_req(ROOT_DIR / "Icons" / "Drawers" / "LocaleMaster_Drawer.info", lm_dst / "Icons" / "Drawers" / "LocaleMaster_Drawer.info")
    for name, src_ic in [
        ("CatalogMaster.info", CM_ROOT / "Icons" / "Normal" / "CatalogMaster.info"),
        ("FontMaster.info", FM_ROOT / "Icons" / "Normal" / "FontMaster.info"),
        ("KeymapMaster.info", KM_ROOT / "Icons" / "Normal" / "KeymapMaster.info"),
        ("VirtKey.info", KM_ROOT / "Icons" / "Normal" / "VirtKey.info"),
        ("KeymapSwitch.info", KM_ROOT / "Icons" / "Normal" / "KeymapSwitch.info"),
    ]:
        copy_req(src_ic, lm_dst / "Icons" / "Tools" / name)

    # 2. CatalogMaster
    cm_dst = SUITE_DIR / "CatalogMaster"
    for b in ("CatalogMaster", "CatalogMaster_020", "CatalogMaster_040", "CatalogMaster_060", "CatComp"):
        copy_req(CM_ROOT / "bin" / b, cm_dst / "Bin" / b)
    copy_lf(CM_ROOT / "Docs" / "CatalogMaster.guide", cm_dst / "CatalogMaster.guide")
    copy_lf(CM_ROOT / "Docs" / "Tutorial.txt", cm_dst / "Tutorial.txt")
    copy_lf(CM_ROOT / "CatalogMaster.readme", cm_dst / "CatalogMaster.readme")
    for ico in ("CatalogMaster.guide.info", "Tutorial.txt.info", "CatalogMaster.readme.info"):
        copy_req(CM_ROOT / ico, cm_dst / ico)
    for style in ("Normal", "4Color", "24Bit"):
        copy_req(CM_ROOT / "Icons" / style / "CatalogMaster.info", cm_dst / "Icons" / style / "CatalogMaster.info")
    copy_req(CM_ROOT / "Icons" / "Drawers" / "CatalogMaster_Drawer.info", cm_dst / "Icons" / "Drawers" / "CatalogMaster_Drawer.info")
    copy_lf(CM_ROOT / "CatalogMaster.cd", cm_dst / "Projects" / "CatalogMaster" / "CD" / "CatalogMaster.cd")
    lang_root = CM_ROOT / "bin" / "Languages"
    for lang_dir in sorted(lang_root.iterdir()):
        if lang_dir.is_dir() and (lang_dir / "prompt.txt").is_file():
            for fn in sorted(lang_dir.iterdir()):
                if fn.name in ("prompt.txt", "prompt_reorder.txt", "font.txt", f"{lang_dir.name}.term"):
                    copy_lf(fn, cm_dst / "Languages" / lang_dir.name / fn.name)
    if (lang_root / "README.txt").is_file():
        copy_lf(lang_root / "README.txt", cm_dst / "Languages" / "README.txt")

    # 3. FontMaster
    fm_dst = SUITE_DIR / "FontMaster"
    for b in ("FontMaster", "FontMaster_020", "FontMaster_020_fpu", "FontMaster_040", "FontMaster_040_fpu", "FontMaster_060", "FontMaster_060_fpu"):
        copy_req(FM_ROOT / "bin" / b, fm_dst / "Bin" / b)
    for txt in ("FontMaster.guide", "FontMaster.readme"):
        copy_lf(FM_ROOT / txt, fm_dst / txt)
    for ico in ("FontMaster.guide.info", "FontMaster.readme.info"):
        copy_req(FM_ROOT / ico, fm_dst / ico)
    if (FM_ROOT / "Catalogs" / "FontMaster.cd").is_file():
        copy_lf(FM_ROOT / "Catalogs" / "FontMaster.cd", fm_dst / "Catalogs" / "FontMaster.cd")
    for style in ("Normal", "4Color", "24Bit"):
        copy_req(FM_ROOT / "Icons" / style / "FontMaster.info", fm_dst / "Icons" / style / "FontMaster.info")
    copy_req(FM_ROOT / "Icons" / "Drawers" / "FontMaster_Drawer.info", fm_dst / "Icons" / "Drawers" / "FontMaster_Drawer.info")

    # 4. KeymapMaster
    km_dst = SUITE_DIR / "KeymapMaster"
    for b in ("KeymapMaster", "KeymapMaster_020", "KeymapMaster_040", "KeymapMaster_060"):
        copy_req(KM_ROOT / "bin" / b, km_dst / "Bin" / b)
    for txt in ("KeymapMaster.guide", "KeymapMaster.readme"):
        copy_lf(KM_ROOT / txt, km_dst / txt)
    for ico in ("KeymapMaster.guide.info", "KeymapMaster.readme.info"):
        copy_req(KM_ROOT / ico, km_dst / ico)
    for fn in sorted((KM_ROOT / "Layouts").iterdir()):
        if fn.suffix == ".layout":
            copy_lf(fn, km_dst / "Layouts" / fn.name)
    for style in ("Normal", "4Color", "24Bit"):
        copy_req(KM_ROOT / "Icons" / style / "KeymapMaster.info", km_dst / "Icons" / style / "KeymapMaster.info")
    copy_req(KM_ROOT / "Icons" / "Drawers" / "KeymapMaster_Drawer.info", km_dst / "Icons" / "Drawers" / "KeymapMaster_Drawer.info")
    for cat_txt in ("KeymapMaster.cd", "KeymapMaster_blank.ct"):
        if (KM_ROOT / "Catalogs" / cat_txt).is_file():
            copy_lf(KM_ROOT / "Catalogs" / cat_txt, km_dst / "Catalogs" / cat_txt)
    for lang_dir in sorted((KM_ROOT / "Catalogs").iterdir()):
        if lang_dir.is_dir():
            for fn in ("KeymapMaster.ct", "KeymapMaster.catalog"):
                if (lang_dir / fn).is_file():
                    copy_req(lang_dir / fn, km_dst / "Catalogs" / lang_dir.name / fn)

    # 5. VirtKey Suite
    vk_dst = SUITE_DIR / "VirtKey"
    for b in ("VirtKey", "VirtKey_020", "VirtKey_040", "VirtKey_060", "VirtKey_Standalone", "VirtKey_Lite",
              "VKLayoutEditor", "VKLayoutEditor_020", "VKLayoutEditor_040", "VKLayoutEditor_060",
              "KeymapSwitch", "ActivityLEDs"):
        copy_req(KM_ROOT / "bin" / b, vk_dst / "Bin" / b)
    for txt in ("VirtKey.guide", "VirtKey.readme"):
        copy_lf(KM_ROOT / txt, vk_dst / txt)
    for ico in ("VirtKey.guide.info", "VirtKey.readme.info"):
        copy_req(KM_ROOT / ico, vk_dst / ico)
    for style in ("Normal", "4Color", "24Bit"):
        for fn in ("VirtKey.info", "VirtKey_Standalone.info", "VirtKey_Lite.info", "VKLayoutEditor.info",
                   "VirtKey_WBStartup.info", "KeymapSwitch.info", "ActivityLEDs.info"):
            copy_req(KM_ROOT / "Icons" / style / fn, vk_dst / "Icons" / style / fn)
    copy_req(KM_ROOT / "Icons" / "Drawers" / "VirtKey_Drawer.info", vk_dst / "Icons" / "Drawers" / "VirtKey_Drawer.info")
    for cat_txt in ("VirtKey.cd", "VirtKey_blank.ct"):
        if (KM_ROOT / "Catalogs" / cat_txt).is_file():
            copy_lf(KM_ROOT / "Catalogs" / cat_txt, vk_dst / "Catalogs" / cat_txt)
    for lang_dir in sorted((KM_ROOT / "Catalogs").iterdir()):
        if lang_dir.is_dir():
            for fn in ("VirtKey.ct", "VirtKey.catalog"):
                if (lang_dir / fn).is_file():
                    copy_req(lang_dir / fn, vk_dst / "Catalogs" / lang_dir.name / fn)
    if (KM_ROOT / "Developer").is_dir():
        for root, _dirs, files in os.walk(KM_ROOT / "Developer"):
            rel_sub = os.path.relpath(root, KM_ROOT / "Developer")
            for fn in sorted(files):
                src_f = Path(root) / fn
                dst_f = vk_dst / "Developer" / (fn if rel_sub == "." else os.path.join(rel_sub, fn))
                if fn.endswith((".c", ".h", ".doc", ".md", ".txt")) or fn == "build_examples":
                    copy_lf(src_f, dst_f)
                else:
                    copy_req(src_f, dst_f)

    # 6. Shared Classes & Prefs (once for the whole suite)
    for suf in ("", "_020", "_040", "_060"):
        copy_req(KM_ROOT / "bin" / "Classes" / "Gadgets" / f"visualkeyboard{suf}.gadget",
                 SUITE_DIR / "Classes" / "Gadgets" / f"visualkeyboard{suf}.gadget")
    copy_req(MS_ROOT / "bin" / "Classes" / "flyout.class", SUITE_DIR / "Classes" / "flyout.class")
    copy_req(MS_ROOT / "bin" / "Classes" / "Gadgets" / "toolbar.gadget", SUITE_DIR / "Classes" / "Gadgets" / "toolbar.gadget")
    copy_req(MS_ROOT / "bin" / "Classes" / "Gadgets" / "marquee.gadget", SUITE_DIR / "Classes" / "Gadgets" / "marquee.gadget")
    for sg in ("activityleds.screengadget", "keymapswitch.screengadget", "virtkey.screengadget"):
        copy_req(KM_ROOT / "bin" / "Classes" / "ScreenGadgets" / sg, SUITE_DIR / "Classes" / "ScreenGadgets" / sg)
    for pname in ("Toolbar", "Flyout", "Marquee"):
        copy_req(MS_ROOT / "bin" / "Prefs" / pname, SUITE_DIR / "Prefs" / pname)
        pl.write_glow_icon(SUITE_DIR / "Prefs" / f"{pname}.info", "Prefs", 3, 32768, "", [])

    # Drawer icons inside Suite
    pl.write_glow_icon(SUITE_DIR / "Classes.info", "PluginsDrawer", 2, 16384, "", [])
    pl.write_glow_icon(SUITE_DIR / "Prefs.info", "Prefs", 2, 16384, "", [])

    # Build + verify single Aminet-ready LHA
    items: List[Tuple[str, str]] = [
        (f"{SUITE_NAME}.info", str(DIST_ROOT / f"{SUITE_NAME}.info")),
        (f"{SUITE_NAME}.readme", str(DIST_ROOT / f"{SUITE_NAME}.readme")),
    ]
    for root, _dirs, files in os.walk(SUITE_DIR):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, DIST_ROOT).replace("\\", "/")
            items.append((rel, full))
    items.sort(key=lambda pair: pair[0].lower())

    out_lha = DIST_ROOT / f"{SUITE_NAME}.lha"
    build_lha(items, str(out_lha))
    print(f"Aminet-ready {SUITE_NAME}.lha assembled: {len(items)} verified entries")


if __name__ == "__main__":
    main()
