#!/usr/bin/env python3
"""Build a reviewed Character Creator dictionary inventory from extracted QM data.

This tool never translates text.  It normalizes the actual English display values
from Qt catalogs and reuses only existing, non-empty human-reviewed translations.
The remaining entries are written separately for manual contextual translation.
"""

from __future__ import annotations

import json
import os
import re
from collections import Counter, defaultdict
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
CHINESE_ROOT = ROOT.parent
QM_SOURCES = ROOT / "build" / "extraction" / "qm_sources.json"
CURRENT_DICTIONARY = ROOT / "source" / "translations" / "dictionary_ui_zh.json"
MANUAL_DICTIONARY = ROOT / "source" / "review" / "manual_core_zh.json"
OUTPUT_DICTIONARY = ROOT / "source" / "translations" / "dictionary_qm_zh.json"
OUTPUT_PENDING = ROOT / "source" / "review" / "qm_pending_zh.json"
OUTPUT_PROVENANCE = ROOT / "source" / "review" / "qm_inventory.json"

HAN_RE = re.compile(r"[\u3400-\u9fff]")
PLACEHOLDER_RE = re.compile(r'%(?:L?\d{1,2}|n)')
ENGLISH_RE = re.compile(r"[A-Za-z]")
INTERNAL_RE = re.compile(
    r"^(?:[A-Z]:[\\/]|https?://|www\.|qrc:/|<!DOCTYPE|//|"
    r"[a-zA-Z_][\w.]*::|\$\{|#[0-9A-Fa-f]{3,8}$)"
)
PASS_THROUGH_RE = re.compile(
    r"^(?:[A-Z]|F\d{1,2}|Esc|Del|CC\d\+?|CC5 HD|SubD \d|\*\.[A-Za-z0-9]+|"
    r"\d+(?:\.\d+)?x|\d+\s*[xX]\s*\d+|\d+mm|&?(?:BVH|FBX|GoZ|G3|CC3)|"
    r"Bmp|Png|Tga|Exr|Jpg|i&?Avatar|&?Transformer|SubstancePainter|"
    r"Accu\s*RIG|omniverse://|X[+-]|Y[+-]|A-A|Sp|Un|Us|Alt|N/A|"
    r"Character Creator(?: \d)?|iClone(?: \d)?|AccuRIG|AccuPOSE|ActorMIXER|"
    r"AI Studio|Headshot|Motion Director|Substance(?: Painter)?|GoZ|CC GoZ Plus|"
    r"BuildingGen|SkinGen(?: Premium)?|InstaLOD|Omniverse|PopcornFX|ActorCore|"
    r"actorBUILD|Motion LIVE|CC5 MetaHuman|MetaHuman|Iray|Maya|Unity|3ds ?Max|"
    r"AiGen|HumanI[Kk]|PopVideo|ActorScan|CCSkinGen|Headshot(?: ?[23]| v2)|LightRoom|"
    r"OpenGL\s*\(\s*Y\+\s*\)|DirectX\s*\(\s*Y-\s*\)|DirectX (?:9|11)|"
    r"US&D \(Omniverse\)|"
    r"CC&?[13]|CC3&?\+|CC3\+ HD|G3 (?:Plus|Wing|Human|Spine|Animal)|"
    r"[UV]\s*:|CPU\s*:|IES\s*:|EV100\s*:|LOD [12]|SubD|Jpeg|Tiff|hh:mm:ss|"
    r"iClone G[1235]|Blender-2\.8)$",
    re.IGNORECASE,
)

SHORTCUT_RE = re.compile(
    r"^(?:(?:Ctrl|Alt|Shift)(?:\+(?:Ctrl|Alt|Shift|F\d{1,2}|[A-Z0-9]))+|"
    r"F\d{1,2}|(?:LMB|MMB|RMB)(?:[+/](?:LMB|MMB|RMB))?|"
    r"[A-Z]\s*\+\s*(?:LMB|MMB|RMB))$",
    re.IGNORECASE,
)
FILE_FILTER_RE = re.compile(
    r"^(?:(?:jpg|jpeg|bmp|gif|png|tga|tif|tiff|exr|avi|wmv|rm|rmvb|mpeg|mpg|"
    r"mpe|mp4|mkv|asf|asx|wm|flv|mov|iwidget|popvideo|tif)(?:\s+(?:jpg|jpeg|bmp|gif|"
    r"png|tga|tif|tiff|exr|avi|wmv|rm|rmvb|mpeg|mpg|mpe|mp4|mkv|asf|asx|flv|"
    r"mov|iwidget|popvideo|tif)){2,}|(?:\*\.[A-Za-z0-9]+\s*)+|"
    r"[A-Za-z0-9]+\s*\(\s*\*\.[A-Za-z0-9]+\s*\)|"
    r"[\w .-]+\.(?:txt|ini|json|xml|qml|qm|png|jpg|jpeg|bmp|tga|tif|tiff|exr|"
    r"avi|wmv|mpeg|mpg|mp4|mkv|mov|fbx|obj|bvh|usd|usda|usdc))$",
    re.IGNORECASE,
)
IDENTIFIER_RE = re.compile(
    r"^(?:play_[a-z_]+|(?:Sort|Fly|Cam)[A-Z][A-Za-z0-9_]*|DoEsc|"
    r"Script\d+|_[A-Za-z][A-Za-z0-9_]*|[LR]_[A-Za-z][A-Za-z0-9_]*|"
    r"\d{2}_[A-Za-z][A-Za-z0-9_]*|[A-Za-z]+_[A-Za-z][A-Za-z0-9_]*|"
    r"CCslider|ccslider)$"
)
PHONEME_TEST_RE = re.compile(
    r"^(?:(?:BMP|TLD|WOO|Ah|Th|Oh|Fv|FV|EE)(?:\s+(?:BMP|TLD|WOO|Ah|Th|Oh|Fv|FV|EE))+|"
    r"Extend\s+faf\s+fafa)$",
    re.IGNORECASE,
)
TEST_PLACEHOLDER_RE = re.compile(r"^(?:.*\s)?x{4,}(?:\s+x{4,}){2,}$", re.IGNORECASE)


