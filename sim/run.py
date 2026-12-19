"""Run the AT-200ProIIv2 firmware against passive loads, no radio required."""
import argparse
import base64
import cmath
import csv
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

SIM = Path(__file__).resolve().parent
ROOT = SIM.parent
BANDS = (1900, 3750, 7100, 10125, 14200, 18100, 21200, 24940, 28400, 50100)
THRESHOLDS = (1.5, 1.7, 2.0, 2.5)
SOURCES = ['sim/bench.c', 'sim/flash.c', 'sim/oracle.c', 'src/calibration.c', 'src/relays.c',
           'src/tuning/memory_map.c', 'src/tuning/tuning_memories.c',
           'src/tuning/tuning_utils.c']  # bench.c includes the two search callers for tracing


def curves():
    """Compile reference watts and measured ADC mV, not the fitted polynomials."""
    result = []
    frequencies = None
    for side in ('fwd', 'rev'):
        rows = json.loads((ROOT / 'calibration' / f'{side}.json').read_text())['data']
        groups = {}
        for row in rows:
            khz = int(row['freq']) // 1000
            groups.setdefault(khz, []).append((math.sqrt(row['m_fwd']), row[f't_{side}_volts']))
        if frequencies is None:
            frequencies = sorted(groups)
            result.append('static const int curve_khz[] = {' + ','.join(map(str, frequencies)) + '};')
        if sorted(groups) != frequencies or len(groups) != 10:
            raise ValueError('Expected both detector sweeps for all ten calibration bands')
        n = len(rows) // len(groups) + 1
        result.extend([f'#define {side.upper()}_COUNT {n}', f'static const double {side}[][{n}][2] = {{'])
        for freq in frequencies:
            points = [(0, 0)] + sorted(groups[freq])
            if len(points) != n or any(a[0] >= b[0] for a, b in zip(points, points[1:])):
                raise ValueError(f'Check {side} sweep at {freq} kHz')
            result.append('{' + ','.join(f'{{{x},{y}}}' for x, y in points) + '},')
        result.append('};')
    return '\n'.join(result) + '\n'


def build(directory):
    (directory / 'curves.h').write_text(curves())
    binary = directory / 'bench.exe'
    cmd = ['gcc', '-std=c11', '-O3', '-Wall', '-Werror=implicit-function-declaration',
           # Elided firmware logging leaves timing counters unused.
           '-Wno-unused-variable', '-Wno-unused-but-set-variable',
           '-fpack-struct=1', '-include', 'sim/host.h', '-Isrc', '-Isrc/tuning',
           '-I', str(directory)]
    if os.name == 'nt':
        cmd.append('-mno-ms-bitfields')
    subprocess.run([*cmd, *SOURCES, '-lm', '-o', str(binary)], check=True, cwd=ROOT)
    return binary


def ring(swr, phases):
    for i in range(phases):
        g = cmath.rect((swr - 1) / (swr + 1), math.tau * i / phases)
        yield 50 * (1 + g) / (1 - g)


def touchstone(path):
    """Read Touchstone 1.x one-port S11. Reject bad samples rather than clipping."""
    units = {'hz': .001, 'khz': 1, 'mhz': 1000, 'ghz': 1e6}
    unit, fmt, ref = 'ghz', 'ma', 50
    for number, raw in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
        line = raw.partition('!')[0].strip().lower()
        if not line:
            continue
        if line.startswith('#'):
            words = line[1:].split()
            if len(words) not in (3, 5) or words[0] not in units or words[1] != 's' or words[2] not in ('ma', 'db', 'ri'):
                raise ValueError(f'{path}:{number}: expected # Hz S RI R 50 (or MA/DB)')
            unit, _, fmt = words[:3]
            if len(words) == 5:
                ref = float(words[4])
                if words[3] != 'r' or not 0 < ref < math.inf:
                    raise ValueError('Invalid reference impedance')
            continue
        freq, a, b = map(float, line.split())
        if fmt == 'ri':
            g = complex(a, b)
        else:
            mag = a if fmt == 'ma' else 10 ** (a / 20)
            if mag < 0:
                raise ValueError(f'{path}:{number}: negative magnitude')
            g = cmath.rect(mag, math.radians(b))
        if not abs(g) < 1:
            raise ValueError(f'{path}:{number}: need passive S11 with |Γ| < 1')
        yield round(freq * units[unit]), ref * (1 + g) / (1 - g)


