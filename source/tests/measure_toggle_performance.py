"""Compare captured and current toggles in fresh, sequential Qt processes."""
from __future__ import annotations

import hashlib
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "build/toggle-performance"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=OUTPUT)
    parser.add_argument('--report', type=Path,
                        default=ROOT / 'source/review/toggle_performance_v1.0.0.json')
    arguments = parser.parse_args()
    output = arguments.output.resolve()
    results = []
    for version, toolchain in (("5.12.5", "msvc2017_64"), ("5.15.2", "msvc2019_64")):
        qt = ROOT.parent / "_ThirdParty/Qt" / version / toolchain
        environment = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                           QT_QPA_PLATFORM_PLUGIN_PATH=str(qt / "plugins/platforms"),
                           QML2_IMPORT_PATH=str(qt / "qml"))
        environment["PATH"] = str(qt / "bin") + os.pathsep + environment["PATH"]
        samples: dict[str, list[dict]] = {"before": [], "after": []}
        for group in range(7):
            for label in (("before", "after") if group % 2 == 0 else ("after", "before")):
                completed = subprocess.run([str(output / f"toggle-{label}.exe"),
                                            str(ROOT / "build/out")], env=environment,
                                           capture_output=True, text=True, check=True, timeout=30)
                samples[label].append(json.loads(completed.stdout))
        median = {
            label: {key: statistics.median(sample[key] for sample in values)
                    for key in values[0] if key != "qt"}
            for label, values in samples.items()
        }
        results.append({"qt": version, "median": median, "samples": samples})
    record = {
        "version": "1.0.0", "fresh_process_groups": 7,
        "workload": "1207 widgets (12 shown buttons), 3600 Text items in 12 engines (4 visible, 8 hidden); synchronous toggle plus four event-loop passes",
        "baseline_sha256": hashlib.sha256((output / "hook_before.cpp").read_bytes()).hexdigest(),
        "hook_sha256": hashlib.sha256((ROOT / "source/hook.cpp").read_bytes()).hexdigest(),
        "qt_source_catalog_sha256": hashlib.sha256((ROOT / "source/qt_source_catalog.h").read_bytes()).hexdigest(),
        "results": results,
    }
    path = arguments.report
    path.write_text(json.dumps(record, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    for result in results:
        print(json.dumps({"qt": result["qt"], "median": result["median"]}))


if __name__ == "__main__":
    main()
