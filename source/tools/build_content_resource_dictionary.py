"""Expand reviewed phrases only into catalog-backed exact display entries.

No runtime token replacement, filename modification, or online translation.
Numbers and variation IDs are retained. Unmatched names stay in the audit.
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def catalog_names(review: Path) -> set[str]:
    names = set()
    for filename in ('resource_names_raw.txt', 'resource_current_names_raw.txt'):
        names.update(Path(name).stem for name in
                     (review / filename).read_text(encoding='utf-8').splitlines() if name)
    for filename in ('resource_categories_raw.txt', 'resource_display_names_raw.txt'):
        names.update((review / filename).read_text(encoding='utf-8').splitlines())
    names.discard('')
    return names


def expand_reviewed_names(review: Path) -> dict[str, str]:
    phrases = dict(line.split('\t', 1) for line in
                   (review / 'resource_phrases_zh.tsv').read_text(encoding='utf-8').splitlines()
                   if line)
    additions = json.loads((review / 'resource_name_additions_zh.json').read_text(encoding='utf-8'))
    names = catalog_names(review)
    patterns = [(re.compile(r'^([_\d .]*?)' + re.escape(source) +
                            r'([_\s]*(?:[A-F]\d*|\d+(?:K)?|CH\d+)?(?:_\d+)?)$'), value)
                for source, value in phrases.items()]
    colors = {'Amber': '琥珀色', 'Blue': '蓝色', 'Brown': '棕色', 'Dark': '深色',
              'Gray': '灰色', 'Green': '绿色', 'Hazel': '榛色'}
    for name in sorted(names):
        if name in additions:
            continue
        for pattern, value in patterns:
            match = pattern.fullmatch(name)
            if match:
                additions[name] = f'{match[1]}{value}{match[2]}'
                break
        else:
            # Personal names remain searchable; only the reviewed asset type changes.
            match = re.fullmatch(r'(Aaron|Ariana|Gibro|Mila|Slacker|HD Aaron) (Eyes|Teeth)', name)
            if match:
                additions[name] = match[1] + ' ' + {'Eyes': '眼睛', 'Teeth': '牙齿'}[match[2]]
            match = re.fullmatch(r'_(Amber|Blue|Brown|Dark|Gray|Green|Hazel)(\d*| CH\d+) Eyes', name)
            if match:
                additions[name] = colors[match[1]] + '眼睛' + match[2]
    # Generate separator aliases only when verified in the exported catalog.
    for source, target in list(additions.items()):
        alias = source.replace('_', '-')
        if alias in names and alias not in additions:
            additions[alias] = target
    return additions


def write_json(path: Path, data: dict) -> None:
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def main() -> None:
    review = ROOT / 'review'
    additions = expand_reviewed_names(review)
    path = ROOT / 'translations/dictionary_ui_zh.json'
    data = json.loads(path.read_text(encoding='utf-8'))
    # Top is a camera label as well as a clothing category. Resource display
    # overrides apply only inside the content-manager QML context.
    manual = json.loads((review / 'manual_core_zh.json').read_text(encoding='utf-8'))['translations']
    scoped = {'Top': additions['Top']}
    data['resource_translations'] = scoped
    data['translations'].update({key: value for key, value in additions.items() if key not in scoped})
    for key in scoped:
        data['translations'][key] = manual[key]
    data['translations'] = dict(sorted(data['translations'].items()))
    write_json(path, data)
    write_json(review / 'content_resource_additions_zh.json', additions)
    print(f'{len(additions)} reviewed exact resource display entries')


if __name__ == '__main__':
    main()
