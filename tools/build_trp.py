import hashlib
import os
import struct
import xml.etree.ElementTree as ET

WORK_DIR = "trophy_work"
OUT_TRP = os.path.join("sce_sys", "trophy", "trophy00.trp")
XML_PATH = os.path.join(WORK_DIR, "saeko.trpproj")

def build_trophy_trp():
    if not os.path.exists(XML_PATH):
        raise FileNotFoundError(f"Ejecuta primero tools/prepare_trophies.py para generar {XML_PATH}")

    tree = ET.parse(XML_PATH)
    root = tree.getroot()
    root.set("platform", "ps4")
    root.set("policy", "large")
    xml_bytes = ET.tostring(root, encoding="utf-8", xml_declaration=True)

    entries_data = [
        ("TROPCONF.SFM", xml_bytes),
        ("TROP.SFM", xml_bytes),
    ]

    for fname in ["ICON0.PNG"] + [f"TROP{i:03d}.PNG" for i in range(21)]:
        fpath = os.path.join(WORK_DIR, fname)
        if not os.path.exists(fpath):
            raise FileNotFoundError(f"Falta el icono: {fpath}")
        with open(fpath, "rb") as f:
            entries_data.append((fname, f.read()))

    # Cabecera TRP v3 exacta de PS4 (96 bytes = 0x60) [PSDevWiki]:
    # magic(4) + version(4) + file_size(8) + entry_num(4) + entry_size(4) + dev_flag(4) + digest(20) + key_index(4) + padding(44)
    header_size = 96
    entry_count = len(entries_data)
    entry_table_size = entry_count * 64
    data_offset = header_size + entry_table_size

    aligned_payloads = []
    offsets = []
    cur = data_offset
    for name, raw in entries_data:
        offsets.append((cur, len(raw)))
        pad = (16 - (len(raw) % 16)) % 16
        aligned_payloads.append(raw + (b"\x00" * pad))
        cur += len(raw) + pad

    total_size = cur
    header = struct.pack(">IIQIII20sI44s",
        0xDCA24D00,    # magic
        3,             # version
        total_size,    # file_size
        entry_count,   # entry_num
        64,            # entry_size
        0,             # dev_flag (0 = retail/homebrew)
        b"\x00" * 20,  # digest placeholder (offset 0x1C..0x30)
        0,             # key_index
        b"\x00" * 44   # padding
    )

    table = bytearray()
    for (name, _), (off, size) in zip(entries_data, offsets):
        name_bytes = name.encode("ascii")[:32].ljust(32, b"\x00")
        table += struct.pack(">32sQQI12s", name_bytes, off, size, 0, b"\x00" * 12)

    full_blob = bytearray(header + table + b"".join(aligned_payloads))
    digest = hashlib.sha1(full_blob).digest()
    full_blob[0x1C:0x30] = digest

    os.makedirs(os.path.dirname(OUT_TRP), exist_ok=True)
    with open(OUT_TRP, "wb") as f:
        f.write(full_blob)

    print(f"OK: {OUT_TRP} generado ({len(full_blob)} bytes, cabecera 96B, {entry_count} entradas).")

if __name__ == "__main__":
    build_trophy_trp()
