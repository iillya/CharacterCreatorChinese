#!/usr/bin/env python3
"""Check every qsTr source extracted by lupdate from the installed QML panels."""

from __future__ import annotations

import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RETAINED = {
    "HumanIK :", "OpenGL ( Y+ )", "DirectX ( Y- )", "UDIM", "URL",
    "AI Studio", "InstaLOD", "Unity", "3ds Max", "3ds Max / Unreal",
    "iClone / Maya / Blender",
    "iClone / Maya / Blender / Unity / Marmoset Toolbag",
}


def retained(text: str) -> bool:
    text = text.strip()
    return (
        not text or text in RETAINED or
        bool(re.fullmatch(r"(?:[XYZ#]|\.{3}|/|\d*(?:\.\d+)?|SubD \d|\*\.ccCloth)", text)) or
        text.startswith(("https://", "http://"))
    )


def main() -> None:
    contexts = json.loads((ROOT / "source/translations/dictionary_qt_source_zh.json")
                          .read_text(encoding="utf-8"))["contexts"]
    inventory = json.loads((ROOT / "build/extraction/qm_sources.json").read_text(encoding="utf-8"))
    ts = ET.parse(ROOT / "build/qml_panels.ts")
    translated = 0
    unchanged = []
    missing = []
    panel_counts = {}
    for context in ts.getroot().findall("context"):
        name = context.findtext("name") or ""
        count = 0
        for message in context.findall("message"):
            count += 1
            source = message.findtext("source") or ""
            if source in contexts.get(name, {}):
                translated += 1
                continue
            values = {
                record["translation"] for record in inventory.get(source, [])
                if record.get("context") == name and not re.search(
                    r"_(?:de|ja|ko|zh_CN|zh_TW)\.qm$", record.get("file", ""), re.IGNORECASE)
            }
            values = values or {source}
            entry = {"context": name, "source": source, "display": sorted(values)}
            if all(retained(value) for value in values):
                unchanged.append(entry)
            else:
                missing.append(entry)
        panel_counts[name] = count
    report = {
        "qml_files_scanned": len(list((ROOT / "build/extraction/resources").rglob("*.qml"))),
        "source_messages": translated + len(unchanged) + len(missing),
        "translated_messages": translated,
        "retained_format_brand_or_link_messages": len(unchanged),
        "unresolved_messages": missing,
        "contexts": panel_counts,
        "retained_messages": unchanged,
    }
    path = ROOT / "source/review/qml_panel_coverage.json"
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"QML source coverage: {translated} translated, {len(unchanged)} retained, "
          f"{len(missing)} unresolved")
    if missing:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
