#!/usr/bin/env python3
"""Validates the rhythm files in app/src/main/assets/ritmos (arranger design 7.1) without Gradle.

Usage: python tools/check-ritmos.py [file-or-dir ...]   (default: the whole assets/ritmos tree)
Exit code 0 when every file is valid; prints one line per problem otherwise.
The JVM tests (RitmoTextTest, FactoryRitmosTest) apply the same rules with the app's own parser.
"""
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RITMOS = os.path.join(ROOT, "app", "src", "main", "assets", "ritmos")
KITS = os.path.join(ROOT, "app", "src", "main", "assets", "drumkits")
PRESETS = os.path.join(ROOT, "app", "src", "main", "assets", "presets", "factory")

SHORT = ["BUM", "CX", "PLM", "TG", "TM", "TA", "CHF", "CHA", "ATQ", "CND", "P1", "P2", "P3", "P4", "P5", "P6"]
PARTS = ["INTRO", "A", "B", "AA", "AB", "BA", "BB", "FINAL"]
FILLS = {"AA", "AB", "BA", "BB"}
SYMBOLS = set(".xXgf234mMsStT")
# Acompaniment (acomp design 3): tonal tracks, one character a step.
TONAL = {"BAI": set(".123456789^v-g"), "ACO": set(".xXg-"), "PAD": set(".xXg-w")}
PRESET_KEYS = ("BAIXO", "ACORDE", "PAD")
HEADER = {
    "nome", "categoria", "bpm", "compasso", "passos", "batida", "swing", "kit", "P1", "P2", "P3", "P4", "P5", "P6",
    "BAIXO", "ACORDE", "PAD", "troca", "setima",
}
REQUIRED = {"nome", "categoria", "bpm", "compasso", "passos", "kit"}
CATEGORIES = {"brasil": "Brasil", "rock-pop": "Rock e Pop", "groove": "Groove", "latino-jazz": "Latino e Jazz"}
# Arranger design 6.3: the named percussion sounds (assets/percussao.json).
PERC = {
    "surdo", "surdo-2", "tamborim", "caixa-samba", "repique", "pandeiro", "agogo", "ganza", "caxixi", "shaker",
    "guiro", "cuica", "triangulo", "zabumba", "conga", "conga-grave", "bongo", "timbal", "timbales", "clave",
    "cowbell", "cowbell-latino", "pandeirola", "maracas", "chocalho-axe", "atabaque",
}
# The two new factory kits are added by the models front; accept their ids before the files exist.
KIT_IDS = {"09-estudio", "10-latino"}
if os.path.isdir(KITS):
    KIT_IDS |= {f[:-5] for f in os.listdir(KITS) if f.endswith(".json")}
PRESET_STEMS = {f[:-5] for f in os.listdir(PRESETS) if f.endswith(".json")} if os.path.isdir(PRESETS) else None


