import base64
import contextlib
import io
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from sim.run import axes, build, parse, report, simulate, ring, touchstone


L_UH = (0.11, 0.22, 0.39, 0.59, 1.25, 2.5, 5.0)
C_PF = (10, 20, 40, 80, 160, 320, 640)


def reference(khz, r, x, input_z, max_l, max_c):
    w = 2 * math.pi * khz * 1000
    def swr(lm, cm, z):
        xl = sum(w * L_UH[i] * 1e-6 for i in range(7) if lm >> i & 1)
        c = sum(C_PF[i] * 1e-12 for i in range(7) if cm >> i & 1)
        zz = complex(r, x)
        if z == input_z:
            zz += 1j * xl
            zz = 1 / (1 / zz + 1j * w * c)
        else:
            zz = 1 / (1 / zz + 1j * w * c)
            zz += 1j * xl
        g = abs((zz - 50) / (zz + 50))
        return (1 + g) / (1 - g)
    all_rows = [(swr(l, c, z), l, c, z) for l in range(128) for c in range(128) for z in range(2)]
    valid = [row for row in all_rows if row[1] <= max_l and row[2] <= max_c]
    return min(all_rows), min(valid)


class BenchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.directory = Path(tmp.name)
        cls.binary = build(cls.directory)

    def point(self, khz, r, x, *options):
        rows, trace = simulate(self.binary, [(khz, complex(r, x))], parse(options))
        return rows[0], trace

    def test_oracle(self):
        for khz, r, x in [(14000, 50, 0), (7100, 25, 40), (28000, 100, -75),
                          (3500, 5, 250), (21200, 50, -400), (50100, 30, -40)]:
            for side in [0, 1]:
                row, _ = self.point(khz, r, x, '--input-z', str(side))
                both = reference(khz, r, x, side, row['max_l'], row['max_c'])
                for key, (swr, l, c, z) in zip(['best', 'limited'], both):
                    self.assertAlmostEqual(row[key], swr, places=10)
                    self.assertEqual((row[key+'_l'], row[key+'_c']), (l, c))
                    if c:  # C=0 makes both K8 positions identical
                        self.assertEqual(row[key+'_z'], z)

    def test_mask_not_popcount(self):
        row, _ = self.point(21200, 50, -400)
        self.assertAlmostEqual(row['best'], 1.007818677, places=8)
        self.assertEqual((row['best_l'], row['best_c']), (37, 0))
        self.assertAlmostEqual(row['limited'], 2.354277739, places=8)
        self.assertEqual((row['limited_l'], row['limited_c']), (23, 1))

    def test_same_swr_different_solutions(self):
        cases = [(14200, z) for z in ring(3, 4)]
        rows, _ = simulate(self.binary, cases*2, parse([]))
        self.assertEqual(rows[:4], rows[4:])  # no state carried between loads
        for row in rows:
            self.assertAlmostEqual(row['start'], 3)
            self.assertGreaterEqual(row['slot'], 0)
            self.assertLess(row['actual'], 1.5)
        self.assertEqual(len({(r['l'], r['c'], r['z']) for r in rows}), 4)

    def test_memory_banks(self):
        subprocess.run([self.binary, '--test-memory'], check=True, timeout=10)

    def test_high_z_retry(self):
        # The initial Z probes tie at L=0, C=7. Repeating them on the
        # retry stranded this load at 1.541:1 despite a 1.011:1 match.
        row, trace = self.point(14200, 31.723069, 4.778947)
        probes = [step[:3] for step in trace]
        first = probes.index([2, 3, 1])  # original vertical line
        retry = probes.index([2, 21, 1])  # horizontal line
        self.assertIn([0, 5, 0], probes[first:retry])
        self.assertEqual(row['error'], 'ok')
        self.assertAlmostEqual(row['actual'], row['best'])

    def test_comparison_walk(self):
        walks = []
        rows, trace = simulate(self.binary, [(14200, complex(31.723069, 4.778947))],
                               parse([]), walks=walks)
        steps = list(struct.iter_unpack('>HH', base64.b64decode(walks[0]['steps'])))
        self.assertIn((459, 'C_zip'), walks[0]['stages'])
        self.assertEqual(len(steps), rows[0]['attempts'])
        self.assertEqual(len(trace), len(steps) + 1)  # final placement isn't a comparison
        for n, (word, winner) in enumerate(steps, 1):
            self.assertEqual([word >> 7 & 127, word & 127, word >> 14], trace[n-1][:3])
            self.assertTrue(0 < winner <= n)
        self.assertEqual(steps[458][1], 437)
        self.assertEqual(steps[461][1], 462)
        self.assertEqual(trace[steps[-1][1]-1][:3], trace[-1][:3])

    def test_packed_refusal(self):
        walks = []
        _, trace = simulate(self.binary, [(14200, 50+0j)], parse(['--watts', '130']), walks=walks)
        self.assertFalse(trace)
        self.assertEqual(base64.b64decode(walks[0]['steps']), bytes.fromhex('80008000'))

    @unittest.skipUnless(shutil.which('node'), 'Node needed to cross-check browser calculations')
    def test_browser_landscape(self):
        bank = axes(self.binary)
        self.assertGreater(bank['uh'][7], bank['uh'][8])
        for side in (0, 1):
            args = parse(['--input-z', str(side), '--out', str(self.directory)])
            walks = []
            rows, trace = simulate(self.binary, [(14200, complex(31.723069, 4.778947))], args, walks=walks)
            with contextlib.redirect_stdout(io.StringIO()):
                report(args, rows, trace, walks, bank)
            html = (self.directory / 'index.html').read_text(encoding='utf-8')
            self.assertIn('function terrain(canvas)', html)
            self.assertIn('function landscape(data)', html)
            self.assertNotIn('__DATA__', html)
            script = Path(__file__).with_name('landscape.js').read_text(encoding='utf-8')
            script += '''
              const [row, walk, bank, side] = JSON.parse(require('fs').readFileSync(0));
              const grids = [0, 1].map(z => swrGrid(row, bank, side, z));
              const steps = decodeWalk(row, walk).slice(1);
              console.log(JSON.stringify([Math.min(...grids.map(g => g.min)),
                steps.map(q => grids[q.z].swr[q.l * 128 + q.c]), steps.at(-1)]));
            '''
            result = subprocess.check_output(['node', '-e', script], text=True,
                                             input=json.dumps([rows[0], walks[0], bank, side]))
            best, swrs, last = json.loads(result)
            self.assertAlmostEqual(best, rows[0]['best'], places=10)
            for swr, publication in zip(swrs, trace, strict=True):
                self.assertTrue(math.isclose(swr, publication[3], rel_tol=1e-9))
            self.assertTrue(last['final'])
            self.assertEqual(last['flips'], rows[0]['flips'])

    def test_trace_follows_relay_publications(self):
        row, trace = self.point(14200, 30, 40, '--foldback', '0.8')
        self.assertAlmostEqual(trace[0][4], 8)  # rho=.5, Pf=10*(1-.8*.25)
        self.assertAlmostEqual(trace[0][5], 2)
        self.assertAlmostEqual(trace[-1][3], row['actual'])
        self.assertEqual(trace[-1][:3], [row['l'], row['c'], row['z']])
        previous = [0, 0, 0]
        flips = 0
        for step in trace:
            flips += sum((a ^ b).bit_count() for a, b in zip(previous, step[:3]))
            previous = step[:3]
        self.assertEqual(flips, row['flips'])

    def test_instrument_and_interlock(self):
        row, trace = self.point(1800, 50, 0, '--detector', 'measured', '--watts', '4.8514988')
        self.assertEqual(trace[0][6:], [569, 0])  # first measured forward datum
        self.assertAlmostEqual(row['reported'], 1.1, places=5)
        row, trace = self.point(14200, 50, 0, '--watts', '130')
        self.assertEqual((row['error'], row['slot'], trace), ('relayError', -1, []))

    def test_touchstone(self):
        path = self.directory / 'gutter.s1p'
        for row in ('# MHz S RI R 50\n14.2 0 .5', '# Hz S MA R 50\n14200000 .5 90',
                    '# GHz S DB R 50\n.0142 -6.02059991328 90 ! feedline'):
            path.write_text(row)
            (freq, z), = touchstone(path)
            self.assertEqual(freq, 14200)
            self.assertAlmostEqual(z, 30+40j)
        path.write_text('# MHz S RI R 50\n14.2 1 0')
        with self.assertRaises(ValueError):
            list(touchstone(path))