def loads(args):
    if args.s1p:
        yield from touchstone(args.s1p)
        return
    for khz in args.khz or BANDS:
        if args.load:
            yield khz, complex(*args.load)
        else:
            for swr in args.swr:
                for z in ring(swr, args.phases):
                    yield khz, z


def verdict(row):
    if row['error'] == 'ok':
        if row['actual'] >= row['threshold']:
            return 'false'
        return 'costly' if row['attempts'] >= 400 else 'match'
    if row['error'] == 'badMatch' and row['actual'] < row['threshold']:
        return 'rejected'
    return 'miss' if row['best'] < row['threshold'] else 'impossible'


FIELDS = ('error threshold start actual reported l c z attempts flips publications slot outside '
          'peak_coil_v peak_series_a max_l max_c best best_l best_c best_z limited limited_l limited_c limited_z').split()
FLOATS = {'start', 'actual', 'reported', 'peak_coil_v', 'peak_series_a', 'best', 'limited'}
TRACE = 'l c z actual forward_w reverse_w fwd_mv rev_mv'.split()


def axes(binary):
    text = subprocess.check_output([binary, '--axes'], text=True)
    uh, pf = zip(*(map(float, line.split()) for line in text.splitlines()), strict=True)
    if len(uh) != 128:
        raise ValueError('Expected two seven-bit relay banks')
    return {'uh': uh, 'pf': pf}


