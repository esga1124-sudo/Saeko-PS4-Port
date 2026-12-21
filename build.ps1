# build.ps1 - Compilacion, enlazado y empaquetado PKG de SAEKO para PS4.
#
# Requisitos (AGENTS.md seccion 2):
#   - Windows + PowerShell.
#   - $env:OO_PS4_TOOLCHAIN apuntando a OpenOrbis (por defecto C:\OpenOrbis\PS4Toolchain).
#   - Python 3 en PATH para tools/make_sfo.py, tools/make_icon.py y tools/make_gp4.py.
#
# Pipeline (AGENTS.md 2.5):
#   1. Compilar src/*.cpp -> build/obj/*.o
#   2. Enlazar -> build/SaekoPS4.elf
#   3. create-fself -> build/eboot.bin
#   4. Preparar build/pkg_root (eboot.bin + sce_sys/ + assets/)
#   5. Generar .gp4 (tools/make_gp4.py) y empaquetar con PkgTool -> SaekoPS4.pkg
#
# Uso:
#   .\build.ps1              # compila y empaqueta
#   .\build.ps1 -NoPkg       # solo hasta eboot.bin
#   .\build.ps1 -Clean       # borra build/ antes de empezar
#
# Si PowerShell bloquea el script por politica de ejecucion:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1

[CmdletBinding()]
param(
    [switch]$Clean,
    [switch]$NoPkg
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not $root) { $root = (Get-Location).Path }

function Write-Step([string]$texto) {
    Write-Host ""
    Write-Host "== $texto" -ForegroundColor Cyan
}

function Assert-Exito([string]$que) {
    if ($LASTEXITCODE -ne 0) {
        throw "$que fallo (exit code $LASTEXITCODE)"
    }
}

# ---------------------------------------------------------------------------
# 0. Entorno
# ---------------------------------------------------------------------------
Write-Step "Comprobando toolchain"

$toolchain = $env:OO_PS4_TOOLCHAIN
if ([string]::IsNullOrWhiteSpace($toolchain)) {
    throw ("OO_PS4_TOOLCHAIN no esta definida.`n" +
           "Ejemplo: `$env:OO_PS4_TOOLCHAIN = 'C:\OpenOrbis\PS4Toolchain'")
}
if (-not (Test-Path -LiteralPath $toolchain)) {
    throw "La ruta de OO_PS4_TOOLCHAIN no existe: $toolchain"
}

$binWindows = Join-Path $toolchain 'bin\windows'
$clang      = Join-Path $binWindows 'clang++.exe'
$ld         = Join-Path $binWindows 'ld.lld.exe'
$createFself = Join-Path $binWindows 'create-fself.exe'
$pkgTool    = Join-Path $binWindows 'PkgTool.Core.exe'

foreach ($exe in @($clang, $ld, $createFself)) {
    if (-not (Test-Path -LiteralPath $exe)) {
        throw "Falta una herramienta del toolchain: $exe"
    }
}

$linkScript = Join-Path $toolchain 'link.x'
if (-not (Test-Path -LiteralPath $linkScript)) {
    $linkScript = Join-Path $toolchain 'lib\link.x'
}
if (-not (Test-Path -LiteralPath $linkScript)) {
    throw "No se encontro link.x en $toolchain ni en $toolchain\lib"
}

$python = (Get-Command python -ErrorAction SilentlyContinue).Source
if (-not $python) {
    throw "Python 3 no esta en PATH (necesario para tools/make_*.py)"
}

$buildDir = Join-Path $root 'build'
if ($Clean -and (Test-Path -LiteralPath $buildDir)) {
    Write-Host "Limpiando $buildDir"
    Remove-Item -LiteralPath $buildDir -Recurse -Force
}
$objDir = Join-Path $buildDir 'obj'
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

# ---------------------------------------------------------------------------
# 1. Compilacion
# ---------------------------------------------------------------------------
Write-Step "Compilando"

$fuentes = Get-ChildItem -LiteralPath (Join-Path $root 'src') -Filter '*.cpp' -Recurse |
    Sort-Object FullName
if (-not $fuentes) {
    throw "No hay ficheros .cpp en src/"
}

# SDL2 declara intrinsics SSE que este toolchain no incluye (falta el
# directorio de recursos de clang: mmintrin.h, xmmintrin.h...). SDL permite
# desactivarlas; solo afectan a la deteccion de CPU, no al uso de SDL.
$definiciones = @(
    '-D_POSIX_C_SOURCE=200809L',
    '-DSDL_DISABLE_IMMINTRIN_H',
    '-DSDL_DISABLE_MMINTRIN_H',
    '-DSDL_DISABLE_XMMINTRIN_H',
    '-DSDL_DISABLE_EMMINTRIN_H',
    '-DSDL_DISABLE_PMMINTRIN_H'
)

$flagsCompilacion = @(
    '--target=x86_64-pc-freebsd12-elf',
    '-fPIC',
    '-funwind-tables',
    '-nostdlib',
    '-nostdinc',
    "-isystem", (Join-Path $toolchain 'include'),
    "-isystem", (Join-Path $toolchain 'include\c++\v1'),
    '-Isrc',
    '-O2',
    '-std=c++17',
    '-Wall',
    '-Wextra',
    '-Wno-unused-parameter'
) + $definiciones

