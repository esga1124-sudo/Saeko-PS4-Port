# AGENTS.md - Proyecto Port de SAEKO para PS4 (OpenOrbis + SDL2)

Este archivo define el contexto, la estructura, el entorno de compilación y las reglas estrictas de desarrollo para portar/reconstruir el juego **SAEKO: Giantess Dating Sim** (originalmente en Go/Ebitengine) como aplicación homebrew nativa en PlayStation 4 usando OpenOrbis PS4 Toolchain y SDL2 en Windows.

## 1. Estructura del Proyecto

```text
SaekoPS4/
├── AGENTS.md                  <-- Instrucciones y contexto del agente (este archivo)
├── build.ps1                  <-- Script de compilación y empaquetado PKG para Windows
├── original/                  <-- Copia de los archivos originales de PC (saeko.exe, etc.)
├── tools/                     <-- Scripts en Python para extracción y análisis de assets
│   ├── FORMATS.md             <-- Documentación de formatos originales (ver § 3.5 y Anexo A)
│   ├── extract_assets.py      <-- Extractor de assets embebidos desde original/saeko.exe
│   ├── prepare_assets.py      <-- Limpieza de extracted_assets/ -> assets/full_cmp/
│   ├── analyze_scripts.py     <-- Analizador estadístico y de referencias de guiones CSV
│   ├── assets_report.json     <-- Inventario generado por prepare_assets.py (4 560 ficheros)
│   ├── scripts_report.json    <-- Especificación extraída de guiones CSV (54 tokens)
│   ├── make_sfo.py            <-- Generador de param.sfo (SFO v1.1)
│   ├── make_icon.py           <-- Generador de icon0.png 512x512
│   └── make_gp4.py            <-- Generador de .gp4 sin límite de argumentos (ver Anexo A.2)
├── extracted_assets/          <-- Recursos extraídos en bruto (PNG, OGG, JSON, CSV)
├── assets/                    <-- Recursos limpios y listos para empaquetar en PS4 (/app0/assets/)
│   └── full_cmp/fonts/        <-- Fuentes CJK/KR añadidas manualmente (cjk_font.ttc, kr_font.ttf)
├── src/                       <-- Código fuente C++ del port para PS4
│   ├── main.cpp               <-- Punto de entrada, bucle principal SDL2 y escalado 1080p
│   ├── assets.hpp/.cpp        <-- Carga de texturas (stb_image) y audio OGG (stb_vorbis) desde /app0/assets/
│   ├── csv_parser.hpp/.cpp    <-- Parser RFC 4180 para guiones y tablas CSV de SAEKO
│   ├── input.hpp/.cpp         <-- Mapeo de DualShock 4 (SDL_GameController / libScePad)
│   ├── text_renderer.hpp/.cpp <-- Renderizado de texto bitmap UTF-8 + soporte CJK/KR (stb_truetype)
│   ├── script_engine.hpp/.cpp <-- Intérprete de guiones CSV, flujo if/else/jump y estado de partida
│   ├── night_mode.hpp/.cpp    <-- Motor de novela visual y diálogos (fase de noche)
│   ├── day_mode.hpp/.cpp      <-- Lógica de gestión en el cajón y compositor cakes (fase de día)
│   ├── midnight_mode.hpp/.cpp <-- Minijuego sukebo / fase de medianoche (plataformas 360x480)
│   ├── phone_mode.hpp/.cpp    <-- Interfaz del móvil (360x480: news, mail, calls, objects) y modos auxiliares
│   ├── trophy_system.hpp/.cpp <-- Integración nativa de trofeos PS4 (libSceNpTrophy, 20 trofeos + Platino)
│   └── save_system.hpp/.cpp   <-- Persistencia atómica en /data/SaekoPS4/ (settings.json y save_slot0.json)
    (cabeceras stb_image.h / stb_vorbis.c / stb_truetype.h incluidas desde $env:OO_PS4_TOOLCHAIN\include\stb\)
├── sce_sys/                   <-- Metadatos obligatorios del PKG de PS4
│   ├── param.sfo              <-- Identificador, título y configuración de la aplicación
│   ├── icon0.png              <-- Icono de la aplicación (512x512 px)
│   ├── npbind.dat             <-- Vinculación TITLE_ID <-> NPCommID (NPWR00000_00)
│   ├── nptitle.dat            <-- Metadatos binarios de título NP (NPWR00000_00)
│   └── trophy/trophy00.trp    <-- Contenedor de trofeos PS4 validado en orbis-pub-trp.exe (0 errores)
└── build/                     <-- Archivos temporales de compilación
                                 (.o, .elf, eboot.bin, SaekoPS4.gp4, SaekoPS4.pkg)
Usa el código con precaución.
Notas sobre rutas internas del PKG:
• En el .gp4, los recursos deben referenciarse como assets/... (sin prefijo /app0/), porque /app0/ es el punto de montaje del PKG en tiempo de ejecución, no una carpeta física.
• En el código C++, sí se usa el prefijo /app0/assets/... para cargar los recursos.
• PkgTool resuelve orig_path de cada entrada del .gp4 relativo a la carpeta del propio .gp4; por eso el staging se hace en build/pkg_root y el .gp4 se genera apuntando a esa carpeta.

2. Entorno de Compilación en Windows

• Sistema Operativo: Windows (PowerShell).
• Variable de entorno del SDK: $env:OO_PS4_TOOLCHAIN (por defecto C:\OpenOrbis\PS4Toolchain). El build.ps1 debe fallar con mensaje claro si esta variable no está definida o la ruta no existe.
• Libc del toolchain: newlib (basado en FreeBSD 12), no musl. Todo el código debe ser compatible con newlib/POSIX.

2.1 Compilador

powershell
clang++ --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
        -nostdlib -nostdinc \
        -isystem "$env:OO_PS4_TOOLCHAIN\include" \
        -isystem "$env:OO_PS4_TOOLCHAIN\include\c++\v1" \
        -Isrc -O2 -std=c++17 \
        -D_POSIX_C_SOURCE=200809L \
        -DSDL_DISABLE_IMMINTRIN_H \
        -c src\main.cpp -o build\obj\main.o
Usa el código con precaución.
Los flags -nostdlib -nostdinc -isystem ... son obligatorios para usar las cabeceras de OpenOrbis y no las del host Windows.
⚠️ Condición conocida del toolchain (ver Anexo A.1): el resource-dir de clang apunta a una carpeta inexistente y falta mmintrin.h. SDL.h no compila sin ella. Se resuelve definiendo las macros que SDL ofrece antes de incluir SDL.h:
cpp
-DSDL_DISABLE_IMMINTRIN_H
Usa el código con precaución.
(o #define SDL_DISABLE_IMMINTRIN_H al inicio del .cpp que incluya SDL.h). No es un parche local: es una condición esperada de este toolchain.
Nota sobre newlib y stb_*: -D_POSIX_C_SOURCE=200809L es obligatorio en build.ps1 para que <time.h> exponga nanosleep (usado por <string>/<vector> de libc++). En assets.cpp, además, se definen STBI_NO_SIMD (evita emmintrin.h) y alloca (__builtin_alloca) antes de incluir <stb/stb_image.h> y <stb/stb_vorbis.c>.

2.2 Enlazador

powershell
ld.lld -m elf_x86_64 -pie --script "$env:OO_PS4_TOOLCHAIN\lib\link.x" \
       --eh-frame-hdr -z max-page-size=0x4000 \
       -L"$env:OO_PS4_TOOLCHAIN\lib" \
       -o build\SaekoPS4.elf \
       build\obj\main.o build\obj\assets.o build\obj\csv_parser.o build\obj\input.o \
       build\obj\text_renderer.o build\obj\script_engine.o build\obj\night_mode.o \
       build\obj\day_mode.o build\obj\midnight_mode.o build\obj\phone_mode.o \
       build\obj\trophy_system.o build\obj\save_system.o \
       -lc -lkernel -lc++ \
       -lSceUserService -lSceVideoOut -lSceAudioOut -lScePad -lSceSysmodule -lSceNpTrophy \
       -lSDL2
Usa el código con precaución.
📌 Lista de libs verificada contra el toolchain real (C:\OpenOrbis\PS4Toolchain). Las siguientes no existen en este entorno y no deben añadirse al enlace:
• SDL2_mixer, SDL2_ttf (solo hay SDL_ttf.h, sin .a)
• png, jpeg, z, tiff, webp
• ogg, vorbis, vorbisfile, FLAC, modplug, mpg123
• freetype, harfbuzz, bz2, brotli
En su lugar, se usan las cabeceras header-only ya presentes en $env:OO_PS4_TOOLCHAIN\include\stb\ (ver § 2.2.1) o implementaciones propias en C++. Si en el futuro se añade una lib nueva al toolchain, justificarla y actualizar esta sección.
Nota: la ruta exacta de link.x puede variar según la versión de OpenOrbis; verificar que exista en $env:OO_PS4_TOOLCHAIN\lib\link.x (también presente en $env:OO_PS4_TOOLCHAIN\link.x).

2.2.1 Librerías header-only (sustitutas de las libs ausentes)


Necesidad original	Lib ausente	Sustituto en $env:OO_PS4_TOOLCHAIN\include\stb\ o src/	Notas
Carga de imágenes (PNG/JPG)
	SDL2_image, png, jpeg, tiff, webp	stb_image.h	#define STB_IMAGE_IMPLEMENTATION en un .cpp (assets.cpp). Crea textura directamente desde surface RGBA32 sin copia intermedia.
Audio (OGG Vorbis)
	SDL2_mixer, ogg, vorbis, vorbisfile	stb_vorbis.c	Se decodifica a PCM y se reproduce con SDL_OpenAudioDevice (API de audio de SDL2, sin SDL_mixer).
Fuentes / Texto
	SDL2_ttf, freetype, harfbuzz	text_renderer.hpp/.cpp + stb_truetype.h	Renderizado bitmap integrado (ASCII/latino) + rasterización dinámica con caché de glifos para CJK/KR (cjk_font.ttc / kr_font.ttf).
FLAC / MP3 / MOD
	FLAC, mpg123, modplug	(sin sustituto)	Si el juego original los usa, convertir a OGG/stb_vorbis en el pipeline de tools/.
Compresión zlib
	z	(sin sustituto directo)	stb_image no necesita zlib externa. Si el juego usa zlib para algún formato propio, estudiar caso a caso.

Regla: #define STB_*_IMPLEMENTATION debe aparecer exactamente en un .cpp por cabecera, nunca en un .hpp ni en varios .cpp.

2.3 Librerías del sistema PS4


Librería	Propósito
-lc, -lkernel, -lc++
	Runtime base newlib / C++
-lSceVideoOut
	Salida de video
-lScePad
	Entrada de mandos (bajo nivel)
-lSceAudioOut
	Salida de audio
-lSceSysmodule
	Carga de módulos del sistema (NP_TROPHY, etc.)
-lSceUserService
	Obligatoria para que ScePad, SDL_GameController y NpTrophy funcionen
-lSceNpTrophy
	Registro de contexto y desbloqueo nativo de trofeos en PS4
-lSceSystemService
	Salida limpia / sceSystemServiceLoadExec
-lSceRtc
	Fechas para guardados


2.4 Herramientas del Toolchain (C:\OpenOrbis\PS4Toolchain\bin\windows)

• create-fself.exe: convierte el binario .elf en eboot.bin.
• create-gp4.exe: genera el manifiesto del paquete .gp4. Limitación conocida: solo acepta una lista de ficheros en un único argumento (límite de 32 767 caracteres), no recursiona directorios y su <rootdir> es fijo. Para los ~4 560 assets limpios del juego (4 597 en bruto) no sirve; usar tools/make_gp4.py (ver Anexo A.2).
• PkgTool.Core.exe: construye el instalador final SaekoPS4.pkg.

2.5 Orden de empaquetado (obligatorio)

1. Compilar todos los .cpp → .o.
2. Enlazar .o → build\SaekoPS4.elf.
3. create-fself.exe → build\eboot.bin.
4. Copiar sce_sys\ (incluyendo trophy\trophy00.trp, npbind.dat y nptitle.dat) y eboot.bin a una carpeta staging (build\pkg_root\).
5. Copiar assets\ a build\pkg_root\assets\ (sin prefijo /app0/).
6. tools/make_gp4.py → build\SaekoPS4.gp4 (referenciando pkg_root, con árbol de directorios completo).
7. PkgTool.Core.exe → SaekoPS4.pkg.
El staging en build\pkg_root no es opcional: PkgTool resuelve orig_path relativo a la carpeta del .gp4. Mantener el .gp4 dentro de build\pkg_root y los assets bajo build\pkg_root\assets\.

2.6 sce_sys/param.sfo y Trofeos (sce_sys/trophy/trophy00.trp)

param.sfo debe generarse con tools/make_sfo.py (SFO v1.1, validado por PkgTool) e incluir obligatoriamente:
• CONTENT_ID único con formato UP0000-CUSA00000_00-XXXXXXXXXXXXXXXX (16 caracteres alfanuméricos en mayúsculas en la parte final). Valor actual del proyecto: UP0000-CUSA00000_00-SA3K0PS4PORT0001.
• TITLE = SAEKO: Giantess Dating Sim
• TITLE_ID = CUSA00000 (debe coincidir con el CONTENT_ID).
• APP_TYPE = 1 (homebrew).
• CATEGORY = gd.
Sistema de trofeos (NPWR00000_00):
• sce_sys/trophy/trophy00.trp: contenedor TRP v3 validado con 0 errores en orbis-pub-trp.exe (TROPCONF.SFM sin etiqueta <trophy-set-version>, ICON0.PNG a 320×176 px, TROP000.PNG..TROP020.PNG a 240×240 px, y puntuación total ≥ 950 pts para juego con Platino).
• sce_sys/npbind.dat y sce_sys/nptitle.dat: vinculados al mismo NPWR00000_00.

3. Reglas Técnicas Estrictas para PS4


3.1 Sin APIs de Windows ni Go

Prohibido incluir <windows.h>, DirectX o dependencias de PC. Todo el código en src/ debe usar C++ estándar compatible con newlib/POSIX (FreeBSD 12) y las cabeceras de OpenOrbis / SDL2 (sin excepciones C++ ni RTTI).

3.2 Sistema de Archivos de PS4

Todos los recursos empaquetados (imágenes, audio, guiones, fuentes) deben cargarse usando rutas absolutas prefijadas con /app0/:
text
/app0/assets/sprites/saeko.png
Usa el código con precaución.
El guardado de partidas y progreso debe escribirse exclusivamente en /data/SaekoPS4/:
• Antes de escribir, verificar la existencia del directorio con stat().
• Si no existe, crearlo con mkdir("/data/SaekoPS4/", 0777) y manejar EEXIST como caso no-error.
• Utilizar escritura atómica (*.json.tmp + fflush + fclose + rename) para evitar partidas corruptas si el usuario cierra la aplicación desde el menú PS.
• No escribir nunca en /app0/ (es de solo lectura en runtime).

3.3 Pantalla y Escalado Pixel-Art

• Resolución de ventana/renderer: 1920×1080 con SDL_WINDOW_FULLSCREEN (y fallback automático a SDL_WINDOW_FULLSCREEN_DESKTOP).
• Resolución nativa del juego: definir como constantes en main.cpp:
cpp
constexpr int ANCHO_NATIVO = 1280;  // lienzo lógico base del juego original
constexpr int ALTO_NATIVO  = 720;   // alto lógico base del juego original
Usa el código con precaución.
Orden obligatorio de inicialización (el hint debe fijarse antes de crear el renderer):
cpp
SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0"); // nearest-neighbor, ANTES de crear renderer
SDL_Window*   win  = SDL_CreateWindow("SAEKO", 0, 0, 1920, 1080, SDL_WINDOW_FULLSCREEN);
if (!win) {
    win = SDL_CreateWindow("SAEKO", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                           ANCHO_NATIVO, ALTO_NATIVO, SDL_WINDOW_FULLSCREEN_DESKTOP);
}
SDL_Renderer* ren  = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
SDL_RenderSetLogicalSize(ren, ANCHO_NATIVO, ALTO_NATIVO);
Usa el código con precaución.

3.4 Controles DualShock 4

Mapeo mediante SDL_GameController (basado en posición física del botón, no en la etiqueta impresa en el mando PlayStation):

Acción	Botón SDL	Botón físico PS4
Confirmar / avanzar diálogo
	SDL_CONTROLLER_BUTTON_A	Cruz (✕)
Cancelar / volver
	SDL_CONTROLLER_BUTTON_B	Círculo (○)
Navegar opciones
	D-Pad / Stick izquierdo	D-Pad / Stick izquierdo
Mover cursor
	Stick izquierdo / D-Pad	Stick izquierdo / D-Pad

Nota cultural: el juego original es japonés y en Japón la convención es ○ = confirmar, ✕ = cancelar. Añadir un flag en configuración (CONFIRM_BUTTON / ConfirmCircle) para permitir invertir A/B sin recompilar.

3.5 Flujo de Trabajo del Agente

1. Antes de escribir lógica del juego, inspeccionar original/ con scripts en tools/ para extraer y documentar el formato exacto de textos, diálogos y sprites incrustados en saeko.exe. Documentar hallazgos en tools/FORMATS.md.
2. Tras cualquier modificación en src/ o assets/, ejecutar .\build.ps1 para verificar que la compilación, el enlazado y la generación de SaekoPS4.pkg finalizan sin errores.
3. No introducir dependencias nuevas sin justificar que están disponibles en OOSDK_Libraries y verificar que el .a/.h existe realmente en $env:OO_PS4_TOOLCHAIN; en caso contrario, usar header-only de $env:OO_PS4_TOOLCHAIN\include\stb\ o justificar la excepción.
4. Mantener el código de input aislado en input.cpp para que el cambio entre SDL_GameController y libScePad no afecte a day_mode/night_mode.
5. Si PowerShell bloquea build.ps1, ejecutar con powershell -ExecutionPolicy Bypass -File .\build.ps1.

Anexo A - Notas del toolchain verificado (2026-12)

Este anexo documenta el estado real del toolchain en la máquina de desarrollo y las decisiones tomadas a partir de él. Fuente: tools/FORMATS.md § Anexo A.

A.1 mmintrin.h ausente

• Síntoma: SDL.h falla al compilar porque el resource-dir de clang 16.0.6 apunta a una carpeta inexistente y no encuentra mmintrin.h.
• Solución: definir SDL_DISABLE_IMMINTRIN_H (y macros relacionadas que SDL documenta) antes de incluir SDL.h.
• Estado: aplicado en build.ps1 y en el/los .cpp que incluyen SDL.h. No requiere reinstalar el toolchain.

A.2 create-gp4.exe no sirve para el volumen real

• Limitaciones: una sola lista de argumentos (límite 32 767 chars), sin recursión de directorios, <rootdir> fijo.
• Síntoma con el juego completo: PkgTool falla con "Sequence contains no elements".
• Solución: tools/make_gp4.py genera el XML completo con el árbol de directorios (incluyendo sce_sys/trophy/trophy00.trp). Validado con empaquetado completo.

A.3 orig_path relativo al .gp4

• PkgTool resuelve orig_path de cada entrada relativo a la carpeta que contiene el .gp4.
• Consecuencia: staging obligatorio en build/pkg_root; el .gp4 se genera dentro de build/pkg_root y apunta a rutas relativas (eboot.bin, sce_sys/..., assets/...).

A.4 Build validado (pre-consola)

text
build/SaekoPS4.oelf  3,51 MB
build/SaekoPS4.elf   3,45 MB
build/eboot.bin      3,01 MB
build/SaekoPS4.pkg   ~395 MB (PARAM_SFO + ICON0_PNG + TROPHY00_TRP + /app0/assets/...)
Usa el código con precaución.
Validado en emulador: arranque del eboot.bin, carga de /app0/assets/..., entrada de mando, audio y empaquetado completo con trophy00.trp validado sin errores en orbis-pub-trp.exe. Pendiente de validar físicamente cuando se disponga de consola PS4.

4. Changelog

• 2026-12:
	• § 2.2: lista de enlazado reducida a las libs realmente presentes en el toolchain (SDL2 + libs Sce*). Eliminadas SDL2_mixer, SDL2_ttf, png, ogg, vorbis, freetype, etc.
	• § 2.2.1: nueva sección con la tabla de sustitutos header-only (stb_image, stb_vorbis, stb_truetype).
	• § 2.1: documentada la condición de mmintrin.h y la macro SDL_DISABLE_IMMINTRIN_H.
	• § 2.5: paso 6 cambiado de create-gp4.exe a tools/make_gp4.py; añadida nota de staging obligatorio.
	• § 2.6: fijado el CONTENT_ID actual del proyecto.
	• § 3.5: regla 3 endurecida (verificar que el .a/.h existe antes de añadir dependencia).
	• § 1: árbol actualizado (tools/FORMATS.md, make_*.py).
	• Anexo A: nuevo, con el estado real del toolchain y el build validado.
• 2026-12 (Fase 2: pasos 1–4 completados):
	• § 1: actualizados los árboles de tools/ (prepare_assets.py, analyze_scripts.py, assets_report.json, scripts_report.json) y src/ (incluyendo day_mode.hpp/.cpp y el uso directo de $env:OO_PS4_TOOLCHAIN\include\stb\).
	• § 2.1 / § 2.2: documentados -D_POSIX_C_SOURCE=200809L (para nanosleep en newlib/libc++), STBI_NO_SIMD / __builtin_alloca en assets.cpp, y la lista de enlazado real de build.ps1.
	• tools/FORMATS.md: añadidas secciones 5.3–5.6 con la especificación cerrada de los 54 tokens CSV y reglas de resolución de rutas para PS4.
	• src/: implementados csv_parser, assets, input, text_renderer, script_engine, night_mode y day_mode.
• 2026-12 (Fase 2: guardado, settings y validación en emulador):
	• src/save_system.hpp/.cpp: implementado sistema de guardado y configuración en /data/SaekoPS4/ (stat() + mkdir(..., 0777) manejando EEXIST), con settings.json (ConfirmCircle, volúmenes, idioma, velocidad de texto, fondo de diálogo) y save_slot0.json (GameState completo + script_path + skit), integrado con autoguardado y Continue en main.cpp.
• 2026-12 (Fase 2: minijuego sukebo / medianoche):
	• src/midnight_mode.hpp/.cpp: implementado minijuego de plataformas 360×480 (data/sukebo/normal.json e index.json, colisiones 2D, obstáculos, flores/papeles, 3 vidas, audio fx/sukebo_*.ogg y estados Title/StageClear/GameOver).
	• src/night_mode.hpp/.cpp y src/main.cpp: conectado goto,midnight,... hacia MidnightMode y transición automática al día siguiente al completar la fase.
• 2026-12 (Fase 2: móvil, modos auxiliares y trofeos PS4):
	• src/phone_mode.hpp/.cpp: implementado sistema del móvil en área 360×480 (news.csv, received_box.csv, incoming_calls.csv, objects.csv), textos localizados desde ui.csv y modos auxiliares (novelpages.csv / intro, preface, endroll con staffs.csv/staffs-stove.csv).
	• src/trophy_system.hpp/.cpp: implementado sistema nativo de trofeos PS4 con -lSceNpTrophy mapeando los 20 logros originales + Platino (NPWR00000_00).
• 2026-12-17 (Blindaje pre-consola real y validación de trophy00.trp):
	• src/assets.cpp: añadido límite máximo de caché VRAM (350 texturas), eliminada la copia intermedia SDL_ConvertSurfaceFormat en load_texture y añadido contador de seguridad (safety_loops < 16) en mix_audio.
	• src/text_renderer.cpp y src/main.cpp: corregido get_cjk_glyph para no cachear glifos sin textura cuando renderer == nullptr, añadida limpieza de texturas (assets.clear_textures()) en transiciones de escena, liberación limpia con TextRenderer::shutdown() al salir y activación de SDL_WINDOW_FULLSCREEN (con fallback a SDL_WINDOW_FULLSCREEN_DESKTOP).
	• src/save_system.cpp: implementada escritura atómica (*.json.tmp + fflush + fclose + rename) en /data/SaekoPS4/.
	• sce_sys/trophy/trophy00.trp: corregido esquema XML de TROPCONF.SFM (eliminada etiqueta <trophy-set-version> no soportada), redimensionados iconos (ICON0.PNG a 320×176 px y TROP000.PNG..TROP020.PNG a 240×240 px), ajustada puntuación base ≥ 950 pts y validado con 0 errores en orbis-pub-trp.exe, recompilando SaekoPS4.pkg final.