def walk(fields, attempts):
    # One contiguous blob per load. Only the selected load is decoded by the browser.
    data = bytearray()
    stages = []
    items = iter(fields)
    for name, words in zip(items, items, strict=True):
        stages.append((len(data) // 4 + 1, name))
        data.extend(bytes.fromhex(words))
    if len(data) != attempts * 4:
        raise ValueError('Incomplete comparison trace')
    return {'stages': stages, 'steps': base64.b64encode(data).decode('ascii')}


def simulate(binary, cases, args, *, walks=None):
    detail = len(cases) == 1
    options = (args.input_z, int(args.detector == 'measured'), args.watts, args.foldback,
               THRESHOLDS.index(args.threshold), 2 if detail else int(walks is not None))
    payload = ''.join(' '.join(map(str, (khz, z.real, z.imag, *options))) + '\n' for khz, z in cases)
    output = subprocess.run([binary], text=True, input=payload, capture_output=True)
    if output.returncode:
        raise RuntimeError(f'bench exited {output.returncode}: {output.stderr}')
    rows, trace = [], []
    for line in output.stdout.splitlines():
        if line.startswith('@ '):
            fields = line.split()[1:]
            trace.append([int(v) if i < 3 or i > 5 else float(v) for i, v in enumerate(fields)])
            continue
        khz, z = cases[len(rows)]
        fields = line.split()
        raw = dict(zip(FIELDS, fields[:len(FIELDS)], strict=True))
        if walks is not None:
            walks.append(walk(fields[len(FIELDS):], int(raw['attempts'])))
        row = {'khz': khz, 'r': z.real, 'x': z.imag, 'error': raw.pop('error')}
        # The threshold table is float32; grade against the nominal user setting.
        if not math.isclose(float(raw.pop('threshold')), args.threshold, abs_tol=1e-6):
            raise ValueError('Firmware SWR settings changed')
        row['threshold'] = args.threshold
        for name, value in raw.items():
            row[name] = float(value) if name in FLOATS else int(value)
        row['status'] = verdict(row)
        row['replay'] = (f'python sim/run.py --khz {khz} --load {z.real} {z.imag} '
                         f'--detector {args.detector} --watts {args.watts} --foldback {args.foldback} '
                         f'--threshold {args.threshold} --input-z {args.input_z} --out build/replay')
        rows.append(row)
    if len(rows) != len(cases) or (detail and len(trace) != rows[0]['publications']):
        raise ValueError('Incomplete simulation output')
    return rows, trace


def report(args, rows, trace, walks, bank):
    dest = args.out or ROOT / 'build' / ('replay' if len(rows) == 1 else args.detector)
    dest.mkdir(parents=True, exist_ok=True)
    with (dest / 'results.csv').open('w', newline='', encoding='utf-8') as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    if len(rows) == 1:
        with (dest / 'trace.csv').open('w', newline='') as f:
            writer = csv.writer(f)
            writer.writerow(TRACE)
            writer.writerows(trace)
        rows[0]['trace'] = [t[:4] for t in trace]
        print(rows[0]['replay'])
        print(' '.join(f'{k}={rows[0][k]}' for k in FIELDS))
    statuses = ('match', 'costly', 'miss', 'false', 'rejected', 'impossible')
    print('     kHz', *(f'{s:>10}' for s in statuses), '  won / possible')
    groups = {}
    for row in rows:
        groups.setdefault(row['khz'], []).append(row)
    if len(groups) > 24:
        groups.clear()
    for key, group in [*groups.items(), ('all', rows)]:
        counts = [sum(r['status'] == s for r in group) for s in statuses]
        possible = sum(r['best'] < r['threshold'] for r in group)
        print(f'{key:>8}', *(f'{n:10}' for n in counts), f'  {sum(counts[:2])} / {possible}')
    model = f'{args.detector} · {args.watts:g} W · foldback {args.foldback:g} · target < {args.threshold:g} · C on input at Z={args.input_z} · costly ≥400 trials'
    if args.detector == 'measured':
        model += f" · {sum(bool(r['outside']) for r in rows)} tunes outside measured detector range at least once"
    data = {'title': 'AT-200ProII · Full tune', 'subtitle': model, 'rows': rows,
            'bank': bank, 'inputZ': args.input_z, 'detector': args.detector, 'walks': walks}
    chart = (SIM / 'chart.html').read_text(encoding='utf-8')
    for script in ('terrain', 'landscape'):
        chart = chart.replace(f'/* {script}.js */', (SIM / f'{script}.js').read_text(encoding='utf-8'), 1)
    encoded = json.dumps(data, separators=(',', ':'), allow_nan=False).replace('<', r'\u003c')
    path = dest / 'index.html'
    path.write_text(chart.replace('__DATA__', encoded, 1), encoding='utf-8')
    print(model, path.resolve().as_uri(), sep='\n')


def parse(argv=None):
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.ArgumentDefaultsHelpFormatter,
        epilog="Run from the tuner checkout with Python 3.10+ and GCC. Each load starts in bypass. "
               "Writes index.html and results.csv; one case also writes every relay publication to trace.csv. "
               "Example: python sim/run.py --khz 14200 --load 30 -40. Tests: python -m unittest sim.test_oracle")
    src = p.add_mutually_exclusive_group()
    src.add_argument('--load', nargs=2, type=float, metavar=('R', 'X'), help='one impedance in ohms')
    src.add_argument('--s1p', type=Path, help='Touchstone v1 one-port sweep (rounds to nearest kHz)')
    src.add_argument('--swr', nargs='+', type=float, default=[1.6, 2, 2.5, 3, 4, 5, 7, 10, 20, 50], help='bypass SWR rings')
    p.add_argument('--phases', type=int, default=100, help='samples per ring, equally spaced from 0 degrees')
    p.add_argument('--khz', nargs='+', type=int, help='frequencies in kHz; default ten bands')
    p.add_argument('--threshold', type=float, choices=THRESHOLDS, default=1.5, help='firmware SWR threshold')
    p.add_argument('--detector', choices=['ideal', 'measured'], default='ideal', help='perfect or interpolated bench readings')
    p.add_argument('--watts', type=float, default=10, help='matched forward power (0–200 W, nonzero)')
    p.add_argument('--foldback', type=float, default=0, help='fraction of forward power lost at full reflection [0,1]')
    p.add_argument('--input-z', type=int, choices=[0, 1], default=1, help='K8 bit placing capacitors on transmitter side')
    p.add_argument('--out', type=Path, help='report directory, default build/{ideal,measured,replay}')
    a = p.parse_args(argv)
    if a.s1p and a.khz:
        p.error('frequency comes from the S11 sweep')
    if not 0 < a.watts <= 200 or not 0 <= a.foldback <= 1:
        p.error('need 0 < watts <= 200 and 0 <= foldback <= 1')
    if a.phases < 1 or not all(1 <= s <= 1e5 for s in a.swr):
        p.error('need positive phase count and finite SWR between 1 and 100000')
    return a


def main():
    args = parse()
    cases = list(loads(args))
    if not cases or not all(1800 <= k <= 54000 and 1e-6 <= z.real and abs(z) <= 1e8 for k, z in cases):
        raise SystemExit('Need passive loads: 1800–54000 kHz, R ≥ 1 µΩ, |Z| ≤ 100 MΩ')
    walks = []
    with tempfile.TemporaryDirectory() as tmp:
        binary = build(Path(tmp))
        bank = axes(binary)
        rows, trace = simulate(binary, cases, args, walks=walks)
    report(args, rows, trace, walks, bank)


if __name__ == '__main__':
    main()
