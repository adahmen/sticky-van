#!/usr/bin/env python3
"""Sucht in den eingecheckten Dateien nach persönlichen Daten.

Aufruf:  python3 tools/pruefe_daten.py        (Rückgabe 1 bei einem Fund)

Geprüft wird nur auf Muster: Das Skript kennt selbst keine echten Kennungen.
Erlaubt sind erfundene MAC-Adressen (erstes Byte 00 oder 02), der öffentliche
Testschlüssel aus victron-ble, die Adresse der Handy-Seite und localhost. In test/
sind außerdem erfundene SmartShunt-Klartexte erlaubt, die mit ffff beginnen.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
# Unverändert übernommene Fremddateien.
SKIP = ("web/vendor/", "licenses/", "components/button/", "core/ui/fonts_data.cpp",
        "assets/fonts/")
PUBLIC_KEY = "aff4d0995b7d1e176c0c33ecb9e70dcd"
ADDRESSES = {"192.168.4.1", "127.0.0.1", "0.0.0.0"}
PNG_CHUNKS = {b"IHDR", b"PLTE", b"IDAT", b"IEND"}

CHECKS = [
    ("MAC-Adresse", r"\b(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}\b",
     lambda m: m[0][:2] in ("00", "02")),
    ("MAC-Adresse als Bytes", r"\bMac\s*\w*\s*\{\s*0x([0-9A-Fa-f]{2})(?:\s*,\s*(?:0x[0-9A-Fa-f]{1,2}|\d+)){5}\s*\}",
     lambda m: m[1] in ("00", "02")),
    ("Schlüssel (32 Hex-Zeichen)", r"(?<![0-9A-Za-z])[0-9a-fA-F]{32}(?![0-9A-Za-z])",
     lambda m: m[0].lower() == PUBLIC_KEY),
    ("E-Mail-Adresse", r"[A-Za-z0-9._+-]+@[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}",
     lambda m: m[0].endswith("@example.com")),
    ("lokaler Pfad", r"(?:/Users/|/home/|[A-Za-z]:\\Users\\)\w+", lambda m: False),
    ("serieller Anschluss",
     r"/dev/(?:cu|tty)\.?(?:usbmodem|usbserial|wchusbserial|USB|ACM)[-\w]+|\bCOM\d+\b",
     lambda m: False),
    ("IP-Adresse", r"(?<![\w.])(?:\d{1,3}\.){3}\d{1,3}(?![\w.]*\d)",
     lambda m: m[0] in ADDRESSES),
]


def png_problems(data):
    at, extra = 8, []
    while at + 8 <= len(data):
        length = int.from_bytes(data[at:at + 4], "big")
        kind = data[at + 4:at + 8]
        if kind not in PNG_CHUNKS:
            extra.append(kind.decode("latin-1"))
        at += 12 + length
    return extra


def main():
    names = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT).decode().split("\0")
    found, checked = [], 0
    for name in filter(None, names):
        path = ROOT / name
        if name.startswith(SKIP) or not path.is_file():
            continue
        data = path.read_bytes()
        checked += 1
        if name.endswith(".png"):
            found += [f"{name}: Metadaten im Bild ({kind})" for kind in png_problems(data)]
            continue
        if name.lower().endswith((".jpg", ".jpeg", ".heic", ".pdf")):
            found.append(f"{name}: Bildformat mit möglichen Metadaten, bitte prüfen")
            continue
        for number, line in enumerate(data.decode("utf-8", "replace").split("\n"), 1):
            for label, pattern, allowed in CHECKS:
                for match in re.finditer(pattern, line):
                    if label.startswith("Schlüssel") and name.startswith("test/") and match[0].startswith("ffff"):
                        continue  # erfundener Klartext, "ffff" = keine Restlaufzeit
                    if not allowed(match):
                        found.append(f"{name}:{number}: {label}: {match[0]}")
    for entry in found:
        print(entry)
    print(f"{checked} Dateien geprüft, {len(found)} Funde")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
