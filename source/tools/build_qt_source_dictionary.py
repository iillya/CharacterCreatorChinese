#!/usr/bin/env python3
"""Map Qt catalog source IDs to reviewed Chinese display translations.

Qt Quick calls qsTr() before painting, so the display-only QPainter hooks cannot
see its text.  The installed English QM catalogs map IDs such as
"[CM2Plugin]Template Tab" to "Template".  This script joins that catalog
inventory with reviewed English-to-Chinese dictionaries for the read-only
display catalog. No application-level QTranslator is installed.
"""

from __future__ import annotations

import json
import re
import xml.etree.ElementTree as ET
from collections import defaultdict
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
INVENTORY = ROOT / "build/extraction/qm_sources.json"
OUTPUT = ROOT / "source/translations/dictionary_qt_source_zh.json"
OVERRIDES = ROOT / "source/review/qt_source_overrides_zh.json"
DICTIONARIES = (
    ROOT / "source/translations/dictionary_qm_zh.json",
    ROOT / "source/translations/dictionary_ui_zh.json",
)
LANGUAGE_SUFFIX = re.compile(r"_(?:de|ja|ko|zh_CN|zh_TW)\.qm$", re.IGNORECASE)
CHINESE = re.compile(r"[\u3400-\u9fff]")
PLACEHOLDER = re.compile(r"%(?:\d+|n)")


def main() -> None:
    inventory = json.loads(INVENTORY.read_text(encoding="utf-8"))
    # Widget labels remain display-only translations so language toggling does
    # not depend on each native dialog implementing retranslateUi(). Install
    # source translations only for strings actually referenced by QML panels.
    qml_sources = {
        (context.findtext("name") or "", message.findtext("source") or "")
        for context in ET.parse(ROOT / "build/qml_panels.ts").getroot().findall("context")
        for message in context.findall("message")
    }
    dictionary: dict[str, str] = {}
    for path in DICTIONARIES:
        dictionary.update(json.loads(path.read_text(encoding="utf-8"))["translations"])

    candidates: dict[tuple[str, str], set[str]] = defaultdict(set)
    for source, records in inventory.items():
        if not isinstance(source, str):
            continue
        for record in records:
            catalog = record.get("file", "")
            if not catalog.endswith(".qm") or LANGUAGE_SUFFIX.search(catalog):
                continue
            english = record.get("translation", "")
            context = record.get("context", "")
            if (context, source) not in qml_sources:
                continue
            if not isinstance(english, str) or not isinstance(context, str):
                continue
            chinese = dictionary.get(english) or dictionary.get(english.strip())
            if not chinese or not CHINESE.search(chinese):
                continue
            if sorted(PLACEHOLDER.findall(english)) != sorted(PLACEHOLDER.findall(chinese)):
                continue
            candidates[context, source].add(chinese)

    contexts: dict[str, dict[str, str]] = defaultdict(dict)
    for (context, source), values in sorted(candidates.items()):
        if len(values) == 1:
            contexts[context][source] = next(iter(values))

    manual = json.loads(OVERRIDES.read_text(encoding="utf-8"))
    for context, entries in manual.items():
        contexts[context].update({source: value for source, value in entries.items()
                                  if (context, source) in qml_sources})

    output = {
        "schema": "sp-qt-source-v1",
        "id": "charactercreator-qt-source",
        "contexts": dict(sorted(contexts.items())),
    }
    OUTPUT.write_text(json.dumps(output, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Qt source translations: {sum(map(len, contexts.values()))}; "
          f"ambiguous sources skipped: {sum(len(v) > 1 for v in candidates.values())}")


if __name__ == "__main__":
    main()