def load_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def translation_table(data):
    if not isinstance(data, dict):
        return None
    nested = data.get("translations")
    if isinstance(nested, dict):
        return nested
    # Only accept a flat dictionary when all values are strings.
    if data and all(isinstance(k, str) and isinstance(v, str) for k, v in data.items()):
        return data
    return None


def useful_translation(source: str, target: str) -> bool:
    if not isinstance(target, str):
        return False
    target = target.strip()
    return bool(target and target != source and HAN_RE.search(target) and
                '\ufffd' not in target and
                Counter(PLACEHOLDER_RE.findall(source)) == Counter(PLACEHOLDER_RE.findall(target)))


def normalized_display(text: str) -> str:
    text = text.replace("&&", "\0").replace("&", "").replace("\0", "&")
    text = text.replace("…", "...")
    text = re.sub(r"\s+", " ", text.strip())
    text = re.sub(r"\s+([:;,.!?])", r"\1", text)
    return text.casefold()


def visible_english(text: str) -> bool:
    if not isinstance(text, str):
        return False
    text = text.strip()
    if not text or len(text) > 1200 or not ENGLISH_RE.search(text) or HAN_RE.search(text):
        return False
    if INTERNAL_RE.search(text):
        return False
    if PASS_THROUGH_RE.fullmatch(text):
        return False
    if SHORTCUT_RE.fullmatch(text) or FILE_FILTER_RE.fullmatch(text):
        return False
    extension_tokens = {
        "jpg", "jpeg", "bmp", "gif", "png", "tga", "tif", "tiff", "exr", "hdr",
        "avi", "wmv", "rm", "rmvb", "mpeg", "mpg", "mpe", "mp4", "mkv", "asf",
        "asx", "wm", "flv", "mov", "iwidget", "popvideo",
    }
    if len(text.split()) >= 3 and all(token.casefold() in extension_tokens for token in text.split()):
        return False
    if ";;" in text and re.fullmatch(r"(?:[^;]+\(\s*(?:\*\.[A-Za-z0-9]+\s*)+\)(?:;;)?)+", text):
        return False
    if IDENTIFIER_RE.fullmatch(text):
        return False
    if PHONEME_TEST_RE.fullmatch(text):
        return False
    if TEST_PLACEHOLDER_RE.fullmatch(text):
        return False
    if text in {
        "&ICIray", "HumanIK :", "Human IK :", "MotionBuilder", "Motion Builder",
        "US&D(Omniverse)", "USD (Omniverse)", "3ds Max / Unreal",
        "iClone / Maya / Blender", "iClone Character Creator",
        "iclone reallusion character-creator", "character-creator-4",
        "Character Creator G1", "Character Creator G3", "Character Creator G3+",
        "Fbx Key (*.FbxKey)", "Obj Key (*.ObjKey)",
    }:
        return False
    if re.fullmatch(
        r"(?:LOD [12] \(\d+\)|\d+:\d+ \(\d+x\d+\)|iP(?:ad|hone) \(\d+x\d+\)|"
        r"DVD (?:PAL|NTSC) \(\d+x\d+\)|HD (?:720p|1080p) \(\d+x\d+\))",
        text,
        re.IGNORECASE,
    ):
        return False
    if text in {"Form", "Dialog", "MainWindow", "QWidget", "QDialog"}:
        return False
    if re.fullmatch(r"[A-Z0-9_]{2,}", text) and " " not in text:
        return False
    return True


