"""Exercise the real native EGL CLI without connecting to a desktop display.

CI additionally compares with an Xvfb-owned GLFW framebuffer. Local hardware
checks can select --headless-only and a loader launcher for newer Nix drivers.
"""
import argparse
import csv
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary', default='./build/gas-giant-screensaver')
parser.add_argument('--headless-only', action='store_true')
parser.add_argument('--launcher')
parser.add_argument('--reference-binary')
args = parser.parse_args()
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'NIXOS_OZONE_WL'):
    env.pop(key, None)
if not args.headless_only:
    env['LIBGL_ALWAYS_SOFTWARE'] = '1'
prefix = [args.launcher] if args.launcher else []
base = [args.binary, '--width', '241', '--height', '137', '--travel-time', '162000']


def run(options, headless=True, reference=False):
    command = prefix + base + options
    if reference and args.reference_binary:
        command[len(prefix)] = args.reference_binary
    if headless:
        command.append('--headless')
    else:
        command = ['xvfb-run', '-a', *command]
    return subprocess.run(command, env=env, text=True, capture_output=True,
                          timeout=120, check=True)


with tempfile.TemporaryDirectory(prefix='observatory-headless-') as temporary:
    root = Path(temporary)
    for name, clock, weather, meteor in (
        ('day', '510', '1790900000', []),
        ('storm', '510', '1260', []),
        ('night', '1254.9', '1512.8', ['--meteor-mode', 'preview',
         '--meteor-rate', '1800', '--meteor-preview-start', '1254']),
    ):
        common = ['--time', clock, '--weather-time', weather, *meteor]
        a, b = root / f'{name}-a.png', root / f'{name}-b.png'
        run([*common, '--capture', str(a)])
        run([*common, '--capture', str(b)], headless=args.headless_only, reference=True)
        with Image.open(a) as first, Image.open(b) as second:
            assert first.size == second.size == (241, 137)
            diff = ImageChops.difference(first.convert('RGB'), second.convert('RGB'))
            peak = max(upper for lower, upper in diff.getextrema())
            mean = sum(ImageStat.Stat(diff).mean) / 3
            print(f'{name}: peak={peak}, mean={mean:.8f}')
            assert peak <= 2 and mean <= .003, (name, peak, mean)

    record = root / 'record'
    run(['--record', str(record), '--frames', '2', '--time', '510'])
    assert sorted(p.name for p in record.iterdir()) == ['frame-00000.png', 'frame-00001.png']
    for frame in record.iterdir():
        with Image.open(frame) as image:
            assert image.size == (241, 137)
    output = root / 'frames.csv'
    result = run(['--benchmark', '3', '--benchmark-output', str(output), '--time', '510'])
    rows = list(csv.DictReader(output.open()))
    assert len(rows) == 3 and all(float(row['render_ms']) > 0 for row in rows)
    assert 'resolution=241x137' in result.stdout
    fragment = run(['--benchmark', '1', '--time', '510',
                    '--weather-compute', '--no-weather-compute'])
    assert 'Cloud backend: fragment shader' in fragment.stdout
    compute = run(['--benchmark', '1', '--time', '510',
                   '--no-weather-compute', '--weather-compute'])
    if '(CML GT2)' in result.stderr or 'Cloud backend: OpenGL compute' in result.stdout:
        assert 'Cloud backend: OpenGL compute' in compute.stdout
print('Headless native: captures, independent contexts, recording and timing PASS')
