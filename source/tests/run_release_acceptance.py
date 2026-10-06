"""Execute the actual DLL matrix; persist commands, exit codes and raw logs."""
import json
import os
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'build/release-acceptance'
OUT.mkdir(parents=True, exist_ok=True)
EXE = OUT / 'release_paint_acceptance.exe'
DLL = ROOT / 'build/out/CharacterCreatorChineseHook.dll'
rows = []
for version, toolchain in [('5.12.5', 'msvc2017_64'), ('5.15.2', 'msvc2019_64')]:
    qt = ROOT.parent / '_ThirdParty/Qt' / version / toolchain
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software',
               QT_QPA_FONTDIR=str(Path(os.environ['WINDIR'])/'Fonts'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(qt/'plugins/platforms'), QML2_IMPORT_PATH=str(qt/'qml'))
    env['PATH'] = str(qt/'bin') + os.pathsep + env['PATH']
    cases = [('early', 800, scale) for scale in ('1', '1.5', '2')]
    cases += [('late', 0, '1')]
    cases += [(mode, delay, '1') for mode in ('shutdown', 'noapp')
              for delay in (0, 1, 50, 200) for _ in range(3)]
    for index, (mode, delay, scale) in enumerate(cases):
        env['QT_SCALE_FACTOR'] = scale
        command = [str(EXE), str(DLL), mode, str(delay)]
        started = time.time()
        try:
            done = subprocess.run(command, env=env, capture_output=True, timeout=40)
            text = (done.stdout + done.stderr).decode('utf-8', errors='replace')
            code = done.returncode
        except subprocess.TimeoutExpired as error:
            text = str(error)
            code = 'TIMEOUT'
        log = OUT/f'{version}-{index:02d}-{mode}-scale{scale}.log'
        log.write_text(text, encoding='utf-8')
        rows.append(dict(qt=version,mode=mode,delay_ms=delay,scale=scale,command=command,
                         exit_code=code,seconds=time.time()-started,log=str(log),
                         status='PASS' if code == 0 else 'FAIL'))
        (OUT/'results.json').write_text(json.dumps(rows,indent=2),encoding='utf-8')
        print(version, mode, delay, scale, code, flush=True)
        if code != 0:
            print(text, flush=True)
            raise SystemExit(1)
print('PASS',len(rows),'process cases',flush=True)
