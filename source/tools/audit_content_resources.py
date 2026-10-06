"""Audit the exported CC5 content catalog without changing resource files."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
review = ROOT / 'review'
translations = {}
for path in sorted((ROOT / 'translations').glob('*_zh.json')):
    translations.update(json.loads(path.read_text(encoding='utf-8')).get('translations', {}))
names = set()
for name in ('resource_names_raw.txt', 'resource_current_names_raw.txt'):
    names.update(Path(value).stem for value in (review / name).read_text(encoding='utf-8').splitlines() if value)
names.update((review / 'resource_categories_raw.txt').read_text(encoding='utf-8').splitlines())
names.update((review / 'resource_display_names_raw.txt').read_text(encoding='utf-8').splitlines())
names.discard('')
pending = {name: '' for name in sorted(names) if not translations.get(name) and re.search('[A-Za-z]', name)}
(review / 'content_resource_pending_zh.json').write_text(json.dumps(pending, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(f'{len(names)} unique resource/category labels; {len(pending)} need review')
