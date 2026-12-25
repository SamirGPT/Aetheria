#!/usr/bin/env python3
"""Empaquette et aligne un APK sans zipalign (absent de Termux aarch64).

- Reprend l'APK produit par `aapt2 link` (ressources compilées).
- Ajoute les bibliothèques natives lib/arm64-v8a/*.so NON compressées, alignées
  sur 16384 octets (compatibilité avec les pages mémoire 16 Ko d'Android 15).
- Stocke resources.arsc NON compressé et aligné sur 4 octets (Android 11+).
- Réécrit un ZIP déterministe (horodatages fixes, entrées triées, deflate 9).
- Vérifie l'alignement, les CRC et l'absence de DEX.

Usage:
  pack_apk.py <base.apk> <out_unsigned.apk> <lib_dir>
  pack_apk.py --verify-only <apk>
"""
import os
import struct
import sys
import zlib

FIXED_DOS_DATE = ((2009 - 1980) << 9) | (1 << 5) | 1
FIXED_DOS_TIME = 0
SO_ALIGN = 16384
DEFAULT_ALIGN = 4


def _deflate(raw):
    co = zlib.compressobj(9, zlib.DEFLATED, -15)
    return co.compress(raw) + co.flush()


def _inflate(raw):
    return zlib.decompress(raw, -15)


def read_zip(path):
    """Lit toutes les entrées d'un ZIP (méthodes 0 et 8 uniquement)."""
    data = open(path, "rb").read()
    eocd = data.rfind(b"PK\x05\x06")
    if eocd < 0 or len(data) - eocd < 22:
        raise SystemExit("ZIP invalide (EOCD absent) : " + path)
    (_, _, _, _, total, cd_size, cd_off, _) = struct.unpack("<IHHHHIIH", data[eocd:eocd + 22])
    if cd_off + cd_size > len(data):
        raise SystemExit("ZIP invalide (répertoire central tronqué) : " + path)
    entries = []
    p = cd_off
    for _ in range(total):
        if data[p:p + 4] != b"PK\x01\x02":
            raise SystemExit("ZIP invalide (en-tête central) : " + path)
        (_, vmade, vneed, flag, method, mtime, mdate, crc, csize, usize, nlen, elen, clen,
         disk, iattr, eattr, off) = struct.unpack("<IHHHHHHIIIHHHHHII", data[p:p + 46])
        if disk != 0:
            raise SystemExit("ZIP multi-disque non supporté")
        name_raw = data[p + 46:p + 46 + nlen]
        name = name_raw.decode("utf-8")
        p += 46 + nlen + elen + clen
        if data[off:off + 4] != b"PK\x03\x04":
            raise SystemExit("ZIP invalide (en-tête local) : " + name)
        l_nlen, l_elen = struct.unpack("<HH", data[off + 26:off + 30])
        dstart = off + 30 + l_nlen + l_elen
        raw = data[dstart:dstart + csize]
        if method == 0:
            content = raw
        elif method == 8:
            content = _inflate(raw)
        else:
            raise SystemExit("Méthode de compression non supportée (%d) : %s" % (method, name))
        if (zlib.crc32(content) & 0xffffffff) != crc or len(content) != usize:
            raise SystemExit("CRC/taille incohérents dans l'APK source : " + name)
        if eattr == 0:
            eattr = (0o100755 if name.endswith(".so") else 0o100644) << 16
        entries.append({"name": name, "raw": content, "crc": crc, "usize": usize, "eattr": eattr})
    return entries