def collect_memory():
    values = defaultdict(Counter)
    origins = defaultdict(lambda: defaultdict(list))
    for path in memory_paths():
        if path in {OUTPUT_DICTIONARY, OUTPUT_PENDING, OUTPUT_PROVENANCE}:
            continue
        try:
            table = translation_table(load_json(path))
        except (OSError, UnicodeError, json.JSONDecodeError):
            continue
        if not table:
            continue
        for source, target in table.items():
            if isinstance(source, str) and useful_translation(source, target):
                cleaned = target.strip()
                values[source][cleaned] += 1
                origins[source][cleaned].append(str(path.relative_to(CHINESE_ROOT)))

    resolved = {}
    provenance = {}
    for source, counts in values.items():
        best, best_count = counts.most_common(1)[0]
        # Conflicting one-off translations need manual review.  A value used by
        # multiple dictionaries is accepted when it has the strongest support.
        tied = [value for value, count in counts.items() if count == best_count]
        if len(tied) == 1:
            resolved[source] = best
            provenance[source] = origins[source][best]

    # Explicit CC dictionaries are reviewed in the target application's
    # context and therefore take precedence over cross-product terminology
    # conflicts.  Later batches override earlier batches intentionally.
    priority_paths = [
        ROOT / "source" / "review" / "dictionary_iclone_official_zh.json",
        # Preserve previously reviewed CC entries when cross-product votes
        # change after cleaning build directories. Explicit corrections win.
        OUTPUT_DICTIONARY,
        ROOT / "source" / "review" / "manual_core_zh.json",
        *sorted((ROOT / "source" / "review").glob("qm_batch_*_zh.json")),
        CURRENT_DICTIONARY,
    ]
    for path in priority_paths:
        if not path.exists():
            continue
        table = translation_table(load_json(path)) or {}
        for source, target in table.items():
            if isinstance(source, str) and useful_translation(source, target):
                resolved[source] = target.strip()
                provenance[source] = [str(path.relative_to(CHINESE_ROOT))]
    return resolved, provenance


def memory_paths():
    # Prune before descending. Skipping individual files after rglob still
    # walks dependency runtimes and every generated build tree.
    excluded = {'_thirdparty', '.git', '__pycache__', '.venv', 'node_modules', 'build', 'dist'}
    for directory, directories, filenames in os.walk(CHINESE_ROOT, followlinks=False):
        directories[:] = sorted(name for name in directories if name.casefold() not in excluded)
        for name in sorted(filenames):
            if name.casefold().endswith('.json'):
                yield Path(directory) / name


def collect_qm_display_strings(qm_data):
    contexts = defaultdict(set)
    files = defaultdict(set)
    for source, records in qm_data.items():
        base_records = []
        for record in records:
            stem = Path(record.get("file", "")).stem.lower()
            if not re.search(r"_(?:de|ja|zh_cn|zh_tw)$", stem):
                base_records.append(record)
        if not base_records:
            continue
        candidates = []
        if visible_english(source) and not source.startswith("["):
            candidates.append(source.strip())
        # Internal catalog IDs (for example "[CCAutoRig] Reset") are not
        # painted by Qt.  Their English translation in the unsuffixed catalog
        # is the actual display string.  Localized catalogs are deliberately
        # excluded here so German/Japanese labels cannot enter the Chinese
        # runtime dictionary.
        for record in base_records:
            display = record.get("translation", "")
            if visible_english(display):
                candidates.append(display.strip())
        for display in candidates:
            for record in base_records:
                context = record.get("context")
                file_name = record.get("file")
                if context:
                    contexts[display].add(context)
                if file_name:
                    files[display].add(file_name)
    return contexts, files


def write_dictionary(path: Path, dictionary_id: str, translations: dict[str, str]):
    payload = {
        "schema": "sp-translation-v1",
        "id": dictionary_id,
        "translations": dict(sorted(translations.items(), key=lambda item: item[0].casefold())),
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main():
    qm_data = load_json(QM_SOURCES)
    contexts, files = collect_qm_display_strings(qm_data)
    memory, memory_origins = collect_memory()
    normalized_memory = defaultdict(Counter)
    normalized_origins = defaultdict(lambda: defaultdict(list))
    for source, target in memory.items():
        key = normalized_display(source)
        normalized_memory[key][target] += 1
        normalized_origins[key][target].extend(memory_origins.get(source, []))

    translated = {}
    pending = {}
    provenance = {}
    for source in sorted(contexts, key=str.casefold):
        if source in memory:
            translated[source] = memory[source]
            reused_from = memory_origins.get(source, [])
        else:
            normalized = normalized_memory.get(normalized_display(source))
            if normalized:
                best, count = normalized.most_common(1)[0]
                tied = [value for value, hits in normalized.items() if hits == count]
                if len(tied) == 1:
                    translated[source] = best
                    reused_from = normalized_origins[normalized_display(source)][best]
                else:
                    pending[source] = ""
                    reused_from = []
            else:
                pending[source] = ""
                reused_from = []
        provenance[source] = {
            "contexts": sorted(contexts[source]),
            "files": sorted(files[source]),
            "translation_sources": reused_from,
        }

    write_dictionary(OUTPUT_DICTIONARY, "charactercreator-qm", translated)
    write_dictionary(OUTPUT_PENDING, "charactercreator-qm-pending", pending)
    OUTPUT_PROVENANCE.write_text(
        json.dumps(provenance, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    print(f"QM display strings: {len(contexts)}")
    print(f"Reused reviewed translations: {len(translated)}")
    print(f"Pending contextual translation: {len(pending)}")


if __name__ == "__main__":
    main()
