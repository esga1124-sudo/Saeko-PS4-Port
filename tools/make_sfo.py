#!/usr/bin/env python3
"""
make_sfo.py - Genera `sce_sys/param.sfo` (formato SFO v1.1) para el PKG de PS4.

AGENTS.md (2.6) exige que el param.sfo se genere con un script de `tools/` y
que incluya CONTENT_ID valido, TITLE, TITLE_ID, APP_TYPE=1 y CATEGORY=gd.
Se implementa el formato directamente para no depender de PkgTool.Core y poder
versionar el resultado.

Formato SFO (PSF) v1.1:
    cabecera:
        u32 magic      = 0x46535000  ("\\0PSF")
        u32 version    = 0x00000101
        u32 key_table  (offset desde el inicio)
        u32 data_table (offset desde el inicio)
        u32 num_entries
    entrada (16 bytes):
        u16 key_offset (dentro de la tabla de claves)
        u16 data_fmt   (0x0204 UTF-8, 0x0404 int32)
        u32 data_len
        u32 data_max_len
        u32 data_offset (dentro de la tabla de datos)
    tabla de claves: claves ASCII terminadas en NUL
    tabla de datos: valores alineados a 4 bytes

Uso:
    python tools/make_sfo.py                      # escribe sce_sys/param.sfo
    python tools/make_sfo.py --out otro.sfo --title "..." --content-id "..."
"""

from __future__ import annotations

import argparse
import os
import re
import struct
import sys

SFO_MAGIC = 0x46535000  # b"\0PSF"
SFO_VERSION = 0x00000101
FMT_UTF8 = 0x0204
FMT_INT32 = 0x0404

#: Valores por defecto del proyecto (ver AGENTS.md 2.6).
TITULO_POR_DEFECTO = "SAEKO: Giantess Dating Sim"
TITLE_ID_POR_DEFECTO = "CUSA00000"
CONTENT_ID_POR_DEFECTO = "UP0000-CUSA00000_00-SA3K0PS4PORT0001"
VERSION_POR_DEFECTO = "01.00"


def _entrada_texto(clave: str, valor: str) -> tuple[str, int, bytes]:
    datos = valor.encode("utf-8") + b"\x00"
    return clave, FMT_UTF8, datos


def _entrada_entero(clave: str, valor: int) -> tuple[str, int, bytes]:
    return clave, FMT_INT32, struct.pack("<i", valor)


def construir_sfo(entradas: list[tuple[str, int, bytes]]) -> bytes:
    """Serializa una lista (clave, formato, datos) a un blob SFO."""
    entradas = sorted(entradas, key=lambda e: e[0])
    num = len(entradas)

    cabecera = 20
    tabla_entradas = 16 * num

    # Tabla de claves.
    clave_offset = cabecera + tabla_entradas
    tabla_claves = bytearray()
    offsets_clave: list[int] = []
    for clave, _, _ in entradas:
        offsets_clave.append(len(tabla_claves))
        tabla_claves += clave.encode("ascii") + b"\x00"

    # Tabla de datos, alineada a 4.
    inicio_datos = (clave_offset + len(tabla_claves) + 3) & ~3
    tabla_datos = bytearray()
    registros: list[tuple[int, int, int, int, int]] = []
    for (clave, fmt, datos), off_clave in zip(entradas, offsets_clave):
        # El data_offset de cada entrada es relativo al inicio de la tabla de
        # datos (no al inicio del fichero).
        posicion = len(tabla_datos)
        registros.append((off_clave, fmt, len(datos), len(datos), posicion))
        tabla_datos += datos
        tabla_datos += b"\x00" * ((-len(tabla_datos)) % 4)

    salida = bytearray()
    salida += struct.pack("<IIIII", SFO_MAGIC, SFO_VERSION, clave_offset,
                          inicio_datos, num)
    for off_clave, fmt, largo, maximo, posicion in registros:
        salida += struct.pack("<HHIII", off_clave, fmt, largo, maximo, posicion)
    salida += tabla_claves
    salida += b"\x00" * (inicio_datos - len(salida))
    salida += tabla_datos
    return bytes(salida)


