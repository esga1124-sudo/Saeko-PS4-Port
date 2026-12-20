#!/usr/bin/env python3
"""
prepare_assets.py - Limpia `extracted_assets/` y prepara `assets/` para el PKG.

`extracted_assets/` es la extraccion en bruto del ejecutable original (incluye
restos de desarrollo del autor). `assets/` es el arbol limpio que se empaqueta
en el PKG y que el port carga desde `/app0/assets/...`.

Este script:
  - copia `extracted_assets/full_cmp/**` -> `assets/full_cmp/**`,
  - excluye restos de desarrollo (*.rb, *.sh, `scripts/prototype/**`,
    `.gitkeep`) que no forman parte del juego,
  - conserva intactos PNG, OGG, CSV y JSON (no recompila ni convierte nada),
  - verifica que esten los ficheros clave del juego,
  - escribe un informe con conteos y tamanos en `tools/assets_report.json`.

Uso:
    python tools/prepare_assets.py                # extrae -> assets/
    python tools/prepare_assets.py --dry-run      # solo informe, no copia
    python tools/prepare_assets.py --keep-leftovers
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
from collections import Counter

#: Extensiones de restos de desarrollo que nunca deben llegar al PKG.
SUFIJOS_EXCLUIDOS = (".rb", ".sh", ".gitkeep", ".ds_store", ".lnk")

#: Directorios de restos de desarrollo (rutas relativas a full_cmp/).
DIRS_EXCLUIDOS = ("scripts/prototype",)

#: Ficheros que deben existir en el arbol final para que el port funcione.
IMPRESCINDIBLES = (
    "images/cakes/desk-down/config.json",
    "images/cakes/desk-down/bg/normal/normal_0000.png",
    "scripts/prod/en/basic/prologue.csv",
    "scripts/prod/en/day_1.csv",
    "scripts/prod/en/ui.csv",
    "scripts/prod/ja/day_1.csv",
    "data/initial.json",
    "data/musics.csv",
    "musics/day/ration.ogg",
    "fx/sukebo_jump.ogg",
    "images/title/gamelogo/logo_0000.png",
)


def _raiz_proyecto() -> str:
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _excluido(rel: str) -> bool:
    """True si la ruta relativa (con '/') es un resto de desarrollo."""
    if rel.lower().endswith(SUFIJOS_EXCLUIDOS):
        return True
    for directorio in DIRS_EXCLUIDOS:
        if rel == directorio or rel.startswith(directorio + "/"):
            return True
    return False


def recolectar(origen: str, keep_leftovers: bool) -> tuple[list[str], list[str]]:
    """Devuelve (rutas_a_copiar, rutas_excluidas) relativas a full_cmp/."""
    incluidas: list[str] = []
    excluidas: list[str] = []
    for directorio, _subdirs, ficheros in os.walk(origen):
        for nombre in ficheros:
            completo = os.path.join(directorio, nombre)
            rel = os.path.relpath(completo, origen).replace("\\", "/")
            if not keep_leftovers and _excluido(rel):
                excluidas.append(rel)
                continue
            incluidas.append(rel)
    incluidas.sort()
    excluidas.sort()
    return incluidas, excluidas


def main(argv: list[str] | None = None) -> int:
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except (AttributeError, ValueError):
            pass

    raiz = _raiz_proyecto()
    parser = argparse.ArgumentParser(description="Prepara assets/ para el PKG")
    parser.add_argument("--src", default=os.path.join(raiz, "extracted_assets", "full_cmp"))
    parser.add_argument("--dst", default=os.path.join(raiz, "assets", "full_cmp"))
    parser.add_argument("--report", default=os.path.join(raiz, "tools", "assets_report.json"))
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--keep-leftovers", action="store_true",
                        help="copia tambien .rb/.sh/scripts/prototype (no recomendado)")
    args = parser.parse_args(argv)

    origen = os.path.abspath(args.src)
    destino = os.path.abspath(args.dst)
    if not os.path.isdir(origen):
        raise SystemExit(f"no existe el arbol extraido: {origen}\n"
                         "Ejecuta antes: python tools/extract_assets.py")

    incluidas, excluidas = recolectar(origen, args.keep_leftovers)
    if not incluidas:
        raise SystemExit(f"no hay ficheros que copiar en {origen}")

    # Conteos previos.
    por_rama: Counter = Counter()
    bytes_rama: Counter = Counter()
    por_ext: Counter = Counter()
    total_bytes = 0
    for rel in incluidas:
        completo = os.path.join(origen, *rel.split("/"))
        tam = os.path.getsize(completo)
        total_bytes += tam
        partes = rel.split("/")
        rama = "/".join(partes[:2]) if len(partes) > 2 else "/".join(partes[:2])
        por_rama[rama] += 1
        bytes_rama[rama] += tam
        ext = os.path.splitext(rel)[1].lower() or "(sin extension)"
        por_ext[ext] += 1

    # Comprobacion de ficheros imprescindibles (en el origen ya filtrado).
    incluidas_set = set(incluidas)
    faltan = [r for r in IMPRESCINDIBLES if r not in incluidas_set]

    lenguajes = sorted({p.split("/")[2] for p in incluidas
                        if p.startswith("scripts/prod/") and p.count("/") > 3})

    print(f"[prepare_assets] origen : {origen}")
    print(f"[prepare_assets] destino: {destino}")
    print(f"[prepare_assets] ficheros: {len(incluidas)} "
          f"({total_bytes / (1024 * 1024):.1f} MiB)")
    print(f"[prepare_assets] excluidos (restos): {len(excluidas)}")
    if faltan:
        print("[prepare_assets] AVISO: faltan ficheros imprescindibles:", file=sys.stderr)
        for r in faltan:
            print(f"    - {r}", file=sys.stderr)

    if not args.dry_run:
        # Reconstruccion limpia del subarbol para no dejar ficheros obsoletos.
        if os.path.isdir(destino):
            shutil.rmtree(destino)
        copiados = 0
        for rel in incluidas:
            src = os.path.join(origen, *rel.split("/"))
            dst = os.path.join(destino, *rel.split("/"))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            copiados += 1
        print(f"[prepare_assets] copiados: {copiados}")

        # Verificacion final sobre el destino.
        faltan_dst = [r for r in IMPRESCINDIBLES
                      if not os.path.isfile(os.path.join(destino, *r.split("/")))]
        if faltan_dst:
            raise SystemExit("copia incompleta; faltan: " + ", ".join(faltan_dst))

    informe = {
        "source": origen,
        "destination": destino,
        "files": len(incluidas),
        "bytes": total_bytes,
        "excluded_files": len(excluidas),
        "excluded_sample": excluidas[:50],
        "by_branch": [
            {"branch": rama, "files": por_rama[rama], "bytes": bytes_rama[rama]}
            for rama in sorted(por_rama, key=lambda r: -por_rama[r])
        ],
        "by_extension": [
            {"ext": ext, "files": por_ext[ext]}
            for ext in sorted(por_ext, key=lambda e: -por_ext[e])
        ],
        "languages": lenguajes,
        "missing_required": faltan,
        "dry_run": bool(args.dry_run),
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.report)), exist_ok=True)
    with open(args.report, "w", encoding="utf-8") as fh:
        json.dump(informe, fh, indent=2, ensure_ascii=False)
    print(f"[prepare_assets] informe : {args.report}")

    if faltan:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())