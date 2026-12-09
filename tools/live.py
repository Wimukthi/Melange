# Starts the real program with its window and uses it through window messages: value box, wheel, dialogs, files, closing.  Not part of check.cmd, because windows appear on the desktop.
import ctypes, os, pathlib, struct, subprocess, sys, tempfile, time, zlib
from ctypes import wintypes as w
u, g, k = ctypes.WinDLL('user32', use_last_error=True), ctypes.WinDLL('gdi32'), ctypes.WinDLL('kernel32')
u.SetProcessDpiAwarenessContext.argtypes = [ctypes.c_void_p]; u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
for f in ('SendMessageW', 'PostMessageW'): getattr(u, f).argtypes = [w.HWND, w.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
u.SendMessageW.restype = ctypes.c_ssize_t
for f in ('GetDC', 'FindWindowExW', 'GetWindow'): getattr(u, f).restype = ctypes.c_void_p
u.FindWindowExW.argtypes = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR]
for f in ('CreateCompatibleDC', 'CreateCompatibleBitmap', 'SelectObject'): getattr(g, f).restype = ctypes.c_void_p
g.CreateCompatibleDC.argtypes = [ctypes.c_void_p]; g.CreateCompatibleBitmap.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]; g.SelectObject.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
g.GetDIBits.argtypes = [ctypes.c_void_p, ctypes.c_void_p, w.UINT, w.UINT, ctypes.c_void_p, ctypes.c_void_p, w.UINT]; u.SetWindowPos.argtypes = [w.HWND, ctypes.c_void_p] + [ctypes.c_int] * 4 + [w.UINT]; g.BitBlt.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 4 + [ctypes.c_void_p] + [ctypes.c_int] * 2 + [w.DWORD]
root = pathlib.Path(__file__).resolve().parent.parent; build = pathlib.Path(os.environ.get('OHMBENCH_BUILD', 'C:/QwenProjects/OhmBench-build')); out = build / 'shots'; bad = 0; main = None
def check(ok, what):
    global bad; bad += not ok; print('ok  ' if ok else 'FAIL', what)
def wait(f, t=8):
    e = time.time() + t
    while time.time() < e:
        r = f()
        if r: return r
        time.sleep(0.05)
    return None
def windows(pid):
    r = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def cb(h, _):
        p = w.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(h): c = ctypes.create_unicode_buffer(99); u.GetClassNameW(h, c, 99); r.append((h, c.value))
        return True
    u.EnumWindows(cb, 0); return r