def check(path):
    errs = []
    head = {}
    parts = {}
    cur = None
    with open(path, encoding="utf-8") as fh:
        lines = fh.read().splitlines()
    for n, raw in enumerate(lines, 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            cur = line[1:-1].strip()
            if cur not in PARTS:
                errs.append(f"{n}: parte desconhecida [{cur}]")
                cur = None
            elif cur in parts:
                errs.append(f"{n}: parte [{cur}] repetida")
            else:
                parts[cur] = {}
            continue
        if cur is None and "=" in line:
            k, v = (x.strip() for x in line.split("=", 1))
            if k not in HEADER:
                errs.append(f"{n}: chave desconhecida '{k}'")
            head[k] = v
            continue
        if cur is None:
            errs.append(f"{n}: linha fora de uma parte: {raw!r}")
            continue
        bits = line.split(None, 1)
        key = bits[0]
        steps = "".join(bits[1].split()).replace("|", "") if len(bits) > 1 else ""
        if key not in SHORT and key not in TONAL:
            errs.append(f"{n}: trilha desconhecida '{key}'")
            continue
        if key in parts[cur]:
            errs.append(f"{n}: trilha {key} repetida em [{cur}]")
        bad = set(steps) - TONAL.get(key, SYMBOLS)
        if bad:
            errs.append(f"{n}: símbolos inválidos {''.join(sorted(bad))!r}")
        if not steps:
            errs.append(f"{n}: trilha {key} sem passos")
        parts[cur][key] = steps

    for k in REQUIRED - head.keys():
        errs.append(f"falta '{k} = ...' no cabeçalho")
    try:
        bar = int(head.get("passos", "16"))
        assert 1 <= bar <= 64
    except (ValueError, AssertionError):
        errs.append("passos deve ser um inteiro de 1 a 64")
        bar = 16
    try:
        bpm = float(head.get("bpm", "100"))
        assert 40 <= bpm <= 240
    except (ValueError, AssertionError):
        errs.append("bpm deve ficar entre 40 e 240")
    if head.get("batida", "4") not in ("3", "4"):
        errs.append("batida deve ser 3 ou 4")
    try:
        sw = int(head.get("swing", "50"))
        assert 50 <= sw <= 75
    except (ValueError, AssertionError):
        errs.append("swing deve ficar entre 50 e 75")
    if head.get("kit") and head["kit"] not in KIT_IDS:
        errs.append(f"kit '{head['kit']}' não existe (conhecidos: {', '.join(sorted(KIT_IDS))})")
    for p in ("P1", "P2", "P3", "P4", "P5", "P6"):
        if p in head and head[p] not in PERC:
            errs.append(f"{p} = '{head[p]}' não é um som de percussão conhecido")
    for k in PRESET_KEYS:
        v = head.get(k)
        if v is None:
            continue
        stem = v.removeprefix("factory:")
        if not v or any(c.isspace() for c in v):
            errs.append(f"{k} deve ser o nome de um preset")
        elif PRESET_STEMS is not None and stem not in PRESET_STEMS:
            errs.append(f"{k} = '{v}': preset não existe em assets/presets/factory")
    beats = max(1, bar // int(head.get("batida", "4"))) if head.get("batida", "4") in ("3", "4") else 4
    if "troca" in head:
        try:
            tb = [int(x) for x in head["troca"].split(",")]
        except ValueError:
            errs.append("troca deve ser uma lista de tempos, como 1,3")
            tb = []
        for b in tb:
            if not 1 <= b <= beats:
                errs.append(f"troca = {b}: o compasso tem {beats} tempos")
        if len(set(tb)) != len(tb):
            errs.append("troca repete um tempo")
    if head.get("setima", "não").lower() not in ("sim", "não", "nao"):
        errs.append("setima deve ser 'sim' ou 'não'")
    folder = os.path.basename(os.path.dirname(path))
    if folder in CATEGORIES and head.get("categoria") != CATEGORIES[folder]:
        errs.append(f"categoria deve ser '{CATEGORIES[folder]}' nesta pasta")

    if "A" not in parts:
        errs.append("falta a parte [A]")
    if not any(f in parts for f in FILLS):
        errs.append("falta pelo menos uma virada ([AA], [AB], [BA] ou [BB])")
    for name, tracks in parts.items():
        if not tracks:
            errs.append(f"[{name}] vazia")
            continue
        lens = {len(s) for s in tracks.values()}
        if len(lens) != 1:
            errs.append(f"[{name}]: trilhas com tamanhos diferentes {sorted(lens)}")
            continue
        size = lens.pop()
        if size > 64:
            errs.append(f"[{name}]: {size} passos (máximo 64)")
        if size % bar:
            errs.append(f"[{name}]: {size} passos não é múltiplo de passos = {bar}")
        if name in FILLS and size != bar:
            errs.append(f"[{name}]: uma virada tem exatamente 1 compasso ({bar} passos), tem {size}")
        # "nenhum passo ligado" is about the drums: tonal lines alone do not make a part.
        if not any(c != "." for k, s in tracks.items() if k in SHORT for c in s):
            errs.append(f"[{name}]: nenhum passo ligado")
        for key, s in tracks.items():
            if key in ("P1", "P2", "P3", "P4", "P5", "P6") and head.get(key) is None and any(c != "." for c in s):
                errs.append(f"[{name}]: {key} toca mas não tem som declarado ('{key} = ...')")
    return errs


def main(args):
    targets = args or [RITMOS]
    files = []
    for t in targets:
        if os.path.isdir(t):
            for d, _, fs in os.walk(t):
                files += [os.path.join(d, f) for f in fs if f.endswith(".txt")]
        else:
            files.append(t)
    bad = 0
    for f in sorted(files):
        for e in check(f):
            print(f"{os.path.relpath(f, ROOT)}: {e}")
            bad += 1
    print(f"{len(files)} ritmos, {bad} problemas")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
