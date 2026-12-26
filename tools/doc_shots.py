# Retakes the pictures of docs/ with the built program: py -3 -I tools/doc_shots.py [name ...]   (no names: all of them)
# Most are drawn off the screen, several at once.  The last few are of the real window, which must not be locked
# away; the program's Melange.ini is put back after them.  Circuits made only for a picture are in tools/doc-shots.
import concurrent.futures, os, pathlib, shutil, struct, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
build = pathlib.Path(os.environ.get('MELANGE_BUILD', 'C:/QwenProjects/Melange-build'))
exe, images, own = build / 'Melange.exe', root / 'docs' / 'images', root / 'tools' / 'doc-shots'

def example(key): return str(next((root / 'examples').glob(f'*/*-{key}.ohm')))
def shot(circuit, size, *more): return ['--file', str(own / circuit) if circuit.endswith('.ohm') else example(circuit), '--size', size, *more]

pictures = {   # name: the arguments of --screenshot
    'hero': shot('class-ab-amp', '1600x950', '--run', '0.005'),
    'window': shot('ce-amp', '1600x950'),
    'pin-tag': shot('cmos-12v', '1500x900', '--mouse', '932x357'),
    'bode': shot('sallen-key', '1500x900', '--simulate', 'ac'),
    'results-ac': shot('sallen-key', '1500x900', '--simulate', 'ac', '--cursors'),
    'results-tran': shot('mosfet-switch', '1500x900', '--simulate', 'tran', '--cursors'),
    'results-step': shot('step-values', '1500x900', '--simulate', 'tran', '--cursors'),
    'results-step-ac': shot('step-values', '1500x900', '--simulate', 'ac'),
    'results-spread': shot('monte-carlo', '1500x1000', '--simulate', 'ac'),
    'results-histogram': shot('monte-carlo', '1500x900', '--simulate', 'ac:1', '--cursors'),
    'results-spread-op': shot('builds.ohm', '1500x900', '--simulate', 'op'),
    'results-op': shot('ce-amp', '1500x900', '--simulate', 'op'),
    'results-noise': shot('ce-amp', '1500x900', '--simulate', 'noise'),
    'spectrum': shot('crossover', '1600x1000', '--simulate', 'spectrum'),
    'panel-analysis': shot('crossover', '1600x1000', '--simulate', 'ac'),
    'messages': shot('microcontroller', '1500x900', '--tab', 'messages'),
    'component-kinds': shot('rc-charge', '1200x800', '--component', 'new', '--mouse', '225x212'),
    'component-values': shot('rc-charge', '1200x800', '--component', str(own / 'my-opamp.lib'), '--mouse', '200x230'),
    'component-ask': shot('rc-charge', '1200x800', '--component', 'ask'),
    'component-service': shot('rc-charge', '1200x800', '--component', 'ask-send'),
    'component-guess': shot('rc-charge', '1200x800', '--component', str(own / 'my-ai-opamp.lib')),
    'component-logic': shot('rc-charge', '1200x800', '--component', str(own / 'my-decoder.lib'), '--mouse', '200x380'),
    'component-drawing': shot('r2r-dac', '1200x800', '--component', 'drawing'),
    'component': shot('rc-charge', '1200x800', '--component', str(own / 'xreg.lib')),
    'component-buck': shot('rc-charge', '1200x800', '--component', str(own / 'my-buck.lib')),
    'component-lm3886': shot('rc-charge', '1200x800', '--component', str(root / 'lib' / 'LM3886.lib')),
    'examples-browser': shot('ce-amp', '1500x940', '--examples', ''),
    'parts-explorer': shot('ce-amp', '1500x940', '--select', 'Q1', '--parts', 'npn >60V'),
    'parts-groups': shot('ce-amp', '1500x940', '--parts', 'Optocouplers and switches'),
    'find-part': shot('ce-amp', '1500x900', '--find', '2N'),
    'waveform-editor': shot('rc-charge', '1500x900', '--select', 'V1', '--source'),
    'context-menu': shot('ce-amp', '1500x900', '--select', 'R1', '--menu'),
    'settings-schemes': shot('ce-amp', '1500x900', '--settings', 'Schemes'),
    'settings-ai': shot('ce-amp', '1500x900', '--settings', 'AI', '--set', 'aiProvider=Anthropic (Claude)', '--set', 'aiModel=claude-opus-5-6'),
    'settings-drawing': shot('ce-amp', '1500x900', '--settings', 'Drawing'),
    'about': shot('ce-amp', '1500x900', '--about'),
    'mcu': shot('microcontroller', '1500x900', '--run', '1'),
    'code-editor': shot('microcontroller', '1240x800', '--code', 'U1', '--run', '1', '--code-do', 'go:15:46', '--code-do', 'key:enter', '--code-do', 'type:dig'),
    'speed': shot('stereo-fm-radio', '1900x1150', '--topic', 'speed', '--run', '0.004'),
    'sketch': shot('microcontroller', '1240x800', '--code', 'U1', '--run', '3', '--code-do', 'with:' + str(root / 'tests/sketches/door.ino'), '--code-do', 'act:upload', '--code-do', 'act:bottom1', '--code-do', 'act:side0', '--code-do', 'go:9:16'),
    'digital-12v': shot('cmos-12v', '1500x900'),
    'sampling': shot('sampling', '1500x900'),
    'sheet-inside': shot('r2r-dac', '1500x900', '--sheet', 'X1'),
    'palette-compact': shot('cmos-12v', '1500x900', '--set', 'paletteSize=Compact'),
    'palette-icons': shot('cmos-12v', '1500x900', '--set', 'paletteSize=Icons only'),
    'real-off': shot('rlc-ringing', '1400x900', '--run', '0.02'),
    'real-on': shot('rlc-real.ohm', '1400x900', '--run', '0.02'),
    'real-smoke': shot('magic-smoke', '1400x900', '--run', '0.08'),
    'real-heat': shot('thermal-runaway', '1400x900', '--run', '1.2'),
    'real-noise': shot('noise', '1400x900'),
    'real-saturation': shot('saturation', '1400x900'),
    'real-ghosts': shot('tolerance-spread', '1400x900'),
    'scope-channels': shot('channels.ohm', '1600x1000', '--run', '0.02', '--mouse', '300x780'),
    'scope-current': shot('current.ohm', '1400x900'),
    'scope-trigger': shot('trigger.ohm', '1400x900'),
    'scope-measure': shot('measure.ohm', '1700x1000'),
    'scope-cursors': shot('rlc-ringing', '1600x1000', '--cursors'),
    'scope-fft': shot('fft.ohm', '1600x1000'),
    'scope-math': shot('math.ohm', '1600x1000'),
    'panel-trace': shot('crossover', '1500x900', '--topic', 'ch:P1'),
    'panel-math': shot('formula.ohm', '1600x1000', '--topic', 'math:M1'),
    'panel-new-math': shot('math.ohm', '1500x900', '--topic', 'math'),
    'panel-trigger': shot('trigger.ohm', '1400x900', '--topic', 'trig'),
    'add-live': shot('rc-charge', '1500x900', '--add'),
    'add-analysis': shot('sallen-key', '1500x900', '--simulate', 'ac', '--add'),
    'analyses-list': shot('rc-charge', '1400x1000', '--tab', 'results'),
    'scope-xy': shot('xy.ohm', '1600x1000'),
}
# The menu AI's pages, with an answer from a file: ai_try draws them, and nothing is asked.
def ai(circuit, key, *steps): return [str(own / circuit) if circuit.endswith('.ohm') else circuit, 'size:1500x950', 'answer:' + str(own / f'ai-{key}-answer.txt'), *steps]
talks = {
    'ai-ask': ai('ce-amp', 'ask', 'open:ask', 'type:ai:ask|question=What does R3 do?', 'press:ai:send'),
    'ai-fix': ai('ai-fix-amp.ohm', 'fix', 'open:fix', 'type:ai:fix|say=It should give twice the input, but the output jumps between -15 V and 15 V', 'press:ai:fix|ask', 'press:ai:send'),
    'ai-goal': ai('astable', 'goal', 'open:goal', 'type:ai:goal|goal=blink once a second', 'press:ai:goal|find', 'press:ai:send'),
    'ai-draw': ai('-', 'draw', 'open:draw', 'type:ai:draw|wish=a blinker with two transistors and an LED', 'press:ai:draw|go', 'press:ai:send', 'press:ai:draw|open', 'run:8'),
    'ai-write': ai('ai-write-lab.ohm', 'write', 'select:U1', 'open:write', 'type:ai:write|wish=a pulse of 100 ms at pin 13 each time the button at pin 2 is pressed', 'press:ai:write|go', 'press:ai:send'),
}
# The drawing assistant, which asks no AI: the mouse rests, clicks and pulls as a person's.
def assist(circuit, *steps): return [str(own / circuit) if circuit.endswith('.ohm') else circuit, 'size:1400x850', 'run:1', *steps]
talks.update({
    'assist-mark': assist('assist-led.ohm', 'bulb:D1', 'run:1'),
    'assist-hover': assist('ce-amp', 'rest:C3'),
    'assist-next': assist('assist-start.ohm', 'pull:0,-2,2,-2'),
    'assist-block': ['-', 'size:1400x850', 'find:filter 1 kHz'],
    'assist-blinker': ['-', 'size:1400x850', 'find:555 blinker 2 Hz', 'key:13', 'click:0,0', 'run:14'],
    'ai-tip': ai('assist-tip.ohm', 'tip', 'open:tip', 'type:ai:tip|wish=warn when an LED gets more than 20 mA', 'press:ai:tip|go', 'press:ai:send', 'run:1'),
})
for scheme in ('Paper', 'Nord', 'Amber CRT', 'Solarized Light', 'Synthwave', 'Blueprint'):
    pictures['scheme-' + scheme.replace(' ', '-').lower()] = shot('astable', '1200x720', '--scheme', scheme)
