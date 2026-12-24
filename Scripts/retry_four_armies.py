"""Retry only the seven U02.8.2 exceptions in separate Blender processes."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

KEYS = ('IRN-11','KIN-08','KIN-11','RUN-01','RUN-02','RUN-06','RUN-11')


def inspect(folder):
    key = folder.name.replace('-', '_')
    data = json.loads((folder/'review.json').read_text(encoding='utf-8'))
    for i, limit in enumerate((45000,18000,6000)):
        info = data[str(i)]
        if not 0 < info['triangles'] <= limit or abs(info['min_z']) > 0.0001:
            raise ValueError(f'Invalid LOD {i}')
        if not (folder/f'SM_{key}_LOD{i}.fbx').stat().st_size:
            raise ValueError('Empty FBX')
    if not (folder/f'T_{key}.png').stat().st_size:
        raise ValueError('Empty portrait')
    return data


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--blender', default='blender')
    parser.add_argument('--archive', type=Path, default=Path('M:/Skald Fighters - Current.zip'))
    args = parser.parse_args()
    if not args.archive.is_file():
        parser.error('Provide --archive with the original ZIP')
    worker = Path(__file__).resolve().with_name('prepare_four_armies.py')
    parent = worker.parents[1]/'Saved/Diagnostics'
    parent.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='U02821-', dir=parent))
    print(out, flush=True)
    report = {}
    failures = []
    for key in KEYS:
        try:
            with (out/f'{key}.log').open('wb') as log:
                subprocess.run([args.blender,'-b','--python-exit-code','1','-P',str(worker),'--',
                                str(args.archive.resolve()),str(out),key],
                               check=True, stdout=log, stderr=subprocess.STDOUT)
            report[key] = inspect(out/key)
        except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
            failures.append(key)
            report[key] = {'error': str(exc)}
        (out/'results.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    if failures:
        raise SystemExit('Review failed models: ' + ', '.join(failures))
    print('Ready for visual review. No assets installed.')


if __name__ == '__main__':
    main()
