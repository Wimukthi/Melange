# Runs every tests/reference/*.cir in ngspice and writes the matching .csv that tests/test_reference.cpp compares with,
# and NAME.meas with ngspice's values of the deck's .meas lines.
# Read-only.  Not part of the program: a developer runs it once per new deck, and after an ngspice update.
#   py -3 -I tools/make_reference.py [path to ngspice_con.exe or ngspice.exe] [deck name ...]
# The ngspice path can also come from the environment variable NGSPICE.  ngspice runs each deck with
#   - the deck's own temperature (ngspice's 27 C unless the deck sets .temp or .options temp, as Melange),
#   - tight tolerances, and output interpolated to the .tran step, so the times are Melange's.
import os, pathlib, re, shutil, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
DECKS = ROOT / 'tests' / 'reference'
OPTIONS = '.options reltol=1e-6 abstol=1e-15 vntol=1e-9 interp\n'


def find_ngspice(argv):
    for a in argv:
        if a.lower().endswith('.exe') or os.sep in a or '/' in a:
            return a
    if os.environ.get('NGSPICE'):
        return os.environ['NGSPICE']
    for name in ('ngspice_con', 'ngspice'):
        if shutil.which(name):
            return shutil.which(name)
    sys.exit('ngspice not found: give its path, or set NGSPICE')


def signal_name(raw):
    """ngspice vector name -> the name Melange's run() uses, or None for vectors that are not compared."""
    n = raw.lower()
    if n in ('onoise_spectrum', 'inoise_spectrum'):   # the noise analysis' densities
        return n.split('_')[0]
    m = re.fullmatch(r'v\(([\w.]+)\)', n)
    if m:
        return f'V({m.group(1)})'
    m = re.fullmatch(r'i\(([\w.]+)\)', n) or re.fullmatch(r'([\w.]+)#branch', n)
    if m:
        return f'I({m.group(1)})'
    if re.fullmatch(r'[\w.]+', n) and n not in ('time', 'frequency', 'v-sweep', 'i-sweep'):
        return f'V({n})'                      # older ngspice writes node voltages by bare name
    return None


def num(v):
    try:
        return float(v)
    except ValueError:   # ngspice writes "-nan(ind)" for a .sens value it could not make
        return float('nan')


def read_raw(text):
    """The last plot of an ASCII rawfile: (names, points, complex), points as lists of numbers or (re, im) pairs."""
    plots = text.split('Title:')[1:]
    if not plots:
        raise ValueError('no plot in the rawfile')
    lines = plots[-1].splitlines()
    flags, nvars, names, i = '', 0, [], 0
    while i < len(lines):
        line = lines[i]
        if line.startswith('Flags:'):
            flags = line.split(':', 1)[1].strip()
        elif line.startswith('No. Variables:'):
            nvars = int(line.split(':', 1)[1])
        elif line.startswith('Variables:'):
            for k in range(nvars):
                names.append(lines[i + 1 + k].split()[1])
            i += nvars
        elif line.startswith('Values:'):
            break
        i += 1
    cplx = 'complex' in flags
    values = ' '.join(lines[i + 1:]).split()
    pts, k = [], 0
    while k < len(values):
        k += 1                                 # the point index
        row = []
        for _ in range(nvars):
            v = values[k]; k += 1
            row.append(tuple(num(p) for p in v.split(',')) if cplx else num(v))
        pts.append(row)
    return names, pts, cplx


