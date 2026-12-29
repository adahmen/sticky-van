#!/usr/bin/env python3
"""Stellt die Installationsseite aus web/ und dem Build zusammen.

Aufruf:  python3 web/manifest.py [BUILD-ORDNER] [ZIEL-ORDNER]

Das Manifest nennt Bootloader, Partitionstabelle und App als getrennte Teile an
den Adressen aus flasher_args.json. Eine zusammengefügte Datei würde die
Bereiche dazwischen überschreiben, also auch die Einstellungen (NVS).
"""
import hashlib
import json
import pathlib
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PARTS = ("bootloader", "partition-table", "app")
KEEP = ("nvs", "verlauf")  # diese Bereiche darf kein Teil berühren


def number(text):
    text = text.strip()
    scale = {"K": 1024, "M": 1024 * 1024}.get(text[-1:].upper())
    return int(text[:-1], 0) * scale if scale else int(text, 0)


def protected():
    areas = {}
    for line in (ROOT / "partitions.csv").read_text(encoding="utf-8").splitlines():
        fields = [field.strip() for field in line.split("#")[0].split(",")]
        if len(fields) >= 5 and fields[0] in KEEP:
            areas[fields[0]] = (number(fields[3]), number(fields[4]))
    if set(areas) != set(KEEP):
        raise SystemExit("partitions.csv: nvs oder verlauf fehlt")
    return areas


def build(build_dir, out):
    args = json.loads((build_dir / "flasher_args.json").read_text())
    project = json.loads((build_dir / "project_description.json").read_text())
    if args["extra_esptool_args"]["chip"] != "esp32s3":
        raise SystemExit("Falscher Chip: " + args["extra_esptool_args"]["chip"])
    if len(args["flash_files"]) != len(PARTS):
        raise SystemExit("Unerwartete Teile im Build: " + ", ".join(args["flash_files"].values()))

    areas = protected()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    parts, sums = [], []
    for key in PARTS:
        offset = int(args[key]["offset"], 0)
        source = build_dir / args[key]["file"]
        end = offset + source.stat().st_size
        for name, (start, size) in areas.items():
            if offset < start + size and end > start:
                raise SystemExit(f"{source.name} (0x{offset:X}-0x{end:X}) überschreibt {name}")
        shutil.copy(source, out / source.name)
        parts.append({"path": source.name, "offset": offset})
        sums.append(f"{hashlib.sha256(source.read_bytes()).hexdigest()}  {source.name}\n")

    manifest = {
        "name": "sticky-van",
        "version": project["project_version"],
        "new_install_prompt_erase": True,
        "new_install_improv_wait_time": 0,  # die Firmware kennt kein Improv
        "builds": [{"chipFamily": "ESP32-S3", "parts": parts}],
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (out / "SHA256SUMS").write_text("".join(sums))

    for name in ("index.html", "style.css", "page.js", "logo.svg"):
        shutil.copy(ROOT / "web" / name, out / name)
    shutil.copytree(ROOT / "web" / "vendor", out / "vendor")
    shutil.copy(ROOT / "LICENSE", out / "LICENSE.txt")
    shutil.copy(ROOT / "NOTICE.md", out / "NOTICE.md")
    # Die Verweise in NOTICE.md sollen auch auf der Seite und im Release stimmen.
    shutil.copytree(ROOT / "licenses", out / "licenses")
    for extra in ("components/LICENSE-Seeed", "components/button/license.txt",
                  "components/button/LOCAL_PATCHES.md", "assets/fonts/OFL.txt",
                  "test/aiobmsble-LICENSE.txt"):
        (out / extra).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(ROOT / extra, out / extra)
    shutil.copy(ROOT / "LICENSE", out / "LICENSE")
    print(f"{out}: Version {manifest['version']}, " +
          ", ".join(f"{p['path']} @ 0x{p['offset']:X}" for p in parts))


if __name__ == "__main__":
    build(pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build").resolve(),
          pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else ROOT / "web" / "_site").resolve())