def leer_sfo(blob: bytes) -> dict:
    """Parser minimo para verificar el fichero generado."""
    magic, version, clave_off, datos_off, num = struct.unpack_from("<IIIII", blob, 0)
    if magic != SFO_MAGIC:
        raise ValueError(f"magic inesperada: {magic:#x}")
    campos = {}
    for i in range(num):
        off_clave, fmt, largo, maximo, posicion = struct.unpack_from(
            "<HHIII", blob, 20 + i * 16)
        fin = blob.find(b"\x00", clave_off + off_clave)
        clave = blob[clave_off + off_clave:fin].decode("ascii")
        datos = blob[datos_off + posicion:datos_off + posicion + largo]
        if fmt == FMT_INT32:
            valor = struct.unpack("<i", datos.ljust(4, b"\x00")[:4])[0]
        else:
            valor = datos.rstrip(b"\x00").decode("utf-8", "replace")
        campos[clave] = valor
    return campos


def main(argv: list[str] | None = None) -> int:
    aqui = os.path.dirname(os.path.abspath(__file__))
    raiz = os.path.dirname(aqui)

    parser = argparse.ArgumentParser(description="Genera sce_sys/param.sfo")
    parser.add_argument("--out", default=os.path.join(raiz, "sce_sys", "param.sfo"))
    parser.add_argument("--title", default=TITULO_POR_DEFECTO)
    parser.add_argument("--title-id", default=TITLE_ID_POR_DEFECTO)
    parser.add_argument("--content-id", default=CONTENT_ID_POR_DEFECTO)
    parser.add_argument("--version", default=VERSION_POR_DEFECTO)
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args(argv)

    # Validaciones exigidas por AGENTS.md 2.6:
    #   XXXXXX-YYYYYYYYY_00-ZZZZZZZZZZZZZZZZ  (36 caracteres)
    m = re.fullmatch(r"([A-Z0-9]{6})-([A-Z0-9]{9})_([0-9]{2})-([A-Z0-9]{16})",
                     args.content_id)
    if not m:
        raise SystemExit(
            f"CONTENT_ID invalido: {args.content_id!r} "
            "(esperado XXXXXX-YYYYYYYYY_00-<16 alfanumericos en mayusculas>)")
    if m.group(2) != args.title_id:
        raise SystemExit(
            f"TITLE_ID {args.title_id!r} no coincide con el CONTENT_ID {m.group(2)!r}")

    entradas = [
        _entrada_entero("APP_TYPE", 1),
        _entrada_texto("APP_VER", args.version),
        _entrada_entero("ATTRIBUTE", 0),
        _entrada_texto("CATEGORY", "gd"),
        _entrada_texto("CONTENT_ID", args.content_id),
        _entrada_texto("NP_COMMUNICATION_ID", "NPWR00000_00"),
        _entrada_entero("DOWNLOAD_DATA_SIZE", 0),
        _entrada_entero("SYSTEM_VER", 0),
        _entrada_texto("TITLE", args.title),
        _entrada_texto("TITLE_ID", args.title_id),
        _entrada_texto("VERSION", args.version),
    ]

    blob = construir_sfo(entradas)

    # Verificacion de ida y vuelta antes de escribir.
    campos = leer_sfo(blob)
    assert campos["TITLE"] == args.title
    assert campos["CONTENT_ID"] == args.content_id
    assert campos["APP_TYPE"] == 1
    assert campos["CATEGORY"] == "gd"

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "wb") as fh:
        fh.write(blob)

    if not args.quiet:
        print(f"[make_sfo] {args.out}: {len(blob)} bytes, {len(entradas)} campos")
        for clave in sorted(campos):
            print(f"[make_sfo]   {clave} = {campos[clave]!r}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
