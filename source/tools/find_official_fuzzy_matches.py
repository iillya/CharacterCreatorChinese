#!/usr/bin/env python3
"""Find high-confidence wording variants against iClone's official Chinese."""

import difflib
import json
import re
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OFFICIAL = ROOT / "source/review/dictionary_iclone_official_zh.json"
PENDING = ROOT / "source/review/qm_pending_zh.json"
OUTPUT = ROOT / "source/review/iclone_official_fuzzy_candidates.json"


def norm(value):
    value = value.replace("&&", " ").replace("&", " ").replace("…", "...")
    return " ".join(re.findall(r"[%\w]+", value.casefold(), flags=re.UNICODE))


def placeholders(value):
    return sorted(re.findall(r"%(?:L?\d+|[a-zA-Z])|\{[^{}]+\}", value))


def main():
    official = json.loads(OFFICIAL.read_text(encoding="utf-8"))["translations"]
    pending = json.loads(PENDING.read_text(encoding="utf-8"))["translations"]
    buckets = defaultdict(list)
    for source in official:
        normalized = norm(source)
        if normalized:
            buckets[normalized.split()[0]].append((source, normalized))

    results = []
    for source in pending:
        normalized = norm(source)
        if not normalized:
            continue
        pool = buckets.get(normalized.split()[0], [])
        scored = []
        for candidate, candidate_norm in pool:
            if placeholders(source) != placeholders(candidate):
                continue
            ratio = difflib.SequenceMatcher(None, normalized, candidate_norm).ratio()
            if ratio >= 0.94:
                scored.append((ratio, candidate))
        scored.sort(reverse=True)
        if not scored:
            continue
        best_ratio, best = scored[0]
        second = scored[1][0] if len(scored) > 1 else 0.0
        if best_ratio >= 0.965 and best_ratio - second >= 0.015:
            results.append({
                "source": source,
                "official_source": best,
                "translation": official[best],
                "score": round(best_ratio, 4),
            })

    results.sort(key=lambda item: (-item["score"], item["source"].casefold()))
    OUTPUT.write_text(json.dumps(results, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"High-confidence candidates: {len(results)}")


if __name__ == "__main__":
    main()