def run_deck(ngspice, cir, work):
    text = cir.read_text(encoding='utf-8')
    raw = work / (cir.stem + '.raw')
    control = f'{OPTIONS}.control\nset filetype=ascii\nrun\nwrite {raw.as_posix()}\n.endc\n'
    noise = re.search(r'(?im)^\.noise\s', text) is not None
    if noise:   # the densities are plot noise1, the totals plot noise2
        control = (f'{OPTIONS}.control\nset filetype=ascii\nrun\nsetplot noise1\nwrite {raw.as_posix()}\n'
                   'setplot noise2\nprint onoise_total inoise_total\n.endc\n')
    tf = re.search(r'(?im)^\.tf\s', text) is not None
    sens = re.search(r'(?im)^\.sens\s', text) is not None   # DC only: ngspice 47's AC sensitivities are not usable
    if tf or sens:   # the results are printed: transfer_function, SRC#input_impedance, output_impedance_at_v(...)
        control = f'{OPTIONS}.control\nset filetype=ascii\nrun\nwrite {raw.as_posix()}\nprint all\n.endc\n'
    body = re.split(r'(?im)^\.end\s*$', text)[0]
    # .include and .lib files are named relative to the deck; ngspice runs a copy elsewhere
    body = re.sub(r'(?im)^(\.(?:include|inc|lib)\s+)(\S+)', lambda m: m.group(1) + '"' + (cir.parent / m.group(2).strip('"\'')).as_posix() + '"', body)
    deck = work / cir.name
    deck.write_text(body + control + '.end\n', encoding='utf-8')
    r = subprocess.run([ngspice, '-b', str(deck)], capture_output=True, text=True, timeout=600)
    if r.returncode != 0 or not raw.exists():
        sys.exit(f'{cir.name}: ngspice failed\n{r.stdout[-2000:]}\n{r.stderr[-2000:]}')
    names, pts, cplx = read_raw(raw.read_text(encoding='utf-8', errors='replace'))
    keep = [(k, signal_name(n)) for k, n in enumerate(names) if k > 0 and signal_name(n)]
    # ngspice makes E/G VALUE= sources of its own helper parts: a node NAME_int1 and a B source bNAME; not compared
    helpers = {s[2:-6].lower() for _, s in keep if s.lower().endswith('_int1)')}
    keep = [(k, s) for k, s in keep if not s.lower().endswith('_int1)') and s.lower() not in {f'i(b{h})' for h in helpers}]
    is_op = len(pts) == 1 and not cplx
    head = ['x']
    for _, s in keep:
        head += [s + '.re', s + '.im'] if cplx else [s]
    out = [','.join(head)]
    if is_op:                                  # an operating point has no scale: variable 0 is a signal too
        keep = [(k, signal_name(n)) for k, n in enumerate(names) if signal_name(n)]
        head = ['x'] + [s for _, s in keep]
        out = [','.join(head), ','.join(['0'] + [repr(pts[0][k]) for k, _ in keep])]
    else:
        for row in pts:
            x = row[0][0] if cplx else row[0]
            cells = [repr(x)]
            for k, _ in keep:
                cells += [repr(row[k][0]), repr(row[k][1])] if cplx else [repr(row[k])]
            out.append(','.join(cells))
    if tf or sens:   # the .tf and .sens results are only in NAME.meas
        keep, out = [], ['x', '0']
    cir.with_suffix('.csv').write_text('\n'.join(out) + '\n', encoding='utf-8')
    # .meas lines: ngspice prints "name = value ..." for each; they go to NAME.meas as "name value" lines
    wanted = [m.lower() for m in re.findall(r'(?im)^\.meas(?:ure)?\s+\w+\s+(\w+)', text)]
    if noise:
        wanted += ['onoise_total', 'inoise_total']
    if sens:   # "r1 = value": d output / d value of an element; R C L give PART:value, V I PART:offset (their DC value)
        got = {}
        for line in r.stdout.splitlines():
            m = re.match(r'^\s*([a-z][a-z0-9]*)\s*=\s*([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)\s*$', line.lower())
            if m and m.group(1)[0] in 'rclvi':
                got[m.group(1) + (':offset' if m.group(1)[0] in 'vi' else ':value')] = m.group(2)
        if not got:
            sys.exit(f'{cir.name}: ngspice gave no sensitivities\n' + r.stdout[-3000:])
        cir.with_suffix('.meas').write_text(''.join(f'{k} {v}\n' for k, v in got.items()), encoding='utf-8')
        wanted = list(got)
    elif tf:
        got = {}
        for line in r.stdout.splitlines():
            m = re.match(r'^\s*(\S+)\s*=\s*([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)\s*$', line)
            if not m:
                continue
            n = m.group(1).lower()
            key = ('transfer_function' if n == 'transfer_function' else 'input_impedance' if n.endswith('#input_impedance')
                   else 'output_impedance' if n.startswith('output_impedance_at_') else None)   # SRC#output_impedance of i( ): 1e20, left out
            if key:
                got[key] = m.group(2)
        if 'transfer_function' not in got:
            sys.exit(f'{cir.name}: ngspice gave no transfer function\n' + r.stdout[-3000:])
        cir.with_suffix('.meas').write_text(''.join(f'{k} {v}\n' for k, v in got.items()), encoding='utf-8')
        wanted = list(got)
    elif wanted:
        got = {}
        for line in r.stdout.splitlines():
            m = re.match(r'^\s*(\w+)\s*=\s*([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)', line)
            if m and m.group(1).lower() in wanted:
                got[m.group(1).lower()] = m.group(2)
        missing = [w for w in wanted if w not in got]
        if missing:
            sys.exit(f'{cir.name}: ngspice gave no value for ' + ', '.join(missing) + '\n' + r.stdout[-3000:])
        cir.with_suffix('.meas').write_text(''.join(f'{w} {got[w]}\n' for w in wanted), encoding='utf-8')
    # .four: ngspice prints a table per output; its THD, magnitudes and phases go to NAME.meas as four_SIG_thd,
    # four_SIG_magN and four_SIG_phaseN (N from 0; the phase from 1)
    if re.search(r'(?im)^\.four(?:ier)?\s', text):
        lines, sig, four = r.stdout.splitlines(), None, []
        for line in lines:
            m = re.match(r'^Fourier analysis for (\S+):', line)
            if m:
                sig = m.group(1).lower()
                continue
            m = re.search(r'THD:\s*([-+0-9.eE]+)\s*%', line)
            if m and sig:
                four.append(f'four_{sig}_thd {m.group(1)}')
                continue
            m = re.match(r'^\s*(\d+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s+([-+0-9.eE]+)\s*$', line)
            if m and sig:
                four.append(f'four_{sig}_mag{m.group(1)} {m.group(3)}')
                if m.group(1) != '0':
                    four.append(f'four_{sig}_phase{m.group(1)} {m.group(4)}')
        if not four:
            sys.exit(f'{cir.name}: ngspice printed no Fourier table\n' + r.stdout[-3000:])
        meas = cir.with_suffix('.meas')
        old = meas.read_text(encoding='utf-8') if wanted and meas.exists() else ''
        meas.write_text(old + ''.join(f + '\n' for f in four), encoding='utf-8')
        wanted = list(wanted) + four
    print(f'{cir.name}: {len(pts)} points, {len(keep)} signals' + (f', {len(wanted)} measurements' if wanted else ''))


def main():
    args = sys.argv[1:]
    ngspice = find_ngspice(args)
    wanted = {a for a in args if not (a.lower().endswith('.exe') or os.sep in a or '/' in a)}
    with tempfile.TemporaryDirectory() as tmp:
        for cir in sorted(DECKS.glob('*.cir')):
            if not wanted or cir.stem in wanted:
                run_deck(ngspice, cir, pathlib.Path(tmp))


main()