for f in sorted((root / 'examples').glob('*/*.ohm')):
    if (images / 'examples' / (f.stem.split('-', 1)[1] + '.png')).exists(): pictures['examples/' + f.stem.split('-', 1)[1]] = ['--file', str(f), '--size', '2400x1500' if 'stereo-fm' in f.stem else '1200x720']

windows = {   # name: the arguments of --window-shot, and what is added to the picture's name
    'scope-afterglow': (['--file', str(own / 'beat.ohm'), '--afterglow', '3'], ''),
    'scope-reference': (['--ref-from', str(own / 'rlc10.ohm'), '--file', str(own / 'rlc40.ohm')], ''),
    'second-panel': (['--example', 'crossover', '--move-tab', 'results', '--simulate'], ''),
    'tab-drag': (['--example', 'crossover', '--tab-drag', '700', '800'], ''),
    'docking': (['--example', 'rc-charge', '--dock-hover', 'palette', '1570', '510'], '-moving'),
}

def run(args, program=exe):
    r = subprocess.run([str(program), *args], capture_output=True, text=True, timeout=120)
    return '' if r.returncode == 0 else f'exit {r.returncode} {(r.stdout + r.stderr).strip()}'

def size(p):
    b = p.read_bytes()[:24]
    return struct.unpack('>II', b[16:24]) if b[:4] == b'\x89PNG' else None

