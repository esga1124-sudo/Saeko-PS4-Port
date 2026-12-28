<img width="1920" height="1020" alt="Captura de pantalla 2026-12-20 212228" src="https://github.com/user-attachments/assets/6fbaff26-0e43-4324-86e9-01174535040e" />
<img width="1920" height="1020" alt="Captura de pantalla 2026-12-20 212106" src="https://github.com/user-attachments/assets/2ee66bda-1932-4e47-95b6-3603a9aaa440" />
<img width="1920" height="1020" alt="Captura de pantalla 2026-12-20 212156" src="https://github.com/user-attachments/assets/b8129721-f601-4f8a-a52e-93a0d28b28a9" />

# SAEKO: Giantess Dating Sim — Native PS4 Port (OpenOrbis + SDL2)

Native PlayStation 4 homebrew port of **SAEKO: Giantess Dating Sim** (originally built in Go/Ebitengine), reconstructed in C++17 using the OpenOrbis PS4 Toolchain and SDL2.

> **Legal Notice:** This repository contains **only** original C++ source code, asset extraction/analysis tools, and build scripts. No copyrighted game assets, binaries, or pre-built `.pkg` files are included. You must own a legal PC copy of the game (`saeko.exe` / `saeko_win64.exe`) to extract the assets and build your own package.

---

## Features

- **Full Game Modes**: Visual Novel (`night_mode`), Drawer & Layered Scene Composer (`day_mode`), *Sukebo* 2D Platformer Minigame (`midnight_mode`), and In-Game Cellphone (`phone_mode`).
- **Multi-Language Support**: Full UTF-8 support for English (`en`), Japanese (`ja`), Korean (`ko`), Simplified Chinese (`zh-cn`), and Traditional Chinese (`zh-tw`).
- **Native PS4 Trophies**: All 20 original achievements + Platinum trophy mapped via `libSceNpTrophy`.
- **DualShock 4 & Save System**: Native controller support (with Japanese `○`/`✕` confirm button swap option) and atomic save persistence in `/data/SaekoPS4/`.

---

## Option 1: Quick Build with Windows GUI Builder (Recommended)

If you want to build and validate your personal `.pkg` on Windows without setting up a C++ toolchain:

1. Download and extract **`SaekoBuilder-v1.1.zip`** from the [Releases](https://github.com "Saeko-PS4-Port Releases") page.
2. Run **`SaekoBuilder.exe`**.
3. Click **"Select Game Folder & Build .PKG"** and choose your original PC game directory containing `saeko_win64.exe`.
4. Wait for the tool to package and validate the files. Your ready-to-install `.pkg` will be generated inside the **`out/`** folder.

---

## Option 2: Build from Source (Developers)

### Requirements (Windows Build Environment)

1. **A legal PC copy** of *SAEKO: Giantess Dating Sim* (place it as `original/saeko.exe`; if your copy is named `saeko_win64.exe`, rename it to `saeko.exe`).
2. **OpenOrbis PS4 Toolchain** (`OO_PS4_TOOLCHAIN` environment variable configured, e.g., `C:\OpenOrbis\PS4Toolchain`).
3. **Python 3.10+** in `PATH` (for asset extraction and `.sfo`/`.gp4` generation).
4. **CJK/KR Fonts** *(optional, required only if playing in `ja`, `ko`, `zh-cn`, or `zh-tw`)*: place `cjk_font.ttc` and `kr_font.ttf` inside `assets/full_cmp/fonts/`.

### How to Build

1. Copy your legal `saeko.exe` into the `original/` folder.
2. Run the asset extraction and preparation scripts:
   ```powershell
   python tools/extract_assets.py
   python tools/prepare_assets.py
## Ensure sce_sys/ metadata/trophy files are present (or generated via tools/make_sfo.py and tools/make_icon.py as required by your build.ps1 setup), then compile and package SaekoPS4.pkg:powershell
```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1

3. The final installer will be generated at build/SaekoPS4.pkg (and staging files at build/pkg_root/ for emulator testing).

Testing & Compatibility

• shadPS4 Emulator: Tested and working (all game modes, audio, and saves).
• Real PS4 Hardware: Untested (I do not own a jailbroken PS4 console). If you build and test SaekoPS4.pkg on real hardware (e.g., FW 9.00 / 11.00), please open an Issue to report compatibility, trophy behavior, or any bugs!

Credits

• Original Game: SAFE HAVN STUDIO / HYPER REAL.
• PS4 Port & Reverse Engineering: Built with OpenOrbis PS4 Toolchain, SDL2, and stb libraries.
