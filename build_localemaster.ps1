$ErrorActionPreference = 'Stop'

# Builds LocaleMaster for 68000, 68020/030, 68040 and 68060 into bin/.
# LocaleMaster is integer-only, so there are no FPU builds.
# Shared modules: AICore (HTTP/AmiSSL transport), HelpCore (AmigaGuide help).
# bin/ is also a runnable suite drawer for testing: the build copies the
# program icon and the tools' card icons (Icons/Tools/) next to the binary.

$scriptDir    = Split-Path -Parent $MyInvocation.MyCommand.Path
$workspaceDir = Split-Path -Parent $scriptDir
$vbccRoot     = Join-Path $workspaceDir 'Reference\Windows-VBCC'
$vc           = Join-Path $vbccRoot 'bin\vc.exe'
$vlink        = Join-Path $vbccRoot 'bin\vlink.exe'
$includeDir   = Join-Path $vbccRoot 'AmigaVBCC\m68k-amigaos\include'
$libDir       = Join-Path $vbccRoot 'AmigaVBCC\m68k-amigaos\lib'
$amisslDir    = Join-Path $workspaceDir 'amissl_inc'
$aicoreDir    = Join-Path $workspaceDir 'AICore'
$helpCoreDir  = Join-Path $workspaceDir 'HelpCore'
# Context menus: ToolbarCore tbc_ctxmenu + MagicSkinner's menu service and plain popup
$tbCoreDir    = Join-Path $workspaceDir 'ToolbarCore'
$msSrcDir     = Join-Path $workspaceDir 'magic-skinner-ag\src'
$msDevInc     = Join-Path $workspaceDir 'magic-skinner-ag\dev\include'
$p96Inc       = Join-Path $workspaceDir 'Reference\P96_SDK\Picasso96Develop\Include'

$env:VBCC = $vbccRoot

$sources = @(
    'src/lm_main.c', 'src/lm_gui.c', 'src/lm_tools.c', 'src/lm_update.c',
    'src/lm_net.c', 'src/lm_lha.c', 'src/lm_locale.c',
    (Join-Path $aicoreDir 'aicore_http.c'),
    (Join-Path $helpCoreDir 'helpcore.c'),
    (Join-Path $tbCoreDir 'tbc_ctxmenu.c'),
    (Join-Path $msSrcDir 'mskin_popup_native.c')
)

$variants = @(
    @{cpu='68000'; suffix=''}
    @{cpu='68020'; suffix='_020'}
    @{cpu='68040'; suffix='_040'}
    @{cpu='68060'; suffix='_060'}
)

Push-Location $scriptDir
try {
    New-Item -ItemType Directory -Force -Path 'bin', 'obj' | Out-Null

    foreach ($v in $variants) {
        $out = "bin/LocaleMaster$($v.suffix)"
        Write-Host "Building $out ($($v.cpu))..."
        $cflags = @('+aos68k', "-cpu=$($v.cpu)", "-DBUILD_CPU=$($v.cpu)", '-O2', '-c99',
                    "-I$amisslDir", "-I$includeDir", "-I$aicoreDir", "-I$helpCoreDir", '-Isrc',
                    "-I$tbCoreDir", "-I$msSrcDir", "-I$msDevInc", "-I$p96Inc")
        $objects = @()
        foreach ($src in $sources) {
            $obj = Join-Path 'obj' ((Split-Path $src -Leaf) -replace '\.c$', "_$($v.cpu).o")
            & $vc @cflags -c $src -o $obj
            if ($LASTEXITCODE) { exit $LASTEXITCODE }
            $objects += $obj
        }
        $lflags = @('-bamigahunk', '-s', '-x', '-Bstatic', '-Cvbcc', '-mrel', "-L$libDir",
                    '-o', $out, "$libDir\startup.o") + $objects + @('-lamiga', '-lvc', '-lauto')
        & $vlink @lflags
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
        Remove-Item $objects -ErrorAction SilentlyContinue
    }

    # Test drawer: program icon, and the tools' card icons taken straight
    # from each tool's own project (the release packager does the same).
    Copy-Item 'Icons\Normal\LocaleMaster.info' 'bin\LocaleMaster.info' -Force
    New-Item -ItemType Directory -Force -Path 'bin\Icons\Tools' | Out-Null
    $toolIcons = @(
        'CatalogMasterClaude\Icons\Normal\CatalogMaster.info',
        'FontMaster\Icons\Normal\FontMaster.info',
        'KeymapMaster\Icons\Normal\KeymapMaster.info',
        'KeymapMaster\Icons\Normal\VirtKey.info',
        'KeymapMaster\Icons\Normal\KeymapSwitch.info'
    )
    foreach ($ic in $toolIcons) {
        Copy-Item (Join-Path $workspaceDir $ic) 'bin\Icons\Tools\' -Force
    }
    Write-Host "Built bin/LocaleMaster (68000, 020, 040, 060)."
} finally {
    Pop-Location
}
