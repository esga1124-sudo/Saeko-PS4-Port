#!/usr/bin/env python3
"""
make_icon.py - Genera `sce_sys/icon0.png` (512x512) para el PKG de PS4.

Compone el icono a partir de arte ya extraido del ejecutable original:
  - fondo:  full_cmp/images/cakes/title/bg/normal/bg_0000.png (320x180)
  - logo:   full_cmp/images/title/gamelogo/logo_0000.png (460x160 RGBA)

Si los assets no estan extraidos, crea un icono de reserva con un degradado
para que `build.ps1` no se detenga. Requiere Pillow.

Uso:
    python tools/make_icon.py                          # -> sce_sys/icon0.png
    python tools/make_icon.py --out otra.png --size 512
"""

from __future__ import annotations

import argparse
import os
import sys

try:
    from PIL import Image, ImageEnhance
except ImportError:  # pragma: no cover
    print("[make_icon] ERROR: falta Pillow (pip install pillow)", file=sys.stderr)
    raise SystemExit(2)

#: Arte de origen dentro de extracted_assets/.
FONDO_POR_DEFECTO = "full_cmp/images/cakes/title/bg/normal/bg_0000.png"
LOGO_POR_DEFECTO = "full_cmp/images/title/gamelogo/logo_0000.png"


def cubrir(imagen: Image.Image, lado: int) -> Image.Image:
    """Escala la imagen para cubrir un cuadrado lado x lado y lo recorta."""
    ancho, alto = imagen.size
    factor = max(lado / ancho, lado / alto)
    redimensionada = imagen.resize(
        (max(1, round(ancho * factor)), max(1, round(alto * factor))),
        Image.LANCZOS)
    izquierda = (redimensionada.width - lado) // 2
    arriba = (redimensionada.height - lado) // 2
    return redimensionada.crop((izquierda, arriba,
                                izquierda + lado, arriba + lado))


def reserva(lado: int) -> Image.Image:
    """Icono de emergencia si no hay assets extraidos."""
    from PIL import ImageOps

    gradiente = Image.radial_gradient("L").resize((lado, lado))
    return ImageOps.colorize(gradiente, black=(10, 9, 14), white=(120, 40, 36)).convert("RGB")


def main(argv: list[str] | None = None) -> int:
    aqui = os.path.dirname(os.path.abspath(__file__))
    raiz = os.path.dirname(aqui)
    assets = os.path.join(raiz, "extracted_assets")

    parser = argparse.ArgumentParser(description="Genera sce_sys/icon0.png")
    parser.add_argument("--out", default=os.path.join(raiz, "sce_sys", "icon0.png"))
    parser.add_argument("--size", type=int, default=512)
    parser.add_argument("--fondo", default=FONDO_POR_DEFECTO)
    parser.add_argument("--logo", default=LOGO_POR_DEFECTO)
    args = parser.parse_args(argv)

    lado = args.size
    ruta_fondo = os.path.join(assets, *args.fondo.split("/"))
    ruta_logo = os.path.join(assets, *args.logo.split("/"))

    if os.path.isfile(ruta_fondo):
        fondo = Image.open(ruta_fondo).convert("RGB")
        icono = cubrir(fondo, lado)
        icono = ImageEnhance.Brightness(icono).enhance(0.55)
    else:
        print(f"[make_icon] aviso: falta {ruta_fondo}; usando fondo de reserva")
        icono = reserva(lado)

    if os.path.isfile(ruta_logo):
        logo = Image.open(ruta_logo).convert("RGBA")
        # Escala el logo al 88 % del ancho y lo centra.
        ancho_objetivo = int(lado * 0.88)
        factor = ancho_objetivo / logo.width
        logo = logo.resize((ancho_objetivo, max(1, round(logo.height * factor))),
                           Image.LANCZOS)
        x = (lado - logo.width) // 2
        y = (lado - logo.height) // 2
        icono = icono.convert("RGBA")
        icono.alpha_composite(logo, (x, y))
        icono = icono.convert("RGB")
    else:
        print(f"[make_icon] aviso: falta {ruta_logo}; icono sin logo")

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    icono.save(args.out, "PNG", optimize=True)
    print(f"[make_icon] {args.out}: {icono.width}x{icono.height}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
