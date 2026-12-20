#!/usr/bin/env python3
"""
analyze_scripts.py - Analiza los guiones y tablas CSV reales en `assets/full_cmp/`.

Genera `tools/scripts_report.json` con:
  1. Todos los comandos CSV unicos encontrados, sus conteos de columnas,
     parametros y valores observados.
  2. Casos borde (indentacion, bloques if/else/end, celdas vacias, multilineas,
     comentarios, tokens desconocidos).
  3. Verificacion cruzada de tablas de datos por idioma y recursos referenciados
     (personajes, expresiones, fondos, cutins, cakes, actions, musica, fx, goto,
     items, objects) contra `assets/full_cmp/`.

Uso:
    python tools/analyze_scripts.py
    python tools/analyze_scripts.py --lang en
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import sys
from collections import Counter, defaultdict

DATA_TABLES = {
    "speakers.csv",
    "faces.csv",
    "items.csv",
    "objects.csv",
    "news.csv",
    "incoming_calls.csv",
    "received_box.csv",
    "scolds.csv",
    "candidates.csv",
    "novelpages.csv",
    "staffs.csv",
    "staffs-stove.csv",
    "ui.csv",
}


def _project_root() -> str:
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _load_csv_rows(path: str) -> list[list[str]]:
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.reader(f))


def _load_table_ids(path: str, col: int = 0) -> set[str]:
    if not os.path.isfile(path):
        return set()
    rows = _load_csv_rows(path)
    out: set[str] = set()
    for i, row in enumerate(rows):
        if i == 0 or not row:
            continue
        val = row[col].strip()
        if val:
            out.add(val)
    return out


def _collect_asset_index(assets_dir: str) -> dict:
    """Indexa los recursos disponibles en assets/full_cmp/ para validacion."""
    all_files: set[str] = set()
    for root, _dirs, files in os.walk(assets_dir):
        for name in files:
            full = os.path.join(root, name)
            rel = os.path.relpath(full, assets_dir).replace("\\", "/")
            all_files.add(rel)

    characters: dict[str, set[str]] = defaultdict(set)
    for rel in all_files:
        parts = rel.split("/")
        if len(parts) >= 4 and parts[0] == "images" and parts[1] == "characters":
            characters[parts[2]].add(parts[3])

    cakes: dict[str, dict] = {}
    for rel in all_files:
        parts = rel.split("/")
        if len(parts) == 4 and parts[0] == "images" and parts[1] == "cakes" and parts[3] == "config.json":
            scene = parts[2]
            cfg_path = os.path.join(assets_dir, *parts)
            try:
                with open(cfg_path, "r", encoding="utf-8") as f:
                    cakes[scene] = json.load(f)
            except Exception as exc:
                cakes[scene] = {"_error": str(exc)}

    cutins: set[str] = set()
    for rel in all_files:
        if rel.startswith("images/cutins/") and rel.endswith(".png"):
            base = os.path.splitext(os.path.basename(rel))[0]
            cutins.add(base)
            # Muchos cutins tienen sufijo _0000
            if "_" in base and base.rsplit("_", 1)[1].isdigit():
                cutins.add(base.rsplit("_", 1)[0])

    night_bgs: set[str] = set()
    for rel in all_files:
        if rel.startswith("images/night/") and rel.endswith(".png"):
            base = os.path.splitext(os.path.basename(rel))[0]
            night_bgs.add(base)
            if "_" in base and base.rsplit("_", 1)[1].isdigit():
                night_bgs.add(base.rsplit("_", 1)[0])

    fx_files: set[str] = set()
    for rel in all_files:
        if rel.startswith("fx/") and rel.endswith(".ogg"):
            fx_files.add(os.path.splitext(os.path.basename(rel))[0])

    musics_csv_pairs: set[tuple[str, str]] = set()
    musics_csv = os.path.join(assets_dir, "data", "musics.csv")
    if os.path.isfile(musics_csv):
        for i, row in enumerate(_load_csv_rows(musics_csv)):
            if i == 0 or len(row) < 2:
                continue
            musics_csv_pairs.add((row[0].strip(), row[1].strip()))

    return {
        "all_files": all_files,
        "characters": characters,
        "cakes": cakes,
        "cutins": cutins,
        "night_bgs": night_bgs,
        "fx_files": fx_files,
        "musics_csv_pairs": musics_csv_pairs,
    }


def analyze(assets_dir: str, lang_filter: str | None = None) -> dict:
    scripts_root = os.path.join(assets_dir, "scripts", "prod")
    if not os.path.isdir(scripts_root):
        raise SystemExit(f"No existe {scripts_root}")

    index = _collect_asset_index(assets_dir)
    languages = sorted(
        d for d in os.listdir(scripts_root)
        if os.path.isdir(os.path.join(scripts_root, d))
    )
    if lang_filter:
        languages = [l for l in languages if l == lang_filter]

    # 1. Verificar tablas de datos por idioma
    tables_by_lang: dict[str, dict[str, bool]] = {}
    for lang in languages:
        lang_dir = os.path.join(scripts_root, lang)
        present = {
            t: os.path.isfile(os.path.join(lang_dir, t))
            for t in sorted(DATA_TABLES)
        }
        tables_by_lang[lang] = present

    # Cargar IDs de referencia desde 'en' (o el primer idioma disponible)
    ref_lang = "en" if "en" in languages else languages[0]
    ref_dir = os.path.join(scripts_root, ref_lang)
    speakers = _load_table_ids(os.path.join(ref_dir, "speakers.csv"))
    items = _load_table_ids(os.path.join(ref_dir, "items.csv"))
    objects = _load_table_ids(os.path.join(ref_dir, "objects.csv"))
    faces = _load_table_ids(os.path.join(ref_dir, "faces.csv"))

    # 2. Analizar todos los scripts
    commands: dict[str, dict] = {}
    edge_cases: dict[str, list] = defaultdict(list)
    missing_refs: dict[str, set[str]] = defaultdict(set)
    script_files_count = 0

    def ensure_cmd(tok: str) -> dict:
        if tok not in commands:
            commands[tok] = {
                "count": 0,
                "arities": Counter(),
                "col_values": defaultdict(Counter),
                "samples": [],
            }
        return commands[tok]

    for lang in languages:
        lang_dir = os.path.join(scripts_root, lang)
        for root, _dirs, files in os.walk(lang_dir):
            for fname in sorted(files):
                if not fname.endswith(".csv"):
                    continue
                if root == lang_dir and fname in DATA_TABLES:
                    continue
                script_files_count += 1
                full = os.path.join(root, fname)
                rel_script = os.path.relpath(full, scripts_root).replace("\\", "/")
                rows = _load_csv_rows(full)

                if_stack: list[tuple[str, int]] = []
                active_cake: str | None = None

                for lineno, row in enumerate(rows, 1):
                    if not row or all(c == "" for c in row):
                        edge_cases["blank_rows_count"] = [
                            (edge_cases["blank_rows_count"][0] + 1)
                            if edge_cases["blank_rows_count"] else 1
                        ]
                        continue

                    raw0 = row[0]
                    indent = len(raw0) - len(raw0.lstrip(" "))
                    tok = raw0.strip()

                    if tok.startswith("#"):
                        edge_cases["comment_rows_count"] = [
                            (edge_cases["comment_rows_count"][0] + 1)
                            if edge_cases["comment_rows_count"] else 1
                        ]
                        continue

                    if any("\n" in c for c in row):
                        if len(edge_cases["multiline_cells_samples"]) < 15:
                            edge_cases["multiline_cells_samples"].append(
                                f"{rel_script}:{lineno} ({tok})"
                            )

                    if any(c == "" for c in row[1:]):
                        if len(edge_cases["empty_arg_samples"]) < 25:
                            edge_cases["empty_arg_samples"].append(
                                f"{rel_script}:{lineno} -> {row}"
                            )

                    if any("|" in c for c in row[1:]):
                        if len(edge_cases["pipe_arg_samples"]) < 25:
                            edge_cases["pipe_arg_samples"].append(
                                f"{rel_script}:{lineno} -> {row}"
                            )

                    # Control de bloques if/else/end
                    if tok == "if" and len(row) >= 2:
                        if_stack.append((row[1].strip(), lineno))
                    elif tok == "else" and len(row) >= 2:
                        if not if_stack or if_stack[-1][0] != row[1].strip():
                            edge_cases["if_else_mismatch"].append(
                                f"{rel_script}:{lineno} else {row[1]!r}"
                            )
                    elif tok == "end" and len(row) >= 2:
                        if not if_stack or if_stack[-1][0] != row[1].strip():
                            edge_cases["if_end_mismatch"].append(
                                f"{rel_script}:{lineno} end {row[1]!r}"
                            )
                        else:
                            if_stack.pop()

                    if indent > 0 and not if_stack and tok not in ("jump",):
                        if len(edge_cases["indented_outside_if"]) < 20:
                            edge_cases["indented_outside_if"].append(
                                f"{rel_script}:{lineno} (indent={indent}) {row}"
                            )

                    key = "<speaker>" if tok in speakers else tok
                    entry = ensure_cmd(key)
                    entry["count"] += 1
                    entry["arities"][len(row)] += 1
                    if key == "<speaker>":
                        entry["col_values"][0][tok] += 1
                    for ci, val in enumerate(row[1:], 1):
                        if key == "<speaker>" and ci == 1:
                            continue  # no acumular miles de lineas de dialogo
                        if tok in ("s", "m", "center") and ci == len(row) - 1 and len(val) > 24:
                            continue
                        entry["col_values"][ci][val] += 1
                    if len(entry["samples"]) < 5:
                        entry["samples"].append(f"{rel_script}:{lineno}: {row}")

                    # Validacion de referencias (solo una vez en ref_lang para no duplicar)
                    if lang != ref_lang:
                        continue

                    if tok == "show" and len(row) >= 3:
                        char_id = row[1].strip()
                        expr = row[2].strip()
                        if char_id and char_id not in index["characters"]:
                            missing_refs["show_character"].add(char_id)
                        elif char_id and expr and expr not in index["characters"][char_id]:
                            missing_refs["show_expression"].add(f"{char_id}/{expr}")

                    elif tok == "slide" and len(row) >= 2:
                        char_id = row[1].strip()
                        if char_id and char_id not in index["characters"]:
                            missing_refs["slide_character"].add(char_id)

                    elif tok == "cutin" and len(row) >= 2:
                        cname = row[1].strip()
                        if cname and cname not in index["cutins"]:
                            missing_refs["cutin"].add(cname)

                    elif tok == "cake" and len(row) >= 2:
                        scene = row[1].strip()
                        if scene:
                            active_cake = scene
                            if scene not in index["cakes"]:
                                missing_refs["cake_scene"].add(scene)

                    elif tok == "action" and len(row) >= 2:
                        act = row[1].strip()
                        if act and active_cake and active_cake in index["cakes"]:
                            acts = {
                                a.get("ID")
                                for a in index["cakes"][active_cake].get("Actions", [])
                            }
                            if act not in acts:
                                missing_refs["cake_action"].add(f"{active_cake}:{act}")

                    elif tok in ("play", "dplay") and len(row) >= 3:
                        sc = row[1].strip()
                        mid = row[2].strip()
                        if sc and mid and (sc, mid) not in index["musics_csv_pairs"]:
                            missing_refs["music_pair"].add(f"{sc},{mid}")

                    elif tok == "fx" and len(row) >= 2:
                        fx_id = row[1].strip()
                        if fx_id and fx_id not in index["fx_files"]:
                            missing_refs["fx_ogg"].add(fx_id)

                    elif tok == "item" and len(row) >= 3:
                        item_id = row[2].strip()
                        if item_id and item_id not in items:
                            missing_refs["item_id"].add(item_id)

                    elif tok == "object" and len(row) >= 3:
                        obj_id = row[2].strip()
                        if obj_id and obj_id not in objects:
                            missing_refs["object_id"].add(obj_id)

                    elif tok == "goto" and len(row) >= 3:
                        cat = row[1].strip()
                        name = row[2].strip()
                        p1 = os.path.join(lang_dir, cat, f"{name}.csv")
                        p2 = os.path.join(lang_dir, f"{name}.csv")
                        if not os.path.isfile(p1) and not os.path.isfile(p2):
                            missing_refs["goto_target"].add(f"{cat}/{name}.csv")

                if if_stack:
                    edge_cases["unclosed_if"].append(f"{rel_script}: {if_stack}")

    # Serializar
    serial_commands = {}
    for tok, info in sorted(commands.items(), key=lambda kv: -kv[1]["count"]):
        cols_out = {}
        for ci, cnt in sorted(info["arities"].items()):
            cols_out[str(ci)] = cnt
        val_out = {}
        for ci, cnt in sorted(info["col_values"].items()):
            top = cnt.most_common(40)
            val_out[f"col_{ci}"] = {
                "unique_count": len(cnt),
                "top_values": [[v, n] for v, n in top],
            }
        serial_commands[tok] = {
            "count": info["count"],
            "arities": cols_out,
            "columns": val_out,
            "samples": info["samples"],
        }

    return {
        "languages": languages,
        "ref_lang": ref_lang,
        "script_files_scanned": script_files_count,
        "tables_by_lang": tables_by_lang,
        "known_counts": {
            "speakers": len(speakers),
            "items": len(items),
            "objects": len(objects),
            "faces": len(faces),
            "characters_with_sprites": len(index["characters"]),
            "cakes": len(index["cakes"]),
            "cutins": len(index["cutins"]),
            "fx_files": len(index["fx_files"]),
            "musics_csv_pairs": len(index["musics_csv_pairs"]),
        },
        "commands": serial_commands,
        "edge_cases": dict(edge_cases),
        "missing_refs": {k: sorted(v) for k, v in sorted(missing_refs.items())},
    }


def main(argv: list[str] | None = None) -> int:
    raiz = _project_root()
    parser = argparse.ArgumentParser(description="Analiza guiones CSV en assets/full_cmp/")
    parser.add_argument("--assets", default=os.path.join(raiz, "assets", "full_cmp"))
    parser.add_argument("--out", default=os.path.join(raiz, "tools", "scripts_report.json"))
    parser.add_argument("--lang", default=None, help="Filtrar por un idioma (ej. en)")
    args = parser.parse_args(argv)

    report = analyze(os.path.abspath(args.assets), args.lang)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2, ensure_ascii=False)

    print(f"[analyze_scripts] Idiomas: {report['languages']}")
    print(f"[analyze_scripts] Guiones escaneados: {report['script_files_scanned']}")
    print(f"[analyze_scripts] Tokens unicos (incl. <speaker>): {len(report['commands'])}")
    print(f"[analyze_scripts] Informe escrito en: {args.out}")
    if report["missing_refs"]:
        print("[analyze_scripts] Referencias faltantes detectadas:")
        for k, vals in report["missing_refs"].items():
            print(f"  - {k}: {len(vals)} ({vals[:5]})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