$objetos = @()
foreach ($fuente in $fuentes) {
    $objeto = Join-Path $objDir (([System.IO.Path]::GetFileNameWithoutExtension($fuente.Name)) + '.o')
    Write-Host "  $($fuente.Name) -> $([System.IO.Path]::GetFileName($objeto))"
    & $clang @flagsCompilacion -c $fuente.FullName -o $objeto
    Assert-Exito "Compilacion de $($fuente.Name)"
    $objetos += $objeto
}

# ---------------------------------------------------------------------------
# 2. Enlazado
# ---------------------------------------------------------------------------
Write-Step "Enlazando"

$elf = Join-Path $buildDir 'SaekoPS4.elf'
$crt1 = Join-Path $toolchain 'lib\crt1.o'

# Librerias disponibles en este toolchain (no incluye SDL2_mixer/SDL2_ttf,
# libpng/ogg/vorbis ni freetype; ver tools/FORMATS.md y notas del proyecto).
$librerias = @(
    '-lc', '-lkernel', '-lc++',
    '-lSceUserService', '-lSceVideoOut', '-lSceAudioOut',
    '-lScePad', '-lSceSysmodule', '-lSceNpTrophy',
    '-lSDL2'
)

& $ld -m elf_x86_64 -pie --script $linkScript --eh-frame-hdr `
    -z max-page-size=0x4000 -o $elf `
    "-L$toolchain\lib" `
    $crt1 @objetos @librerias
Assert-Exito "Enlazado"

# ---------------------------------------------------------------------------
# 3. eboot.bin
# ---------------------------------------------------------------------------
Write-Step "Generando eboot.bin"

$eboot = Join-Path $buildDir 'eboot.bin'
$oelf = Join-Path $buildDir 'SaekoPS4.oelf'
& $createFself -in $elf --out $oelf --eboot $eboot --paid 0x3800000000000011
Assert-Exito "create-fself"
if (-not (Test-Path -LiteralPath $eboot)) {
    throw "create-fself no genero $eboot"
}
Write-Host "  eboot.bin: $((Get-Item $eboot).Length) bytes"

if ($NoPkg) {
    Write-Step "Hecho (-NoPkg)"
    return
}

# ---------------------------------------------------------------------------
# 4. Parametros del PKG (param.sfo + icono)
# ---------------------------------------------------------------------------
Write-Step "Preparando metadatos"

$sceSys = Join-Path $root 'sce_sys'
New-Item -ItemType Directory -Force -Path $sceSys | Out-Null
$paramSfo = Join-Path $sceSys 'param.sfo'
$icono = Join-Path $sceSys 'icon0.png'

& $python (Join-Path $root 'tools\make_sfo.py') --out $paramSfo --quiet
Assert-Exito "make_sfo.py"

if (-not (Test-Path -LiteralPath $icono)) {
    Write-Host "  icon0.png no existe; generando desde extracted_assets/"
    & $python (Join-Path $root 'tools\make_icon.py') --out $icono
    Assert-Exito "make_icon.py"
}

# ---------------------------------------------------------------------------
# 5. Staging + .gp4 + PKG
# ---------------------------------------------------------------------------
Write-Step "Preparando build/pkg_root"

$stage = Join-Path $buildDir 'pkg_root'
if (Test-Path -LiteralPath $stage) {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Copy-Item -LiteralPath $eboot -Destination (Join-Path $stage 'eboot.bin')
Copy-Item -LiteralPath $sceSys -Destination $stage -Recurse

$assetsOrigen = Join-Path $root 'assets'
if (Test-Path -LiteralPath $assetsOrigen) {
    $ficherosAssets = Get-ChildItem -LiteralPath $assetsOrigen -Recurse -File |
        Where-Object { $_.Name -ne '.gitkeep' }
    if ($ficherosAssets) {
        $destinoAssets = Join-Path $stage 'assets'
        New-Item -ItemType Directory -Force -Path $destinoAssets | Out-Null
        Copy-Item -Path (Join-Path $assetsOrigen '*') -Destination $destinoAssets -Recurse -Force
        Write-Host "  assets: $($ficherosAssets.Count) ficheros"
    } else {
        Write-Host "  assets/ vacio: el PKG no incluira recursos del juego"
    }
} else {
    Write-Host "  assets/ no existe: el PKG no incluira recursos del juego"
}

Write-Step "Generando .gp4"

$gp4 = Join-Path $stage 'SaekoPS4.gp4'
& $python (Join-Path $root 'tools\make_gp4.py') --root $stage --out $gp4 `
    --content-id 'UP0000-CUSA00000_00-SA3K0PS4PORT0001'
Assert-Exito "make_gp4.py"

Write-Step "Empaquetando PKG"

Push-Location $stage
try {
    & $pkgTool pkg_build 'SaekoPS4.gp4' '.'
    Assert-Exito "PkgTool pkg_build"
} finally {
    Pop-Location
}

$pkgGenerado = Get-ChildItem -LiteralPath $stage -Filter '*.pkg' |
    Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $pkgGenerado) {
    throw "PkgTool no genero ningun .pkg en $stage"
}
$pkgFinal = Join-Path $buildDir 'SaekoPS4.pkg'
Move-Item -LiteralPath $pkgGenerado.FullName -Destination $pkgFinal -Force

Write-Step "OK"
Write-Host "  ELF    : $elf"
Write-Host "  EBOOT  : $eboot"
Write-Host "  PKG    : $pkgFinal ($([math]::Round((Get-Item $pkgFinal).Length / 1MB, 2)) MB)"
