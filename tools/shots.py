# Takes screenshots with the built program and checks that they are real pictures.  Read-only.
import os, pathlib, struct, subprocess, sys, zlib
root = pathlib.Path(__file__).resolve().parent.parent
build = pathlib.Path(os.environ.get('MELANGE_BUILD', 'C:/QwenProjects/Melange-build')); exe, out = build / 'Melange.exe', build / 'shots'
out.mkdir(exist_ok=True)
def png(p):
    d = p.read_bytes(); assert d[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
    i, idat = 8, b''
    while i < len(d):
        n, t = struct.unpack('>I4s', d[i:i+8]); c = d[i+8:i+8+n]; i += 12 + n
        if t == b'IHDR': w, h, bits, ctype = struct.unpack('>IIBB', c[:10])
        if t == b'IDAT': idat += c
    assert bits == 8 and ctype in (2, 6), f'bit depth {bits}, colour type {ctype}'
    return w, h, len(zlib.compress(zlib.decompress(idat)[::7]))
shots = [('rc-charge', [], 1600, 1000), ('ce-amp', ['--select', 'Q1'], 1600, 1000), ('bridge', [], 1600, 1000), ('inverting-amp', [], 1600, 1000), ('half-wave', [], 1600, 1000), ('rlc-ringing', [], 1600, 1000),
         ('astable', ['--select', 'C1'], 1600, 1000), ('buck', ['--select', 'V2'], 1600, 1000), ('sallen-key', ['--tab', 'bode'], 1600, 1000), ('diode-clipper', ['--size', '1100x700'], 1100, 700), ('ce-amp', ['--scale', '1.5', '--size', '1600x1000'], 2400, 1500), ('rlc-ringing', ['--cursors'], 1600, 1000), ('pll', ['--tab', 'bode'], 1600, 1000)]
bad = 0
for n, (key, extra, w, h) in enumerate(shots):
    f = out / f'{n:02}-{key}.png'
    if f.exists(): f.unlink()
    try:
        r = subprocess.run([str(exe), '--screenshot', str(f), '--example', key, *extra], capture_output=True, timeout=60)
        if r.returncode: raise AssertionError(f'exit code {r.returncode}: {r.stderr.decode(errors="replace")[:300]}')
        gw, gh, size = png(f)
        assert (gw, gh) == (w, h), f'size {gw}x{gh}, expected {w}x{h}'
        assert size > 4000, 'the picture is almost empty'
        print('ok  ', f.name)
    except Exception as e: bad += 1; print('FAIL', f.name, e)
for args in (['--screenshot', str(out / 'x.png'), '--example', 'nope'], ['--screenshot'], ['--screenshot', str(out / 'x.png'), '--size', 'big']):
    try:
        r = subprocess.run([str(exe), *args], capture_output=True, timeout=20)
        if r.returncode == 0: bad += 1; print('FAIL: exit code 0 for', args[2:] or args)
    except subprocess.TimeoutExpired: bad += 1; print('FAIL: hangs (or shows a window) for', args[2:] or args)
# The scope's FFT pane (the crossover's three tones) and XY mode (the class-AB amplifier's transfer curve): a line added
# to a copy of the example.
for name, example, line in (('fft', 'crossover', 'math op=fft a=P4'), ('xy', 'class-ab-amp', 'xy on x=P2 y=P1')):
    src = next(root.glob(f'examples/*/*-{example}.ohm')).read_text(encoding='utf-8').replace('\ndiv ', f'\n{line}\ndiv ', 1)
    (out / f'{name}.ohm').write_text(src, encoding='utf-8')
    f = out / f'{name}.png'
    if f.exists(): f.unlink()
    try:
        r = subprocess.run([str(exe), '--screenshot', str(f), '--file', str(out / f'{name}.ohm')], capture_output=True, timeout=60)
        if r.returncode: raise AssertionError(f'exit code {r.returncode}: {r.stderr.decode(errors="replace")[:300]}')
        gw, gh, size = png(f)
        assert size > 4000, 'the picture is almost empty'
        print('ok  ', f.name)
    except Exception as e: bad += 1; print('FAIL', f.name, e)
f = out / 'smoke.png'
if f.exists(): f.unlink()
try:
    r = subprocess.run([str(exe), '--smoke', str(f)], capture_output=True, timeout=40)
    if r.returncode: raise AssertionError(f'exit code {r.returncode}: {r.stderr.decode(errors="replace")[:300]}')
    png(f); print('ok   the real window, hidden (--smoke)')
except Exception as e: bad += 1; print('FAIL --smoke:', e)
print(len(shots), 'pictures,', bad, 'problems'); sys.exit(1 if bad else 0)