def build(entries, out_path):
    entries = sorted(entries, key=lambda e: e["name"])
    out = bytearray()
    central = []
    for e in entries:
        name = e["name"].encode("utf-8")
        raw = e["raw"]
        crc = e["crc"]
        usize = e["usize"]
        if e["name"] == "resources.arsc" or e["name"].endswith(".so"):
            method = 0
            data = raw
            align = SO_ALIGN if e["name"].endswith(".so") else DEFAULT_ALIGN
        else:
            method = 8
            data = _deflate(raw)
            align = DEFAULT_ALIGN
        # Alignement du début des données locales : l'en-tête local fait 30 + len(name) octets,
        # on complète le champ « extra » par des zéros.
        pad = (align - ((len(out) + 30 + len(name)) % align)) % align
        extra = b"\x00" * pad
        local_off = len(out)
        out += struct.pack("<IHHHHHIIIHH", 0x04034b50, 20, 0, method, FIXED_DOS_TIME, FIXED_DOS_DATE,
                           crc, len(data), usize, len(name), len(extra))
        out += name + extra + data
        central.append((name, method, crc, len(data), usize, extra, local_off, e["eattr"]))
    cd_off = len(out)
    for name, method, crc, csize, usize, extra, local_off, eattr in central:
        out += struct.pack("<IHHHHHHIIIHHHHHII", 0x02014b50, 0x031E, 20, 0, method,
                           FIXED_DOS_TIME, FIXED_DOS_DATE, crc, csize, usize,
                           len(name), len(extra), 0, 0, 0, eattr, local_off)
        out += name + extra
    cd_size = len(out) - cd_off
    out += struct.pack("<IHHHHIIH", 0x06054b50, 0, 0, len(central), len(central), cd_size, cd_off, 0)
    with open(out_path, "wb") as f:
        f.write(out)


def verify(path, quiet=False):
    data = open(path, "rb").read()
    entries = read_zip(path)
    ok = True
    has_dex = False
    for e in entries:
        name = e["name"]
        # Retrouver l'offset local exact depuis le répertoire central
        if name.endswith(".dex"):
            has_dex = True
    eocd = data.rfind(b"PK\x05\x06")
    (_, _, _, _, total, cd_size, cd_off, _) = struct.unpack("<IHHHHIIH", data[eocd:eocd + 22])
    p = cd_off
    lines = []
    for _ in range(total):
        (_, _, _, _, method, mtime, mdate, crc, csize, usize, nlen, elen, clen,
         disk, iattr, eattr, off) = struct.unpack("<IHHHHHHIIIHHHHHII", data[p:p + 46])
        name = data[p + 46:p + 46 + nlen].decode()
        p += 46 + nlen + elen + clen
        l_nlen, l_elen = struct.unpack("<HH", data[off + 26:off + 30])
        dstart = off + 30 + l_nlen + l_elen
        if name.endswith(".so") or name == "resources.arsc":
            align = SO_ALIGN if name.endswith(".so") else DEFAULT_ALIGN
            good = (method == 0) and (dstart % align == 0)
            lines.append("  %-34s methode=%d offset=%d align=%d %s" % (name, method, dstart, align, "OK" if good else "ECHEC"))
            ok = ok and good
        else:
            lines.append("  %-34s methode=%d taille=%d" % (name, method, usize))
    if has_dex:
        lines.append("  ECHEC : DEX present (hasCode doit rester false)")
        ok = False
    if not ok or not quiet:
        for line in lines:
            print(line)
    if not ok:
        raise SystemExit("Vérification de l'APK échouée : " + path)
    if not quiet:
        print("  Vérification OK (%d entrées, aucun DEX)" % total)
    return 0


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--verify-only":
        return verify(sys.argv[2])
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    base, out, libdir = sys.argv[1], sys.argv[2], sys.argv[3]
    entries = read_zip(base)
    names = {e["name"] for e in entries}
    for root, _, files in os.walk(libdir):
        for f in sorted(files):
            if not f.endswith(".so"):
                continue
            path = os.path.join(root, f)
            content = open(path, "rb").read()
            rel = "lib/arm64-v8a/" + f
            entries = [e for e in entries if e["name"] != rel]
            entries.append({"name": rel, "raw": content, "crc": zlib.crc32(content) & 0xffffffff,
                            "usize": len(content), "eattr": 0o100755 << 16})
            print("  + %s (%d octets, stocké, aligné 16 Ko)" % (rel, len(content)))
    # Aucune bibliothèque d'une autre architecture ne doit subsister.
    entries = [e for e in entries if not e["name"].startswith("lib/") or e["name"].startswith("lib/arm64-v8a/")]
    build(entries, out)
    verify(out)
    print("APK non signé écrit : %s (%d octets)" % (out, os.path.getsize(out)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
