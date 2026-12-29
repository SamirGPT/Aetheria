#!/usr/bin/env python3
"""Extrait les sous-titres (manuels ou automatiques) d'une vidéo YouTube.

Usage :
    python3 tools/yt_subs.py URL [URL ...] [-o DOSSIER] [--lang fr,en]

Aucune dépendance externe : interroge la page publique YouTube, récupère les
pistes de sous-titres (captionTracks) puis télécharge la piste choisie au
format JSON (timedtext) pour produire un transcript lisible :

    [00:12] texte de la légende
    ...

Le script enregistre aussi les métadonnées (titre, chaîne, identifiant) et
les pistes disponibles dans un fichier .meta.txt à côté du transcript.
"""
from __future__ import annotations

import argparse
import html
import json
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
from pathlib import Path

UA = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/124.0 Safari/537.36")


def video_id(url_or_id: str) -> str:
    s = url_or_id.strip()
    if re.fullmatch(r"[A-Za-z0-9_-]{11}", s):
        return s
    u = urllib.parse.urlparse(s)
    q = urllib.parse.parse_qs(u.query)
    if "v" in q and q["v"]:
        return q["v"][0]
    if u.netloc.endswith("youtu.be"):
        return u.path.lstrip("/").split("/")[0]
    m = re.search(r"/(?:shorts|embed|live)/([A-Za-z0-9_-]{11})", u.path)
    if m:
        return m.group(1)
    raise SystemExit(f"Impossible d'extraire l'identifiant de la vidéo : {url_or_id}")


def fetch(url: str, timeout: int = 25) -> bytes:
    req = urllib.request.Request(url, headers={
        "User-Agent": UA,
        "Accept-Language": "fr-FR,fr;q=0.9,en-US;q=0.8,en;q=0.7",
    })
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def extract_player_response(page: str) -> dict:
    # Plusieurs formes possibles selon les variantes A/B de YouTube.
    for pat in (r"ytInitialPlayerResponse\s*=\s*(\{.+?\})\s*;\s*(?:var|const|let|</script>)",
                r'ytInitialPlayerResponse\s*=\s*(\{".*?\})\s*;\s*</script>'):
        m = re.search(pat, page, re.S)
        if m:
            try:
                return json.loads(m.group(1))
            except json.JSONDecodeError:
                continue
    # Repli : on cherche directement le bloc captionTracks.
    m = re.search(r'"captionTracks":(\[.*?\])', page, re.S)
    if m:
        try:
            return {"captions": {"playerCaptionsTracklistRenderer": {
                "captionTracks": json.loads(m.group(1))}}}
        except json.JSONDecodeError:
            pass
    return {}


def extract_title(page: str) -> str:
    for pat in (r'<meta name="title" content="([^"]*)"',
                r'"title":\s*"([^"]{3,200})"'):
        m = re.search(pat, page)
        if m:
            return html.unescape(m.group(1))
    return "?"


def extract_author(page: str) -> str:
    m = re.search(r'"ownerChannelName":\s*"([^"]*)"', page)
    if m:
        return m.group(1)
    m = re.search(r'<link itemprop="name" content="([^"]*)"', page)
    return html.unescape(m.group(1)) if m else "?"


def pick_track(tracks: list[dict], langs: list[str]) -> dict | None:
    # Priorité : langue demandée (manuelle puis auto), sinon anglais, sinon 1re.
    for lang in langs:
        for kind in (None, "asr"):
            for t in tracks:
                if t.get("languageCode", "").startswith(lang) and t.get("kind") == kind:
                    return t
        for t in tracks:
            if t.get("languageCode", "").startswith(lang):
                return t
    for t in tracks:
        if t.get("languageCode", "").startswith("en") and t.get("kind") != "asr":
            return t
    for t in tracks:
        if t.get("languageCode", "").startswith("en"):
            return t
    return tracks[0] if tracks else None


