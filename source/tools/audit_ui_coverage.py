"""Audit visible UI properties while retaining formats and internal fixtures."""
from __future__ import annotations

import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path

from build_qm_dictionary import normalized_display, visible_english

ROOT = Path(__file__).resolve().parents[2]
PROPERTIES = {
    'text', 'title', 'windowTitle', 'toolTip', 'statusTip', 'whatsThis',
    'placeholderText',
}
INTERNAL = {
    'Debug', 'AvatarShaping', 'ShowCurrrentObjectBonePoseLine',
    '(Internal) Initial Layout', 'qtDeleteHotKeyAction', 'toolBar_2',
    'MotionDirector', 'Ai', 'AvatarProprotionUi', 'qtGoZAction',
    'exportCurrentValue', 'SelectUpCP', 'SelectDownUp', 'SelectDown',
    'SelectUpStyle', 'SelectUp', 'Section Name TODO', 'qtQualityAction',
}
RETAINED = {'ZBrush', 'HBAO+', '<html><head/><body><p><br/></p></body></html>'}
LANGUAGE_SUFFIX = re.compile(r'_(?:de|ja|ko|zh_CN|zh_TW)\.qm$', re.IGNORECASE)
INTERNAL_SEQUENCE = re.compile(r'(?:Perform|Move|Operate|Script)\d+')


def load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding='utf-8-sig'))


def main() -> None:
    table = {}
    for path in (ROOT / 'source/translations').glob('*_zh.json'):
        table.update(load_json(path).get('translations', {}))
    normalized = {normalized_display(key) for key, value in table.items() if value}
    inventory = load_json(ROOT / 'build/extraction/qm_sources.json')
    files = sorted((ROOT / 'build/extraction/resources').rglob('*.ui'))
    if not files:
        raise SystemExit('No extracted UI resources found; run extraction first.')
    retained, missing = {}, {}
    covered = 0
    for path in files:
        tree = ET.parse(path)
        context = tree.findtext('class') or ''
        properties = list(tree.iter('property')) + list(tree.iter('attribute'))
        for prop in properties:
            if prop.get('name') not in PROPERTIES:
                continue
            for node in prop.findall('string'):
                if node.get('notr') == 'true':
                    continue
                source = node.text or ''
                values = {
                    record['translation'] for record in inventory.get(source, [])
                    if record.get('context') == context and
                    not LANGUAGE_SUFFIX.search(record.get('file', ''))
                } or {source}
                for text in sorted(values):
                    if normalized_display(text) in normalized:
                        covered += 1
                        continue
                    internal = text in INTERNAL or bool(INTERNAL_SEQUENCE.fullmatch(text))
                    keep = internal or not visible_english(text) or text in RETAINED
                    reason = ('internal/debug placeholder' if internal else
                              'brand, format, identifier or non-English text' if keep else
                              'untranslated display text')
                    target = retained if keep else missing
                    entry = target.setdefault(text, {'reason': reason, 'contexts': []})
                    if context not in entry['contexts']:
                        entry['contexts'].append(context)
    report = {
        'ui_files_scanned': len(files), 'covered_property_values': covered,
        'unresolved': missing, 'retained': retained,
    }
    destination = ROOT / 'source/review/ui_panel_coverage.json'
    destination.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n',
                           encoding='utf-8')
    print(f'UI resources: {len(files)} files, {covered} covered values, '
          f'{len(missing)} unresolved')
    if missing:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
