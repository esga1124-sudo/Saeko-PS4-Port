#!/usr/bin/env python3
"""
extract_assets.py - Analisis y extraccion de los assets incrustados en saeko.exe
================================================================================

SAEKO: Giantess Dating Sim es un juego Go/Ebitengine. Todos los recursos viven
dentro del ejecutable mediante `//go:embed` (un `embed.FS`). Este script:

  1. Parsea el PE (secciones, ImageBase, RVA <-> offset).
  2. Lee la build info de Go (version, modulo, dependencias) incrustada en el
     binario.
  3. Localiza la tabla de nombres del `embed.FS`: el blob de cadenas donde Go
     concatena las rutas de todos los ficheros embebidos (prefijo `full_cmp/`).
  4. Localiza la tabla de registros `embed.FS` ({name string, data string,
     hash [16]byte}) que empareja cada nombre con su puntero y longitud reales
     dentro de la imagen.
  5. Valida cada payload segun su extension (firma PNG/OGG/JSON/CSV/...), de
     modo que nunca se escribe basura, y lo extrae conservando el arbol de
     rutas original en `extracted_assets/`.
  6. Carvea los PNG/OGG que aparezcan en el binario y no esten cubiertos por la
     tabla (red de seguridad), dejandolos en `extracted_assets/_carved/`.
  7. Escribe un manifiesto (`extracted_assets/manifest.json`) y un informe
     detallado (`tools/extraction_report.json`) con estadisticas, dimensiones
     de imagenes, duraciones de audio y estructura de los CSV/JSON: la materia
     prima de `tools/FORMATS.md`.

Uso:
    python tools/extract_assets.py                 # analiza y extrae
    python tools/extract_assets.py --analyze-only  # solo informe, sin escribir
    python tools/extract_assets.py --exe ruta.exe --out carpeta

No requiere dependencias externas (numpy es opcional y solo acelera el escaneo).
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import os
import re
import struct
import sys
from collections import Counter, defaultdict

# ---------------------------------------------------------------------------
# Constantes del formato
# ---------------------------------------------------------------------------

PE_SIGNATURE = b"PE\x00\x00"
GO_BUILDINFO_MAGIC = b"\xff Go buildinf:"
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
OGG_CAPTURE = b"OggS"
ASSET_PREFIX = b"full_cmp/"

#: extensiones cuyo payload es texto y por tanto se validan como UTF-8.
TEXT_EXTS = {
    ".json", ".csv", ".txt", ".xml", ".ini", ".cfg", ".md",
    ".glsl", ".frag", ".vert", ".tmx", ".tsx", ".yaml", ".yml",
}

#: extensiones binarias con firma conocida.
BINARY_SIGS = {
    ".png": [PNG_SIGNATURE],
    ".ogg": [OGG_CAPTURE],
    ".jpg": [b"\xff\xd8\xff"],
    ".jpeg": [b"\xff\xd8\xff"],
    ".wav": [b"RIFF"],
    ".mp3": [b"ID3", b"\xff\xfb", b"\xff\xf3", b"\xff\xf2"],
    ".flac": [b"fLaC"],
    ".ttf": [b"\x00\x01\x00\x00", b"true", b"ttcf"],
    ".otf": [b"OTTO"],
    ".woff": [b"wOFF"],
    ".woff2": [b"wOF2"],
    ".zip": [b"PK\x03\x04"],
}


# ---------------------------------------------------------------------------
# Utilidades binarias
# ---------------------------------------------------------------------------

def u16(buf: bytes, off: int) -> int:
    return struct.unpack_from("<H", buf, off)[0]


def u32(buf: bytes, off: int) -> int:
    return struct.unpack_from("<I", buf, off)[0]


def u32be(buf: bytes, off: int) -> int:
    return struct.unpack_from(">I", buf, off)[0]


def u64(buf: bytes, off: int) -> int:
    return struct.unpack_from("<Q", buf, off)[0]


def human_bytes(n: int) -> str:
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024 or unit == "GB":
            return f"{n:.0f} {unit}" if unit == "B" else f"{n:.1f} {unit}"
        n /= 1024.0
    return f"{n:.1f} GB"


# ---------------------------------------------------------------------------
# PE
# ---------------------------------------------------------------------------

class Section:
    __slots__ = ("name", "virtual_address", "virtual_size", "raw_offset", "raw_size")

    def __init__(self, name: str, va: int, vsize: int, raw_off: int, raw_size: int):
        self.name = name
        self.virtual_address = va
        self.virtual_size = vsize
        self.raw_offset = raw_off
        self.raw_size = raw_size

    @property
    def end_rva(self) -> int:
        return self.virtual_address + max(self.virtual_size, self.raw_size)

    def __repr__(self) -> str:  # pragma: no cover - solo depuracion
        return f"<Section {self.name} RVA={self.virtual_address:#x} raw={self.raw_offset:#x}>"


class PEImage:
    """Vista minima de un PE32+ (x86-64) con conversion RVA <-> offset."""

    def __init__(self, data: bytes):
        self.data = data
        if data[:2] != b"MZ":
            raise ValueError("no es un fichero MZ/PE")
        e_lfanew = u32(data, 0x3C)
        if data[e_lfanew:e_lfanew + 4] != PE_SIGNATURE:
            raise ValueError("cabecera PE no encontrada")
        coff = e_lfanew + 4
        (self.machine, self.num_sections, self.timestamp, symtab_ptr,
         self.num_symbols, opt_size, self.characteristics) = struct.unpack_from(
            "<HHIIIHH", data, coff)
        opt = coff + 20
        self.opt_magic = u16(data, opt)
        if self.opt_magic != 0x20B:
            raise ValueError(f"se esperaba PE32+ (0x20b), encontrado {self.opt_magic:#x}")
        self.entry_point = u32(data, opt + 16)
        self.image_base = u64(data, opt + 24)
        self.size_of_image = u32(data, opt + 56)
        self.size_of_headers = u32(data, opt + 60)

        self.sections: list[Section] = []
        sec_off = opt + opt_size
        strtab = self._coff_string_table(symtab_ptr, self.num_symbols)
        for i in range(self.num_sections):
            o = sec_off + i * 40
            raw_name = data[o:o + 8].split(b"\x00", 1)[0].decode("latin1")
            if raw_name.startswith("/") and strtab is not None:
                try:
                    raw_name = strtab(int(raw_name[1:]))
                except (ValueError, IndexError):
                    pass
            vsize, vaddr, rsize, raddr = struct.unpack_from("<IIII", data, o + 8)
            self.sections.append(Section(raw_name, vaddr, vsize, raddr, rsize))

        self.string_table = strtab

    def _coff_string_table(self, symtab_ptr: int, nsyms: int):
        """Devuelve una funcion offset->nombre para las secciones con nombre largo."""
        if not symtab_ptr or not nsyms:
            return None
        strtab_off = symtab_ptr + nsyms * 18
        if strtab_off + 4 > len(self.data):
            return None
        size = u32(self.data, strtab_off)
        blob = self.data[strtab_off:strtab_off + size]

        def lookup(off: int) -> str:
            end = blob.find(b"\x00", off)
            if end < 0:
                end = len(blob)
            return blob[off:end].decode("latin1")

        return lookup

    def rva_to_off(self, rva: int) -> int | None:
        for s in self.sections:
            if s.virtual_address <= rva < s.end_rva:
                delta = rva - s.virtual_address
                if delta >= s.raw_size:
                    return None  # zona solo virtual (bss), sin bytes en disco
                return s.raw_offset + delta
        return None

    def off_to_rva(self, off: int) -> int | None:
        for s in self.sections:
            if s.raw_offset <= off < s.raw_offset + s.raw_size:
                return s.virtual_address + (off - s.raw_offset)
        return None

    def describe(self) -> str:
        lines = [
            f"PE32+ machine={self.machine:#x} sections={self.num_sections} "
            f"ImageBase={self.image_base:#x} SizeOfImage={self.size_of_image:#x}",
        ]
        for s in self.sections:
            lines.append(
                f"  {s.name:<12} RVA={s.virtual_address:#010x} "
                f"VSize={s.virtual_size:#010x} Raw={s.raw_offset:#010x} "
                f"RawSize={s.raw_size:#010x}")
        return "\n".join(lines)


# ---------------------------------------------------------------------------
# Go build info
# ---------------------------------------------------------------------------

def parse_go_buildinfo(data: bytes, pe: PEImage) -> dict | None:
    """Lee el bloque 'Go buildinf' (runtime/debug.BuildInfo serializado).

    El formato exacto varia entre versiones de Go (punteros en <=1.17, cadenas
    "inline" en 1.18+, y en 1.23 la version va precedida de su longitud como
    uvarint y el modinfo es una tirada de lineas imprimibles sin terminador
    NUL). Por eso se localiza el bloque por su magia y se extraen la version y
    el modinfo por su forma, no por offsets fijos.
    """
    magic_off = data.find(GO_BUILDINFO_MAGIC)
    if magic_off < 0:
        return None

    window = data[magic_off:magic_off + 8192]
    version_match = re.search(rb"go1\.[0-9][0-9A-Za-z.+-]*", window)
    version = version_match.group(0).decode("ascii") if version_match else ""

    # modinfo: empieza por "path\t" y sigue con lineas imprimibles "tag\t...".
    modinfo = ""
    start = window.find(b"path\t")
    if start >= 0:
        end = start
        while end < len(window) and (0x20 <= window[end] <= 0x7E or window[end] in (0x09, 0x0A)):
            end += 1
        modinfo = window[start:end].decode("ascii", "replace")

    info = {
        "go_version": version,
        "path": "",
        "main": {},
        "deps": [],
        "build_settings": {},
    }
    for line in modinfo.split("\n"):
        if not line:
            continue
        parts = line.split("\t")
        tag = parts[0]
        if tag == "path":
            info["path"] = parts[1] if len(parts) > 1 else ""
        elif tag == "mod":
            if len(parts) >= 3:
                info["main"] = {"path": parts[1], "version": parts[2],
                                "sum": parts[3] if len(parts) > 3 else ""}
        elif tag == "dep":
            if len(parts) >= 3:
                info["deps"].append({"path": parts[1], "version": parts[2],
                                     "sum": parts[3] if len(parts) > 3 else ""})
        elif tag == "build":
            if len(parts) > 1:
                k, _, v = parts[1].partition("=")
                info["build_settings"][k] = v
    info["deps"].sort(key=lambda d: d["path"].lower())
    return info


# ---------------------------------------------------------------------------
# Tabla de nombres del embed.FS
# ---------------------------------------------------------------------------

def find_name_occurrences(data: bytes, pe: PEImage) -> tuple[set[int], dict]:
    """Devuelve los VA de cada aparicion del prefijo `full_cmp/` en la imagen.

    Go concatena los literales de cadena en rodata sin separadores y puede
    intercalar otros literales entre dos rutas, asi que no se puede trocear el
    blob con fiabilidad. En su lugar se toman todas las apariciones como
    candidatas a inicio de nombre: la longitud real la dicta el propio registro
    `embed.file`, y este se valida leyendo el nombre desde su puntero.
    """
    occurrences = [m.start() for m in re.finditer(re.escape(ASSET_PREFIX), data)]
    if not occurrences:
        raise RuntimeError("no se encontro ninguna aparicion de 'full_cmp/'")

    vas: set[int] = set()
    clusters: list[dict] = []
    start = prev = occurrences[0]
    for off in occurrences[1:]:
        if off - prev > 4096:
            clusters.append({"start": start, "end": prev, "occurrences": 0})
            start = off
        prev = off
    clusters.append({"start": start, "end": prev, "occurrences": 0})

    for off in occurrences:
        rva = pe.off_to_rva(off)
        if rva is not None:
            vas.add(pe.image_base + rva)
        for cl in clusters:
            if cl["start"] <= off <= cl["end"]:
                cl["occurrences"] += 1
                break

    meta = {
        "occurrences": len(occurrences),
        "unique_virtual_addresses": len(vas),
        "clusters": clusters,
    }
    return vas, meta


# ---------------------------------------------------------------------------
# Tabla de registros embed.FS: nombre -> (puntero, longitud)
# ---------------------------------------------------------------------------

#: firma de los registros: { name string(16), data string(16), hash [16]byte }
EMBED_RECORD_SIZE = 48


def find_embed_records(data: bytes, pe: PEImage, name_vas: set[int]) -> tuple[list[dict], dict]:
    """Escanea la imagen buscando los registros `embed.file` de Go.

    Un registro valido es una posicion de 8 bytes alineada cuyo primer uint64
    es un VA candidato de nombre (`full_cmp/...`) y cuyo resto de campos
    (longitud del nombre, puntero y longitud de datos) es coherente. Se lee la
    longitud del nombre del propio registro, no de la separacion entre
    apariciones, porque Go puede intercalar otros literales de cadena.
    """
    lo, hi = pe.image_base, pe.image_base + pe.size_of_image
    hits: list[dict] = []
    seen_names: set[str] = set()
    duplicates = 0

    scan_ranges = []
    for s in pe.sections:
        if s.raw_size >= 0x1000 and s.name not in (".reloc",):
            scan_ranges.append((s.raw_offset, s.raw_offset + s.raw_size))

    for start, end in scan_ranges:
        end = min(end, len(data) - EMBED_RECORD_SIZE)
        off = start
        while off < end:
            name_va = u64(data, off)
            if name_va not in name_vas:
                off += 8
                continue
            name_len = u64(data, off + 8)
            if not (4 <= name_len <= 300):
                off += 8
                continue
            name_off = pe.rva_to_off(name_va - pe.image_base)
            if name_off is None or name_off + name_len > len(data):
                off += 8
                continue
            raw_name = data[name_off:name_off + name_len]
            if not raw_name.startswith(ASSET_PREFIX):
                off += 8
                continue
            if not re.fullmatch(rb"[\x20-\x7e]+", raw_name):
                off += 8
                continue
            data_ptr = u64(data, off + 16)
            data_len = u64(data, off + 24)
            if not (lo <= data_ptr < hi):
                off += 8
                continue
            if data_len > 0x08000000:  # >128 MiB: imposible para un asset
                off += 8
                continue
            data_off = pe.rva_to_off(data_ptr - pe.image_base)
            if data_off is None or data_off + data_len > len(data):
                off += 8
                continue
            name = raw_name.decode("ascii")
            if name in seen_names:
                duplicates += 1
                off += 8
                continue
            seen_names.add(name)
            suffix = name.rsplit(".", 1)[-1].lower() if "." in name else ""
            hits.append({
                "name": name,
                "ext": "." + suffix if suffix else "",
                "record_off": off,
                "data_ptr": data_ptr,
                "data_off": data_off,
                "size": int(data_len),
            })
            off += 8

    meta = {
        "records": len(hits),
        "duplicate_records": duplicates,
        "candidate_name_pointers": len(name_vas),
    }
    return hits, meta


# ---------------------------------------------------------------------------
# Validacion de payloads
# ---------------------------------------------------------------------------

def parse_png(buf: bytes) -> dict | None:
    if not buf.startswith(PNG_SIGNATURE):
        return None
    off = 8
    width = height = 0
    bit_depth = color_type = 0
    chunks = 0
    last_type = b""
    while off + 12 <= len(buf):
        length = u32be(buf, off)  # PNG: enteros big-endian
        ctype = buf[off + 4:off + 8]
        if length > len(buf) or off + 12 + length > len(buf):
            return None
        if ctype == b"IHDR":
            if length < 13:
                return None
            width = u32be(buf, off + 8)
            height = u32be(buf, off + 12)
            bit_depth = buf[off + 16]
            color_type = buf[off + 17]
        off += 12 + length
        chunks += 1
        last_type = ctype
        if ctype == b"IEND":
            break
    if last_type != b"IEND" or off != len(buf):
        return None
    if not width or not height:
        return None
    return {
        "width": width,
        "height": height,
        "bit_depth": bit_depth,
        "color_type": color_type,
        "chunks": chunks,
    }


def parse_ogg(buf: bytes) -> dict | None:
    if not buf.startswith(OGG_CAPTURE):
        return None
    off = 0
    pages = 0
    serials: set[int] = set()
    last_granule = 0
    sample_rate = None
    channels = None
    codec = None
    while off + 27 <= len(buf):
        if buf[off:off + 4] != OGG_CAPTURE:
            return None
        if buf[off + 4] != 0:  # version de pagina Ogg
            return None
        header_type = buf[off + 5]
        granule = u64(buf, off + 6)
        serial = u32(buf, off + 14)
        nsegs = buf[off + 26]
        body_off = off + 27 + nsegs
        if body_off > len(buf):
            return None
        body_len = sum(buf[off + 27:body_off])
        page_len = 27 + nsegs + body_len
        if body_off + body_len > len(buf):
            return None
        if pages == 0:
            if not (header_type & 0x02):  # toda pista Ogg empieza con BOS
                return None
            payload = buf[body_off:body_off + body_len]
            if payload[:7] == b"\x01vorbis" and len(payload) >= 16:
                codec = "vorbis"
                channels = payload[11]
                sample_rate = u32(payload, 12)
            elif payload[:8] == b"OpusHead" and len(payload) >= 12:
                codec = "opus"
                channels = payload[9]
                sample_rate = 48000
            elif payload[:5] == b"\x7fFLAC":
                codec = "flac"
        serials.add(serial)
        last_granule = granule
        pages += 1
        off += page_len
    if off != len(buf) or pages == 0:
        return None
    duration = None
    if sample_rate:
        duration = round(last_granule / float(sample_rate), 3)
    return {
        "pages": pages,
        "streams": len(serials),
        "codec": codec,
        "sample_rate": sample_rate,
        "channels": channels,
        "duration_s": duration,
        "last_granule": last_granule,
    }


def decode_text(buf: bytes) -> str | None:
    """Decodifica un asset de texto probando UTF-8 (con/sin BOM) y Shift-JIS."""
    for encoding in ("utf-8-sig", "cp932"):
        try:
            return buf.decode(encoding)
        except UnicodeDecodeError:
            continue
    return None


def parse_text(buf: bytes) -> dict | None:
    if not buf:
        return None
    if b"\x00" in buf[:512]:
        return None
    text = decode_text(buf)
    if text is None:
        return None
    return {"lines": len(text.splitlines()), "chars": len(text), "text": text}


def describe_text_asset(buf: bytes, ext: str) -> dict:
    """Metadatos especificos para CSV y JSON (guiones, notas, configuracion)."""
    parsed = parse_text(buf)
    if parsed is None:
        return {}
    text = parsed.pop("text")
    parsed["preview"] = text[:200]
    if ext == ".csv":
        try:
            rows = list(csv.reader(io.StringIO(text)))
        except csv.Error:
            return parsed
        parsed["rows"] = len(rows)
        parsed["columns"] = len(rows[0]) if rows else 0
        parsed["header"] = rows[0] if rows else []
        parsed["sample_rows"] = rows[1:3]
    elif ext == ".json":
        try:
            obj = json.loads(text)
        except json.JSONDecodeError:
            return parsed
        parsed["json_type"] = type(obj).__name__
        if isinstance(obj, dict):
            parsed["json_keys"] = list(obj.keys())
        elif isinstance(obj, list) and obj and isinstance(obj[0], dict):
            parsed["json_keys"] = list(obj[0].keys())
    return parsed


def validate_payload(name: str, ext: str, buf: bytes) -> tuple[bool, dict, str]:
    """Devuelve (ok, metadatos, motivo_de_rechazo)."""
    if ext == ".png":
        meta = parse_png(buf)
        return (True, meta, "") if meta else (False, {}, "PNG invalido")
    if ext == ".ogg":
        meta = parse_ogg(buf)
        return (True, meta, "") if meta else (False, {}, "Ogg invalido")
    if ext in TEXT_EXTS:
        if not buf.strip():
            return False, {}, "texto vacio"
        meta = describe_text_asset(buf, ext)
        if not meta:
            return False, {}, "texto no decodificable"
        return True, meta, ""
    sigs = BINARY_SIGS.get(ext)
    if sigs:
        if any(buf.startswith(s) for s in sigs):
            return True, {}, ""
        return False, {}, f"firma desconocida para {ext}"
    # Extension desconocida: aceptamos solo si parece texto o tiene firma conocida.
    if b"\x00" not in buf[:256]:
        return True, {}, ""
    return False, {}, "binario sin firma conocida"


# ---------------------------------------------------------------------------
# Extraccion
# ---------------------------------------------------------------------------

def safe_relative(name: str) -> str | None:
    """Normaliza la ruta embebida a una ruta relativa segura."""
    name = name.replace("\\", "/").lstrip("/")
    parts = []
    for part in name.split("/"):
        if part in ("", ".", ".."):
            if part == "..":
                return None
            continue
        parts.append(part)
    return "/".join(parts)


def png_extent(data: bytes, start: int) -> int | None:
    """Devuelve el offset final (exclusivo) del PNG que empieza en `start`."""
    off = start + len(PNG_SIGNATURE)
    while off + 12 <= len(data):
        length = u32be(data, off)
        ctype = data[off + 4:off + 8]
        if length > len(data):
            return None
        end = off + 12 + length
        if end > len(data):
            return None
        if ctype == b"IEND":
            return end
        off = end
    return None


def ogg_extent(data: bytes, start: int) -> int | None:
    """Devuelve el offset final (exclusivo) de la pista Ogg que empieza en `start`."""
    off = start
    pages = 0
    while off + 27 <= len(data):
        if data[off:off + 4] != OGG_CAPTURE or data[off + 4] != 0:
            break
        header_type = data[off + 5]
        nsegs = data[off + 26]
        if off + 27 + nsegs > len(data):
            break
        body_len = sum(data[off + 27:off + 27 + nsegs])
        page_len = 27 + nsegs + body_len
        if off + page_len > len(data):
            break
        off += page_len
        pages += 1
        if header_type & 0x04:  # ultima pagina de la pista (EOS)
            break
    return off if pages else None


def carve_leftovers(data: bytes, covered: list[tuple[int, int]],
                    out_dir: str) -> dict:
    """Extrae PNG/OGG que no esten cubiertos por la tabla embed.FS.

    Es una red de seguridad: si un asset se guarda de una forma que la tabla no
    expone (p. ej. generado en runtime o dentro de otro blob), sigue siendo
    recuperable por firma.
    """
    intervals = sorted((a, a + n) for a, n in covered)

    def is_covered(pos: int) -> bool:
        lo, hi = 0, len(intervals) - 1
        while lo <= hi:
            mid = (lo + hi) // 2
            a, b = intervals[mid]
            if pos < a:
                hi = mid - 1
            elif pos >= b:
                lo = mid + 1
            else:
                return True
        return False

    carved: list[tuple[str, bytes, dict]] = []

    pos = 0
    while True:
        pos = data.find(PNG_SIGNATURE, pos)
        if pos < 0:
            break
        if is_covered(pos):
            pos += len(PNG_SIGNATURE)
            continue
        end = png_extent(data, pos)
        blob = data[pos:end] if end else b""
        meta = parse_png(blob) if blob else None
        if not meta:
            pos += len(PNG_SIGNATURE)
            continue
        carved.append((".png", blob, meta))
        pos = end

    pos = 0
    while True:
        pos = data.find(OGG_CAPTURE, pos)
        if pos < 0:
            break
        if is_covered(pos) or data[pos + 5] & 0x02 == 0:  # solo inicios de pista (BOS)
            pos += len(OGG_CAPTURE)
            continue
        end = ogg_extent(data, pos)
        blob = data[pos:end] if end else b""
        meta = parse_ogg(blob) if blob else None
        if not meta:
            pos += len(OGG_CAPTURE)
            continue
        carved.append((".ogg", blob, meta))
        pos = end

    if not carved:
        return {"count": 0, "files": []}

    os.makedirs(os.path.join(out_dir, "_carved"), exist_ok=True)
    files = []
    for idx, (ext, blob, meta) in enumerate(carved, 1):
        fname = f"carved_{idx:04d}{ext}"
        path = os.path.join(out_dir, "_carved", fname)
        with open(path, "wb") as fh:
            fh.write(blob)
        files.append({"file": f"_carved/{fname}", "size": len(blob),
                      "sha256": hashlib.sha256(blob).hexdigest(),
                      "meta": meta})
    return {"count": len(files), "files": files}


# ---------------------------------------------------------------------------
# Programa principal
# ---------------------------------------------------------------------------

def default_paths() -> tuple[str, str, str]:
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    for candidate in ("Original", "original"):
        exe = os.path.join(root, candidate, "saeko.exe")
        if os.path.isfile(exe):
            break
    else:
        exe = os.path.join(root, "original", "saeko.exe")
    return exe, os.path.join(root, "extracted_assets"), os.path.join(root, "tools")


def main(argv: list[str] | None = None) -> int:
    # La consola de Windows puede estar en cp932/cp850: forzamos UTF-8 tolerante
    # para que rutas y nombres japoneses nunca rompan el informe por consola.
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except (AttributeError, ValueError):
            pass

    exe_default, out_default, tools_dir = default_paths()
    parser = argparse.ArgumentParser(description="Extrae los assets embebidos en saeko.exe")
    parser.add_argument("--exe", default=exe_default, help="ruta a saeko.exe")
    parser.add_argument("--out", default=out_default, help="carpeta de extraccion")
    parser.add_argument("--report", default=os.path.join(tools_dir, "extraction_report.json"),
                        help="ruta del informe JSON")
    parser.add_argument("--analyze-only", action="store_true",
                        help="no escribe assets; solo analiza y genera el informe")
    parser.add_argument("--no-carve", action="store_true",
                        help="omite el carveo de PNG/OGG no presentes en la tabla")
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args(argv)

    if not os.path.isfile(args.exe):
        print(f"ERROR: no existe el ejecutable: {args.exe}", file=sys.stderr)
        return 2

    print(f"[1/6] Leyendo {args.exe} ...")
    with open(args.exe, "rb") as fh:
        data = fh.read()
    print(f"      {human_bytes(len(data))} ({len(data)} bytes)")

    pe = PEImage(data)
    sha_exe = hashlib.sha256(data).hexdigest()
    print(f"[2/6] PE OK: {pe.num_sections} secciones, ImageBase={pe.image_base:#x}")

    buildinfo = parse_go_buildinfo(data, pe)
    if buildinfo:
        print(f"[3/6] Go {buildinfo['go_version']} modulo={buildinfo['path']} "
              f"deps={len(buildinfo['deps'])}")

    print("[4/6] Localizando apariciones de nombres embed.FS ...")
    name_vas, names_meta = find_name_occurrences(data, pe)
    print(f"      {names_meta['occurrences']} apariciones de 'full_cmp/' en "
          f"{len(names_meta['clusters'])} blobs")

    print("[5/6] Emparejando registros nombre -> datos ...")
    records, records_meta = find_embed_records(data, pe, name_vas)
    print(f"      {records_meta['records']} registros "
          f"({records_meta['duplicate_records']} duplicados descartados)")

    if args.analyze_only:
        report = {
            "exe": os.path.abspath(args.exe),
            "sha256": sha_exe,
            "size": len(data),
            "pe": {
                "image_base": pe.image_base,
                "sections": [{"name": s.name, "rva": s.virtual_address,
                              "vsize": s.virtual_size, "raw_off": s.raw_offset,
                              "raw_size": s.raw_size} for s in pe.sections],
            },
            "go": buildinfo,
            "names": names_meta,
            "records": records_meta,
            "assets": [{"name": r["name"], "size": r["size"]} for r in records],
        }
        with open(args.report, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2, ensure_ascii=False)
        print(f"      informe escrito en {args.report}")
        return 0

    print("[6/6] Validando y extrayendo ...")
    os.makedirs(args.out, exist_ok=True)

    manifest = []
    stats_ext: Counter = Counter()
    bytes_ext: Counter = Counter()
    png_sizes: Counter = Counter()
    ogg_total = 0.0
    rejected = []
    written = 0
    total_written = 0
    hashes: dict[str, list[str]] = defaultdict(list)
    csv_files: list[dict] = []
    json_files: list[dict] = []

    for rec in records:
        blob = data[rec["data_off"]:rec["data_off"] + rec["size"]]
        ok, meta, reason = validate_payload(rec["name"], rec["ext"], blob)
        if not ok:
            rejected.append({"name": rec["name"], "size": rec["size"], "reason": reason})
            continue

        rel = safe_relative(rec["name"])
        if rel is None:
            rejected.append({"name": rec["name"], "size": rec["size"],
                             "reason": "ruta insegura"})
            continue
        dest = os.path.join(args.out, *rel.split("/"))
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as fh:
            fh.write(blob)
        written += 1
        total_written += len(blob)

        digest = hashlib.sha256(blob).hexdigest()
        hashes[digest].append(rec["name"])
        stats_ext[rec["ext"]] += 1
        bytes_ext[rec["ext"]] += len(blob)

        entry = {
            "name": rec["name"],
            "path": rel,
            "size": len(blob),
            "sha256": digest,
            "exe_offset": rec["data_off"],
            "format": rec["ext"].lstrip(".") or "bin",
        }
        if rec["ext"] == ".png" and meta:
            entry["png"] = {k: meta[k] for k in ("width", "height", "bit_depth", "color_type")}
            png_sizes[(meta["width"], meta["height"])] += 1
        elif rec["ext"] == ".ogg" and meta:
            entry["ogg"] = meta
            ogg_total += meta.get("duration_s") or 0.0
        elif meta:
            entry["text"] = {k: v for k, v in meta.items() if k != "preview"}
            if rec["ext"] == ".csv":
                csv_files.append({"name": rec["name"], **{k: v for k, v in meta.items()
                                                          if k != "preview"}})
            elif rec["ext"] == ".json":
                json_files.append({"name": rec["name"], **{k: v for k, v in meta.items()
                                                           if k != "preview"}})
        manifest.append(entry)

    # Duplicados por contenido
    dup_groups = [{"sha256": h, "names": ns} for h, ns in hashes.items() if len(ns) > 1]

    carved = {"count": 0, "files": []}
    if not args.no_carve:
        covered = [(r["data_off"], r["size"]) for r in records]
        print("      Carveando firmas no cubiertas ...")
        # Limpia carveados de ejecuciones anteriores para que una nueva pasada
        # con menos restos no deje ficheros huerfanos.
        carved_dir = os.path.join(args.out, "_carved")
        if os.path.isdir(carved_dir):
            for stray in os.listdir(carved_dir):
                stray_path = os.path.join(carved_dir, stray)
                if os.path.isfile(stray_path):
                    os.remove(stray_path)
        carved = carve_leftovers(data, covered, args.out)

    # Informe
    top_dirs = Counter()
    for e in manifest:
        parts = e["path"].split("/")
        top_dirs["/".join(parts[:2]) if len(parts) > 1 else parts[0]] += 1

    resolutions = [{"width": w, "height": h, "count": c}
                   for (w, h), c in png_sizes.most_common()]
    largest = max(resolutions, key=lambda r: r["width"] * r["height"], default=None)
    report = {
        "exe": os.path.abspath(args.exe),
        "sha256": sha_exe,
        "size": len(data),
        "pe": {
            "image_base": pe.image_base,
            "size_of_image": pe.size_of_image,
            "entry_point": pe.entry_point,
            "sections": [{"name": s.name, "rva": s.virtual_address,
                          "vsize": s.virtual_size, "raw_off": s.raw_offset,
                          "raw_size": s.raw_size} for s in pe.sections],
        },
        "go": buildinfo,
        "embed": {"names": names_meta, "records": records_meta},
        "extraction": {
            "files_written": written,
            "bytes_written": total_written,
            "rejected": rejected,
            "by_extension": [{"ext": k or "(sin extension)", "count": stats_ext[k],
                              "bytes": bytes_ext[k]}
                             for k in sorted(stats_ext, key=lambda x: -stats_ext[x])],
            "duplicate_content_groups": dup_groups[:50],
            "duplicate_content_count": len(dup_groups),
        },
        "images": {
            "unique_resolutions": len(png_sizes),
            "resolutions_top": resolutions[:40],
            "largest": largest,
        },
        "audio": {
            "tracks": stats_ext.get(".ogg", 0),
            "total_duration_s": round(ogg_total, 1),
        },
        "text": {
            "csv_files": csv_files[:200],
            "json_files_count": len(json_files),
        },
        "carved": {"count": carved["count"]},
    }

    os.makedirs(os.path.dirname(os.path.abspath(args.report)) or ".", exist_ok=True)
    with open(args.report, "w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=2, ensure_ascii=False)

    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as fh:
        json.dump({"exe": os.path.abspath(args.exe), "sha256": sha_exe,
                   "exe_size": len(data), "assets": manifest,
                   "carved": carved["files"]}, fh, indent=2, ensure_ascii=False)

    # Resumen por consola
    print()
    print(f"OK  {written} assets extraidos ({human_bytes(total_written)}) en {args.out}")
    for row in sorted(stats_ext.items(), key=lambda kv: -kv[1]):
        print(f"      {row[0] or '(sin ext)':<8} {row[1]:>5}  {human_bytes(bytes_ext[row[0]])}")
    if rejected:
        print(f"      RECHAZADOS: {len(rejected)} (ver informe)")
    if carved["count"]:
        print(f"      CARVEADOS: {carved['count']} -> _carved/")
    print(f"      Resoluciones distintas: {len(png_sizes)} | "
          f"top: {', '.join(f'{w}x{h}' for (w, h), _ in png_sizes.most_common(5))}")
    print(f"      Audio total: {ogg_total/60:.1f} min en {stats_ext.get('.ogg', 0)} pistas")
    print(f"      Informe: {args.report}")
    print(f"      Manifiesto: {os.path.join(args.out, 'manifest.json')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