def title(h): b = ctypes.create_unicode_buffer(300); u.GetWindowTextW(h, b, 300); return b.value
def picture(h, name):
    r = w.RECT(); u.GetWindowRect(h, ctypes.byref(r)); W, H = r.right - r.left, r.bottom - r.top; dc = u.GetDC(None); m = g.CreateCompatibleDC(dc); b = g.CreateCompatibleBitmap(dc, W, H); g.SelectObject(m, b); u.SetWindowPos(h, -1, 0, 0, 0, 0, 0x13); time.sleep(0.4); g.BitBlt(m, 0, 0, W, H, dc, r.left, r.top, 0xCC0020)  # from the screen, the window on top: PrintWindow does not see what Direct2D draws
    buf = ctypes.create_string_buffer(W * H * 4); hd = struct.pack('<IiiHHIIiiII', 40, W, -H, 1, 32, 0, 0, 0, 0, 0, 0); g.GetDIBits(m, b, 0, H, buf, ctypes.create_string_buffer(hd, 44), 0); d = bytearray(buf.raw); d[0::4], d[2::4] = d[2::4], d[0::4]; d[3::4] = b'\xff' * (W * H)
    if h == main: n = len({bytes(d[(y * W + x) * 4:(y * W + x) * 4 + 4]) for y in range(H // 4, H - 60, 3) for x in range(40, W - 300)}); check(n > 8, '%s shows a drawing (%d colours; a switched-off display leaves it blank)' % (name, n))
    ch = lambda t, x: struct.pack('>I', len(x)) + t + x + struct.pack('>I', zlib.crc32(t + x)); (out / name).write_bytes(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(b''.join(b'\0' + bytes(d[y * W * 4:(y + 1) * W * 4]) for y in range(H)), 4)) + ch(b'IEND', b''))
def cpu(p, t):
    f = [w.FILETIME() for _ in range(4)]; v = []
    for i in range(2):
        k.GetProcessTimes(w.HANDLE(int(p._handle)), *[ctypes.byref(x) for x in f]); v.append(sum((x.dwHighDateTime << 32) + x.dwLowDateTime for x in f[2:]) / 1e7)
        if not i: time.sleep(t)
    return 100 * (v[1] - v[0]) / t
folder = pathlib.Path(tempfile.mkdtemp(prefix='ohmbench')); src = folder / 'divider.ohm'
p = subprocess.Popen([str(build / 'OhmBench.exe')], cwd=str(folder))
try:
    h = wait(lambda: next((x for x, c in windows(p.pid) if c == 'OhmBench'), None)); main = h; check(bool(h), 'the window opens'); time.sleep(1.5); s = u.GetDpiForWindow(h) / 96; cr = w.RECT(); u.GetClientRect(h, ctypes.byref(cr)); print('    client', cr.right, 'x', cr.bottom, 'scale', s, '-', title(h))
    pos = lambda x, y: (int(y) & 0xffff) << 16 | (int(x) & 0xffff)
    def click(x, y): u.PostMessageW(h, 0x200, 0, pos(x, y)); u.PostMessageW(h, 0x201, 1, pos(x, y)); u.PostMessageW(h, 0x202, 0, pos(x, y)); time.sleep(0.3)
    def key(v): u.PostMessageW(h, 0x100, v, 1); u.PostMessageW(h, 0x101, v, 0xC0000001 - (1 << 32)); time.sleep(0.2)
    menu = lambda i: (u.PostMessageW(h, 0x111, i, 0), time.sleep(0.4))
    print('    processor while running: %.0f %% of one core' % cpu(p, 3)); picture(h, 'live-start.png')
    menu(1); check('Untitled' in title(h), 'File > New')                                 # an empty sheet: zoom 18, the origin in the middle of the canvas
    key(ord('R')); cx, cy = (150 * s + cr.right - 240 * s) / 2, 300 * s; click(cx, cy); key(27); check(title(h).startswith('●'), 'R and a click place a resistor; the title shows the change')
    fx, fy = cr.right - 60 * s, (44 + 30 + 34 + 15) * s; click(fx, fy); e = u.FindWindowExW(h, None, 'EDIT', None); check(bool(e) and bool(u.IsWindowVisible(e)), 'a click on the value shows the edit box'); picture(h, 'live-edit.png')
    if e:
        u.SendMessageW(e, 0xB1, 0, -1)
        for c in '4k7': u.PostMessageW(e, 0x102, ord(c), 1)
        time.sleep(0.2); u.PostMessageW(e, 0x100, 13, 1); time.sleep(0.4); check(not u.IsWindowVisible(e), 'Enter closes the edit box')
    pt = w.POINT(int(cx), int(cy)); u.ClientToScreen(h, ctypes.byref(pt)); u.PostMessageW(h, 0x20A, 240 << 16, pos(pt.x, pt.y)); time.sleep(0.3); picture(h, 'live-wheel.png')
    u.PostMessageW(h, 0x10, 0, 0); box = wait(lambda: next((x for x, c in windows(p.pid) if c == '#32770'), None)); check(bool(box), 'closing asks about the changes')
    if box: time.sleep(0.4); picture(box, 'live-ask.png'); u.PostMessageW(box, 0x10, 0, 0); time.sleep(0.6); check(p.poll() is None and title(h).startswith('●'), 'closing that question keeps the program and the changes')
    u.PostMessageW(h, 0x111, 4, 0); box = wait(lambda: next((x for x, c in windows(p.pid) if c == '#32770'), None)); check(bool(box), 'Save as opens the dialog'); time.sleep(1.5)
    if box:
        picture(box, 'live-save.png'); found = []
        @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
        def cb(c, _):
            n = ctypes.create_unicode_buffer(99); u.GetClassNameW(c, n, 99)
            if n.value == 'Edit' and u.IsWindowVisible(c): found.append(c)
            return True
        u.EnumChildWindows(w.HWND(box), cb, 0)
        if found: t = ctypes.create_unicode_buffer(str(src)); u.SendMessageW(found[0], 0xC, 0, ctypes.addressof(t)); time.sleep(0.2)
        u.PostMessageW(box, 0x111, 1, 0); check(bool(wait(src.exists)), 'the file is where the dialog said'); time.sleep(0.6); check(title(h) == 'divider.ohm - OhmBench', 'the title shows the file: ' + title(h))
        if src.exists(): check('4700' in src.read_text() or '4.7' in src.read_text(), 'the typed 4k7 is in the file')
    menu(201); time.sleep(1); picture(h, 'live-example.png'); menu(16); picture(h, 'live-bode.png'); menu(15); check(title(h).startswith('RLC'), 'an example opens: ' + title(h))
    click(10 * s + 331 * s, 22 * s); time.sleep(0.5); print('    processor while stopped: %.1f %% of one core' % cpu(p, 3)); picture(h, 'live-stopped.png'); u.ShowWindow(h, 6); time.sleep(0.5); print('    minimised: %.1f %%' % cpu(p, 2)); u.ShowWindow(h, 4); time.sleep(0.5)
    u.PostMessageW(h, 0x10, 0, 0); check(wait(lambda: p.poll() is not None) and p.returncode == 0, 'it closes without a question when nothing changed')
    if src.exists():
        p = subprocess.Popen([str(build / 'OhmBench.exe'), str(src)]); h = wait(lambda: next((x for x, c in windows(p.pid) if c == 'OhmBench'), None)); time.sleep(0.8); check(title(h) == 'divider.ohm - OhmBench', 'a file on the command line opens'); u.PostMessageW(h, 0x10, 0, 0); check(bool(wait(lambda: p.poll() is not None)), 'and closes')
finally:
    if p.poll() is None: p.kill()
    for f in folder.iterdir(): f.unlink()
    folder.rmdir()
print(bad, 'problems'); sys.exit(bool(bad))
