import json
import os
import sys
import xml.etree.ElementTree as ET
from PIL import Image

STEAM_DIR = r"C:\Users\esqui\OneDrive\Escritorio\SAEKO.Giantess.Dating.Sim.v1.0.2\steam_settings"
JSON_PATH = os.path.join(STEAM_DIR, "achievements.json")
WORK_DIR = "trophy_work"
NP_COMM_ID = "NPWR00000_00"

GRADES = {
    "CHAPTER_1": "B",
    "CHAPTER_2": "B",
    "CHAPTER_3": "B",
    "ENDING_G": "G",
    "ENDING_ATONEMENT": "G",
    "ENDING_SUICIDE": "G",
    "BADEND_PACIFIST": "S",
    "DIE_TWICE": "B",
    "BADEND_INSANE": "S",
    "CHANGE_OF_HEART": "S",
    "AKARI_EATS_CAKE": "S",
    "READ_ALL_NOVELPAGES": "S",
    "OWN_ALL_OBJECTS": "G",
    "READ_ALL_MAILS": "S",
    "SUKEBO_MASTER": "G",
    "ENDLESS": "S",
    "SUKEBO_SQUISHED": "B",
    "ATTEMPT_KINA": "B",
    "ATTEMPT_YUI": "B",
    "ATTEMPT_SHIMON": "B",
}

def convert_to_png_512(src_path, dst_path):
    if os.path.exists(src_path):
        im = Image.open(src_path).convert("RGBA")
        im = im.resize((512, 512), Image.Resampling.NEAREST)
    else:
        print(f"[AVISO] No se encontro {src_path}, generando placeholder.")
        im = Image.new("RGBA", (512, 512), (25, 28, 40, 255))
    im.save(dst_path, "PNG")

def main():
    json_file = sys.argv[1] if len(sys.argv) > 1 else JSON_PATH
    if not os.path.exists(json_file):
        print(f"ERROR: No existe {json_file}")
        sys.exit(1)

    base_dir = os.path.dirname(os.path.abspath(json_file))
    os.makedirs(WORK_DIR, exist_ok=True)
    with open(json_file, "r", encoding="utf-8") as f:
        items = json.load(f)

    # Icono del Set y del Platino (TROP000.PNG)
    set_icon = os.path.join(WORK_DIR, "ICON0.PNG")
    plat_icon = os.path.join(WORK_DIR, "TROP000.PNG")
    first_img = os.path.join(base_dir, items[0]["icon"]) if items else ""
    base_logo = "sce_sys/icon0.png" if os.path.exists("sce_sys/icon0.png") else first_img
    convert_to_png_512(base_logo, set_icon)
    convert_to_png_512(base_logo, plat_icon)

    root = ET.Element("trophyconf", version="1.1")
    ET.SubElement(root, "npcommid").text = NP_COMM_ID
    ET.SubElement(root, "trophy-set-version").text = "01.00"
    ET.SubElement(root, "parental-level").text = "5"
    ET.SubElement(root, "title-name").text = "SAEKO: Giantess Dating Sim"
    ET.SubElement(root, "title-detail").text = "Trophy set for SAEKO: Giantess Dating Sim."

    # Trofeo 000: Platino
    t0 = ET.SubElement(root, "trophy", id="000", hidden="no", ttype="P", pid="-1")
    ET.SubElement(t0, "name").text = "SAEKO Complete"
    ET.SubElement(t0, "detail").text = "Unlock all trophies in SAEKO: Giantess Dating Sim."

    # Trofeos 001..020
    for idx, item in enumerate(items, start=1):
        tid = f"{idx:03d}"
        code = item.get("name", f"TROPHY_{idx}")
        hidden = "yes" if int(item.get("hidden", 0)) == 1 else "no"
        grade = GRADES.get(code, "B")
        desc = item.get("description", "").strip() or f"Unlock {item.get('displayName', code)}."

        rel_icon = item.get("icon", "").replace("/", os.sep)
        src_img = os.path.join(base_dir, rel_icon)
        out_png = os.path.join(WORK_DIR, f"TROP{tid}.PNG")
        convert_to_png_512(src_img, out_png)

        t = ET.SubElement(root, "trophy", id=tid, hidden=hidden, ttype=grade, pid="000")
        ET.SubElement(t, "name").text = item.get("displayName", code)
        ET.SubElement(t, "detail").text = desc
        print(f"  [{tid}] {code} ({grade}, hidden={hidden}) <- {os.path.basename(src_img)}")

    proj_path = os.path.join(WORK_DIR, "saeko.trpproj")
    tree = ET.ElementTree(root)
    ET.indent(tree, space="  ")
    tree.write(proj_path, encoding="utf-8", xml_declaration=True)
    print(f"\nOK: 21 iconos 512x512 y {proj_path} generados correctamente.")

if __name__ == "__main__":
    main()
