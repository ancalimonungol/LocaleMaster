# LocaleMaster

Launcher and Aminet updater of the Amiga localisation suite: CatalogMaster,
FontMaster, KeymapMaster, VirtKey and KeymapSwitch. AmigaOS 3.2+, ReAction,
cross-compiled with VBCC on Windows. User documentation: LocaleMaster.guide.

## Build and release

    .\build_localemaster.ps1          # bin/: 68000, _020, _040, _060 + card icons
    python tools\make_release.py      # dist/LocaleMaster/ + dist/LocaleMaster.lha

The `.lha` lives only in `dist/`. Archive names carry no version (see
`../ReleaseCore/README.md`): LocaleMaster reads the version from the
`Version:` line of `aminet.net/<dir>/<Name>.readme`.

Other generators:

    python tools\gen_catalog.py       # Catalogs/LocaleMaster.cd + _blank.ct from src/lm_locale.*
    python tools\make_icons.py        # installer, guide, readme and drawer icons

## Source

| File | Role |
|---|---|
| `src/lm_main.c` | startup, `$VER`, library opens |
| `src/lm_gui.c` | ReAction window: tool cards, status bar, menus, iconify, help |
| `src/lm_tools.c` | package/tool tables, finding installed tools, `$VER` scan, version compare |
| `src/lm_update.c` | Aminet check, download, unpack, run the tool's installer, launch |
| `src/lm_net.c` | HTTP/HTTPS GET over AICore's transport, redirects |
| `src/lm_lha.c` | built-in LhA unpacker (`-lh0-`, `-lh4-`..`-lh7-`, header levels 0-2, CRC-checked) |
| `src/lm_locale.c` | catalog strings (enum in `lm_locale.h`) |

Shared modules from `../AICore` (`aicore_http.c`) and `../HelpCore`.

## Protocol with the tools' installers

- `ENV:LocaleMaster/InstallDir`: set by LocaleMaster while an installer runs;
  every `Install-<Tool>` uses it as its default destination.
- `ENV:LocaleMaster/Components`: extras to tick (`KeymapSwitch` in Install-VirtKey).
- `ENVARC:` + `ENV:LocaleMaster/Paths/<Program>`: full path, written by every installer.
- `ENV:LocaleMaster/Versions/<Program>`: version cache ("size days min tick version").

Open work: docs/PLAN.md.