wanted = sys.argv[1:] or [*pictures, *talks, 'circuit-ce-amp', *windows]
bad = 0
def report(name, wrong):
    global bad
    if wrong: bad += 1
    if wrong: print('FAIL', name, wrong)

with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 3)) as pool:
    jobs = {n: pool.submit(run, ['--screenshot', str(images / (n + '.png')), *pictures[n]]) for n in wanted if n in pictures}
    jobs.update({n: pool.submit(run, [*talks[n], 'png:' + str(images / (n + '.png'))], build / 'ai_try.exe') for n in wanted if n in talks})
    if 'circuit-ce-amp' in wanted: jobs['circuit-ce-amp'] = pool.submit(run, ['--screenshot', str(images / 'circuit-ce-amp.svg'), '--file', example('ce-amp')])
    for n, j in jobs.items(): report(n, j.result())

shots = build / 'doc-shots'
shots.mkdir(exist_ok=True)
ini, kept = build / 'Melange.ini', shots / 'Melange.ini.kept'
if any(n in windows for n in wanted):
    if ini.exists(): shutil.copy2(ini, kept)
    try:
        for n in wanted:
            if n not in windows: continue
            args, suffix = windows[n]
            out = shots / (n + '.png')
            made = shots / (n + suffix + '.png')
            made.unlink(missing_ok=True)
            wrong = run(['--window-shot', str(out), *args])
            if not wrong and (not made.exists() or made.stat().st_size < 60000): wrong = 'blank: is the screen locked?'
            if not wrong: shutil.copy2(made, images / (n + '.png'))
            report(n, wrong)
    finally:
        if kept.exists(): shutil.copy2(kept, ini)
for n in wanted:
    if n not in pictures and n not in talks and n not in windows and n != 'circuit-ce-amp': report(n, 'no such picture')
print(len(wanted), 'pictures,', bad, 'problems')
sys.exit(1 if bad else 0)
