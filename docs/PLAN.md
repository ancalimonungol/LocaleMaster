# LocaleMaster plan

Status: nothing below is verified until it is tested on WinUAE or real hardware.

## Awaiting test (built 04.12.2026)

1. Window: five tool cards with icons, version lines, Launch/Start and
   Install/Update/Reinstall; on 640x256 the cards drop their icons.
2. Launch of every installed tool (OpenWorkbenchObjectA, fallback Run).
3. Check for Updates without TCP/IP (status message, no hang), and with TCP/IP
   while the tools are not on Aminet yet (each card "not on Aminet yet").
4. Install from Aminet end to end, once a tool is uploaded: download, built-in
   LhA unpack, the tool's installer with InstallDir preset, Paths record, rescan.
   Until then, test it through the local mirror: copy every `dist/<Tool>.lha` and
   `dist/<Tool>.readme` into one drawer and `SetEnv LocaleMaster/Mirror <drawer>`.
5. Install-VirtKey with ENV:LocaleMaster/Components=KeymapSwitch ticks KeymapSwitch.
6. Self-update: restart offer.
7. Settings menu checkmarks persist in ENVARC:LocaleMaster/.
8. Iconify and Help key.

## Planned

- LocaleMaster's own program icon in three styles (Normal / 4Color / 24Bit),
  new artwork; the installer then gets the icon-style question of the other tools.
  The current Icons/Normal/LocaleMaster.info is the old launcher's icon.
- tools/make_icons.py imports FontMaster's generic icon art; move those
  generators into ReleaseCore (or an IconCore) when a third project needs them.
- Translations of LocaleMaster.cd (with CatalogMaster).
- Upload to Aminet in this order: the four tools first, LocaleMaster last.

## Retired

- legacy/: the old shell-script launcher (localemaster_launcher.c, makelm,
  its binary and icon). Superseded by src/; delete once the new one is verified.
