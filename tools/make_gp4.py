#!/usr/bin/env python3
"""
make_gp4.py - Genera el proyecto `.gp4` (XML) para PkgTool sin límite de argumentos.

`create-gp4.exe` del toolchain recibe la lista de ficheros como un único
argumento `-files "a b c ..."`. Con los ~4.600 assets del juego eso supera el
límite de línea de comandos de Windows (32 767 caracteres) y además su
`<rootdir>` es una plantilla fija, así que PkgTool falla con "Sequence contains
no elements" cuando un fichero cuelga de un directorio que no está declarado.

Este script replica el XML que produce create-gp4 pero:
  - recorre un directorio raíz y lista todos los ficheros (sin límite),
  - construye el árbol `<rootdir>` completo con cada directorio padre,
  - escapa correctamente rutas con caracteres XML.

`orig_path` se escribe relativo a la ubicación del `.gp4` (PkgTool resuelve así
los ficheros de origen), por lo que el `.gp4` debe generarse en la raíz de la
carpeta que contiene `eboot.bin`, `sce_sys/` y `assets/`.

Uso:
    python tools/make_gp4.py --root build/pkg_root --out build/SaekoPS4.gp4 \
        --content-id UP0000-CUSA00000_00-SA3K0PS4PORT0001
"""

from __future__ import annotations

import argparse
import datetime
import os
import sys
import xml.etree.ElementTree as ET

CONTENT_ID_POR_DEFECTO = "UP0000-CUSA00000_00-SA3K0PS4PORT0001"
PASSCODE_POR_DEFECTO = "0" * 32
GP4_VERSION = "1000"

#: Ficheros auxiliares que nunca deben empaquetarse.
EXCLUIDOS = {".gitkeep", ".DS_Store", "Thumbs.db"}


def _esc(texto: str) -> str:
    return (texto.replace("&", "&amp;").replace("<", "&lt;")
            .replace(">", "&gt;").replace('"', "&quot;"))


def _listar(raiz: str, base: str) -> list[str]:
    """Rutas relativas (con '/') de todos los ficheros bajo `raiz`."""
    rutas = []
    for directorio, _subdirs, ficheros in os.walk(os.path.join(raiz, base)):
        for nombre in ficheros:
            if nombre in EXCLUIDOS:
                continue
            completo = os.path.join(directorio, nombre)
            relativo = os.path.relpath(completo, raiz).replace("\\", "/")
            rutas.append(relativo)
    return sorted(rutas)


def _arbol_dirs(rutas: list[str]) -> dict:
    """Construye el árbol de directorios padre de todas las rutas."""
    raiz: dict = {}
    for ruta in rutas:
        partes = ruta.split("/")[:-1]
        nodo = raiz
        for parte in partes:
            nodo = nodo.setdefault(parte, {})
    return raiz


def _emitir_dirs(arbol: dict, profundidad: int) -> list[str]:
    lineas = []
    sangria = "\t" * profundidad
    for nombre in sorted(arbol):
        hijos = arbol[nombre]
        if hijos:
            lineas.append(f'{sangria}<dir targ_name="{_esc(nombre)}">')
            lineas.extend(_emitir_dirs(hijos, profundidad + 1))
            lineas.append(f"{sangria}</dir>")
        else:
            lineas.append(f'{sangria}<dir targ_name="{_esc(nombre)}" />')
    return lineas


def generar_gp4(raiz: str, content_id: str, passcode: str) -> str:
    rutas = _listar(raiz, ".")
    if not rutas:
        raise SystemExit(f"no hay ficheros que empaquetar en {raiz}")
    if "sce_sys/param.sfo" not in rutas:
        raise SystemExit("falta sce_sys/param.sfo en la raíz del empaquetado")
    if "eboot.bin" not in rutas:
        raise SystemExit("falta eboot.bin en la raíz del empaquetado")

    arbol = _arbol_dirs(rutas)
    ahora = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")

    lineas = [
        '<?xml version="1.0"?>',
        '<psproject xmlns:xsd="http://www.w3.org/2001/XMLSchema" '
        'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
        f'fmt="gp4" version="{GP4_VERSION}">',
        "\t<volume>",
        "\t\t<volume_type>pkg_ps4_app</volume_type>",
        "\t\t<volume_id>PS4VOLUME</volume_id>",
        f"\t\t<volume_ts>{ahora}</volume_ts>",
        f'\t\t<package content_id="{_esc(content_id)}" '
        f'passcode="{passcode}" storage_type="digital50" app_type="full" />',
        '\t\t<chunk_info chunk_count="1" scenario_count="1">',
        "\t\t\t<chunks>",
        '\t\t\t\t<chunk id="0" layer_no="0" label="Chunk #0" />',
        "\t\t\t</chunks>",
        '\t\t\t<scenarios default_id="0">',
        '\t\t\t\t<scenario id="0" type="sp" initial_chunk_count="1" '
        'label="Scenario #0">0</scenario>',
        "\t\t\t</scenarios>",
        "\t\t</chunk_info>",
        "\t</volume>",
        '\t<files img_no="0">',
    ]
    for ruta in rutas:
        lineas.append(f'\t\t<file targ_path="{_esc(ruta)}" '
                      f'orig_path="{_esc(ruta)}" />')
    lineas.append("\t</files>")
    lineas.append("\t<rootdir>")
    lineas.extend(_emitir_dirs(arbol, 2))
    lineas.append("\t</rootdir>")
    lineas.append("</psproject>")
    return "\n".join(lineas) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Genera un .gp4 para PkgTool")
    parser.add_argument("--root", required=True,
                        help="carpeta que contiene eboot.bin, sce_sys y assets")
    parser.add_argument("--out", required=True, help="ruta del .gp4 a escribir")
    parser.add_argument("--content-id", default=CONTENT_ID_POR_DEFECTO)
    parser.add_argument("--passcode", default=PASSCODE_POR_DEFECTO)
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args(argv)

    raiz = os.path.abspath(args.root)
    if not os.path.isdir(raiz):
        raise SystemExit(f"no existe la carpeta raíz: {raiz}")

    xml = generar_gp4(raiz, args.content_id, args.passcode)

    # Verificación: el XML debe ser parseable y contener todos los ficheros.
    documentos = ET.fromstring(xml)
    ficheros = documentos.findall("./files/file")
    if len(ficheros) == 0:
        raise SystemExit("el .gp4 generado no contiene ficheros")

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(xml)

    if not args.quiet:
        print(f"[make_gp4] {args.out}: {len(ficheros)} ficheros, "
              f"{len(xml)} bytes de XML")
    return 0


if __name__ == "__main__":
    sys.exit(main())