def fmt_ts(sec: float) -> str:
    sec = max(0.0, float(sec))
    h = int(sec // 3600)
    m = int((sec % 3600) // 60)
    s = int(sec % 60)
    return f"{h:d}:{m:02d}:{s:02d}" if h else f"{m:02d}:{s:02d}"


def decode_timedtext(data: bytes) -> list[tuple[float, float, str]]:
    text = data.decode("utf-8", "ignore").strip()
    lines: list[tuple[float, float, str]] = []
    if not text:
        return lines
    # 1) JSON (fmt=json3)
    if text.startswith("{"):
        try:
            j = json.loads(text)
            for ev in j.get("events", []):
                segs = ev.get("segs")
                if not segs:
                    continue
                s = "".join(seg.get("utf8", "") for seg in segs)
                s = s.replace("\n", " ").strip()
                if s:
                    t = float(ev.get("tStartMs", 0)) / 1000.0
                    d = float(ev.get("dDurationMs", 0)) / 1000.0
                    lines.append((t, t + d, s))
            return lines
        except json.JSONDecodeError:
            pass
    # 2) XML classique
    for m in re.finditer(r'<text start="([\d.]+)" dur="([\d.]+)"[^>]*>(.*?)</text>', text, re.S):
        t = float(m.group(1)); d = float(m.group(2))
        body = html.unescape(m.group(3))
        body = re.sub(r"<[^>]+>", "", body).replace("\n", " ").strip()
        if body:
            lines.append((t, t + d, body))
    return lines


def fetch_transcript(track: dict) -> list[tuple[float, float, str]]:
    base = track.get("baseUrl", "")
    if not base:
        return []
    # On tente json3 puis xml ; fmt=json3 donne des segments propres.
    for suffix in ("&fmt=json3", ""):
        try:
            data = fetch(base + suffix)
            lines = decode_timedtext(data)
            if lines:
                return lines
        except Exception as e:  # noqa: BLE001
            print(f"  ! échec téléchargement ({suffix or 'xml'}): {e}", file=sys.stderr)
    return []


def merge_lines(raw: list[tuple[float, float, str]], gap: float = 1.6, max_chars: int = 120):
    """Regroupe les fragments auto-générés en phrases lisibles."""
    out: list[tuple[float, float, str]] = []
    for t0, t1, s in raw:
        if out:
            pt0, pt1, ps = out[-1]
            end = ps[-1] if ps else ""
            if t0 - pt1 <= gap and len(ps) + 1 + len(s) <= max_chars and end not in ".!?:;":
                sep = "" if end in "'’-" or s[:1] in ".,!?;:)" else " "
                out[-1] = (pt0, t1, ps + sep + s)
                continue
        out.append((t0, t1, s))
    return out


def decode_vtt(data: bytes) -> list[tuple[float, float, str]]:
    text = data.decode("utf-8", "ignore").replace("\r", "")
    lines: list[tuple[float, float, str]] = []
    blocks = re.split(r"\n\s*\n", text)
    ts_re = re.compile(r"(\d+):(\d+):(\d+)[.,](\d+)\s*-->\s*(\d+):(\d+):(\d+)[.,](\d+)")
    for b in blocks:
        rows = [r.strip() for r in b.split("\n") if r.strip()]
        for i, r in enumerate(rows):
            m = ts_re.search(r)
            if not m:
                continue
            g = [int(x) for x in m.groups()]
            t0 = g[0] * 3600 + g[1] * 60 + g[2] + g[3] / 1000.0
            t1 = g[4] * 3600 + g[5] * 60 + g[6] + g[7] / 1000.0
            body = " ".join(x for x in rows[i + 1:] if not x.startswith("<") or x.endswith(">"))
            body = re.sub(r"<[^>]+>", "", body).strip()
            if body:
                lines.append((t0, t1, body))
            break
    return lines


def parse_caption_file(path: Path) -> list[tuple[float, float, str]]:
    data = path.read_bytes()
    if path.suffix == ".json3":
        return decode_timedtext(data)
    return decode_vtt(data)


def process_ytdlp(url: str, outdir: Path, langs: list[str]) -> bool:
    """Extrait les sous-titres via yt-dlp (contourne les blocages timedtext)."""
    exe = shutil.which("yt-dlp")
    if not exe:
        return False
    vid = video_id(url)
    print(f"  [yt-dlp] {vid}")
    with tempfile.TemporaryDirectory(prefix="ytsubs_") as td:
        tmp = Path(td)
        cmd = [exe, "--skip-download", "--write-subs", "--write-auto-subs", "--write-info-json",
               "--sub-langs", ",".join(f"{l}.*" for l in langs) + f",{langs[0]}",
               "--sub-format", "json3/vtt", "--no-warnings", "--no-progress",
               "-o", str(tmp / "%(id)s.%(ext)s"), url]
        try:
            subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           timeout=120, check=False)
        except Exception as e:  # noqa: BLE001
            print(f"  ! yt-dlp: {e}", file=sys.stderr)
            return False
        info_path = next(tmp.glob(f"{vid}.*.info.json"), None)
        info = {}
        if info_path and info_path.exists():
            try:
                info = json.loads(info_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                info = {}
        title = info.get("title") or "?"
        author = info.get("channel") or info.get("uploader") or "?"
        if title == "?":
            # Repli : la page watch contient le titre et la chaîne.
            meta = (pr_title := {})
            page = fetch(f"https://www.youtube.com/watch?v={vid}&hl=en").decode("utf-8", "ignore")
            pr_title = extract_title(page)
            if pr_title and pr_title != "?":
                title = pr_title
            a = extract_author(page)
            if a and a != "?":
                author = a
        # Choisit le meilleur fichier : manuel avant auto, langue préférée d'abord.
        files = sorted(tmp.glob(f"{vid}.*"))
        files = [f for f in files if f.suffix in (".json3", ".vtt")]
        if not files:
            print("  ! yt-dlp n'a produit aucun sous-titre", file=sys.stderr)
            return False

        def score(f: Path):
            name = f.name
            auto = ("orig" in name) or ("auto" in name)
            sub_lang = name.split(".")[1] if name.count(".") >= 2 else ""
            lp = next((i for i, l in enumerate(langs) if sub_lang.startswith(l)), 99)
            return (0 if name.endswith(".json3") else 1, lp, 1 if auto else 0, name)

        # yt-dlp nomme les pistes manuelles "en" et les auto "en-orig"/"en-en".
        manual = [f for f in files if f.name.endswith(f".{langs[0]}.json3") or f.name.endswith(f".{langs[0]}.vtt")]
        chosen = sorted(manual or files, key=score)[0]
        raw = parse_caption_file(chosen)
        if not raw:
            print("  ! sous-titre illisible", file=sys.stderr)
            return False
        merged = merge_lines(raw)
        outdir.mkdir(parents=True, exist_ok=True)
        slug = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")[:48] or "video"
        base = outdir / f"{vid}_{slug}"
        meta = [f"url: {url}", f"id: {vid}", f"title: {title}", f"author: {author}",
                f"backend: yt-dlp", f"file: {chosen.name}", f"segments: {len(raw)}",
                f"lines: {len(merged)}"]
        base.with_suffix(".meta.txt").write_text("\n".join(meta) + "\n", encoding="utf-8")
        with base.with_suffix(".txt").open("w", encoding="utf-8") as f:
            f.write(f"# {title} — {author}\n# {url}\n# piste {chosen.name}\n\n")
            for t0, _t1, s in merged:
                f.write(f"[{fmt_ts(t0)}] {s}\n")
        words = sum(len(s.split()) for _, _, s in merged)
        print(f"  ✓ {base.with_suffix('.txt')} ({len(merged)} lignes, ~{words} mots)")
        return True


def process(url: str, outdir: Path, langs: list[str]) -> bool:
    vid = video_id(url)
    print(f"→ {vid} : {url}")
    page = fetch(f"https://www.youtube.com/watch?v={vid}&hl=en").decode("utf-8", "ignore")
    title = extract_title(page)
    author = extract_author(page)
    pr = extract_player_response(page)
    tracks = (pr.get("captions", {})
                .get("playerCaptionsTracklistRenderer", {})
                .get("captionTracks", []))
    if not tracks:
        # Repli : la page contient parfois les pistes sans response complète.
        m = re.search(r'"captionTracks":(\[.*?\])', page, re.S)
        if m:
            try:
                tracks = json.loads(m.group(1))
            except json.JSONDecodeError:
                tracks = []
    print(f"  titre  : {title}")
    print(f"  chaîne : {author}")
    print(f"  pistes : {len(tracks)}")
    for t in tracks:
        name = t.get("name", {})
        if isinstance(name, dict):
            name = name.get("simpleText") or "".join(r.get("text", "") for r in name.get("runs", []))
        print(f"    - {t.get('languageCode')} [{t.get('kind', 'manuel')}] {name}")
    if not tracks:
        print("  ! aucune piste de sous-titres disponible", file=sys.stderr)
        return False
    track = pick_track(tracks, langs)
    print(f"  choisie: {track.get('languageCode')} [{track.get('kind', 'manuel')}]")
    raw = fetch_transcript(track)
    if not raw:
        print("  ! transcript direct vide (timedtext bloqué) → repli yt-dlp", file=sys.stderr)
        return process_ytdlp(url, outdir, langs)
    merged = merge_lines(raw)
    outdir.mkdir(parents=True, exist_ok=True)
    slug = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")[:48] or "video"
    base = outdir / f"{vid}_{slug}"
    meta = [
        f"url: {url}",
        f"id: {vid}",
        f"title: {title}",
        f"author: {author}",
        f"track: {track.get('languageCode')} ({track.get('kind', 'manual')})",
        f"segments: {len(raw)}",
        f"lines: {len(merged)}",
        "tracks:",
    ]
    for t in tracks:
        name = t.get("name", {})
        if isinstance(name, dict):
            name = name.get("simpleText") or "".join(r.get("text", "") for r in name.get("runs", []))
        meta.append(f"  - {t.get('languageCode')} [{t.get('kind', 'manual')}] {name}")
    base.with_suffix(".meta.txt").write_text("\n".join(meta) + "\n", encoding="utf-8")
    with base.with_suffix(".txt").open("w", encoding="utf-8") as f:
        f.write(f"# {title} — {author}\n# {url}\n# piste {track.get('languageCode')} ({track.get('kind', 'manual')})\n\n")
        for t0, _t1, s in merged:
            f.write(f"[{fmt_ts(t0)}] {s}\n")
    words = sum(len(s.split()) for _, _, s in merged)
    print(f"  ✓ {base.with_suffix('.txt')} ({len(merged)} lignes, ~{words} mots)")
    return True


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("urls", nargs="+", help="URL(s) ou identifiant(s) YouTube")
    ap.add_argument("-o", "--out", default="docs/research/transcripts", help="dossier de sortie")
    ap.add_argument("--lang", default="en,fr", help="langues préférées, séparées par des virgules")
    ap.add_argument("--backend", choices=["auto", "yt-dlp", "direct"], default="auto",
                    help="auto : timedtext puis yt-dlp ; yt-dlp : forcer yt-dlp ; direct : timedtext seul")
    args = ap.parse_args()
    langs = [x.strip().lower() for x in args.lang.split(",") if x.strip()]
    ok = 0
    for u in args.urls:
        try:
            if args.backend == "yt-dlp":
                ok += int(process_ytdlp(u, Path(args.out), langs))
            else:
                ok += int(process(u, Path(args.out), langs))
        except Exception as e:  # noqa: BLE001
            print(f"  ! erreur pour {u}: {type(e).__name__}: {e}", file=sys.stderr)
    print(f"\n{ok}/{len(args.urls)} transcript(s) extrait(s).")
    return 0 if ok == len(args.urls) else 1


if __name__ == "__main__":
    raise SystemExit(main())
