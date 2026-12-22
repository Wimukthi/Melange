# Checks how Melange talks to an AI service, against a stand-in on this computer: py -3 -I tools/ask_check.py Melange.exe FOLDER
# It keeps its own small PDF and the results in FOLDER.  Nothing is sent elsewhere; the test key is kept and forgotten again.
import base64, json, pathlib, socket, subprocess, sys, threading, time
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
exe, folder = sys.argv[1], pathlib.Path(sys.argv[2]).resolve()
folder.mkdir(parents=True, exist_ok=True)

def pdf(pages):
    o = [b'<< /Type /Catalog /Pages 2 0 R >>', None, b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>']; kids = []
    for t in pages:
        s = b'BT /F1 12 Tf 72 700 Td (%s) Tj ET' % t.encode() if t else b'0 0 m 100 100 l S'
        o.append(b'<< /Length %d >>\nstream\n' % len(s) + s + b'\nendstream')
        o.append(b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R >> >> /Contents %d 0 R >>' % len(o)); kids.append(b'%d 0 R' % len(o))
    o[1] = b'<< /Type /Pages /Count %d /Kids [%s] >>' % (len(kids), b' '.join(kids)); b = b'%PDF-1.4\n'; at = []
    for i, x in enumerate(o): at.append(len(b)); b += b'%d 0 obj\n' % (i + 1) + x + b'\nendobj\n'
    return b + b'xref\n0 %d\n0000000000 65535 f \n' % (len(o) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(o) + 1, len(b))
sheet = pdf(['First page with the bandwidth of 5 MHz', '', 'Third page: supply current 2 mA typical']); (folder / 'sheet.pdf').write_bytes(sheet)
(folder / 'scan.pdf').write_bytes(pdf(['', ''])); (folder / 'no.pdf').write_bytes(b'<html>not found</html>')

seen, gone = {}, {}
def claude(text, stop='end_turn'):
    ev = [{'type': 'message_start', 'message': {'usage': {'input_tokens': 1000, 'output_tokens': 1}}}, {'type': 'ping'}] + [{'type': 'content_block_delta', 'index': 0, 'delta': {'type': 'text_delta', 'text': c}} for c in text]
    if stop: ev += [{'type': 'message_delta', 'delta': {'stop_reason': stop}, 'usage': {'output_tokens': 200}}, {'type': 'message_stop'}]
    return [b'event: %s\ndata: %s\n\n' % (e['type'].encode(), json.dumps(e).encode()) for e in ev]
class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def note(self, body):
        seen.setdefault(self.path.removesuffix('/messages'), []).append((self.command, {k.lower(): v for k, v in self.headers.items()}, body))
        return len(seen[self.path.removesuffix('/messages')])
    def whole(self, status, body, **more):
        self.send_response(status); self.send_header('Content-Length', str(len(body)))
        for k, v in more.items(): self.send_header(k.replace('_', '-'), v)
        self.end_headers(); self.wfile.write(body)
    def stream(self, parts, wait=0.0):
        self.send_response(200); self.send_header('Content-Type', 'text/event-stream'); self.send_header('Connection', 'close'); self.end_headers(); self.close_connection = True
        for p in parts: self.wfile.write(p); self.wfile.flush(); time.sleep(wait)
    def do_GET(self):
        self.note(b'')
        if self.path != '/v1/models': return self.whole(404, b'{}')
        self.whole(200, b'{"data":[{"id":"local-model"},{"id":"other"}]}')
    def do_POST(self):
        n = self.note(self.rfile.read(int(self.headers['Content-Length']))); p = self.path.removesuffix('/messages')
        if p == '/claude': self.stream(claude('MELANGE COMPONENT \u00b5\u03a9'), 0.05)
        elif p == '/v1/chat/completions': self.stream([b'data: %s\n\n' % json.dumps(d).encode() for d in ({'choices': [{'delta': {'reasoning_content': 'hm'}}]}, {'choices': [{'delta': {'content': 'local'}}]}, {'choices': [{'delta': {}, 'finish_reason': 'stop'}]})] + [b'data: [DONE]\n\n'])
        elif p == '/key': self.whole(401, b'{"error":{"type":"authentication_error","message":"invalid x-api-key"}}')
        elif p == '/busy': self.whole(529, b'{}', retry_after='1') if n < 3 else self.stream(claude('third time'))
        elif p == '/limit': self.whole(429, b'{"error":{"message":"monthly limit"}}', retry_after='999')
        elif p == '/away': self.whole(307, b'', Location='/stolen')
        elif p == '/broken': self.stream(claude('half', None))
        elif p == '/refused': self.stream(claude('', 'refusal'))
        elif p == '/bad': self.whole(400, b'{"error":{"message":"prompt is too long"}}')
        elif p == '/silent':
            self.connection.settimeout(20)
            try: gone[p] = self.connection.recv(1) == b''
            except (ConnectionError, socket.timeout) as e: gone[p] = isinstance(e, ConnectionError)
            gone[p + ' at'] = time.time()
        else: self.whole(404, b'{}')
class Quiet(ThreadingHTTPServer):
    def handle_error(self, *a): pass   # Melange closes a connection when it has what it needs
server = Quiet(('127.0.0.1', 0), H); server.daemon_threads = True; port = server.server_address[1]
threading.Thread(target=server.serve_forever, daemon=True).start()
with socket.socket() as free: free.bind(('127.0.0.1', 0)); closed = free.getsockname()[1]

def run(name, speaks, url, *more, file='sheet.pdf'):
    out = folder / (name + '.txt'); t = time.time()
    code = subprocess.run([exe, '--ask-ai', str(folder / file), {'claude': 'test-model', 'chat': '-'}.get(speaks, speaks), url, str(out), *more], timeout=50).returncode
    return code, out.read_text('utf-8') if out.exists() and code == 0 else '', time.time() - t
base = f'http://127.0.0.1:{port}'
KEY = 'test-key-for-the-stand-in-only'
cases = { 'claude': ('claude', base + '/claude/messages'), 'chat': ('chat', base + '/v1/chat/completions'), 'key': ('claude', base + '/key/messages'), 'busy': ('claude', base + '/busy/messages'), 'limit': ('claude', base + '/limit/messages'),
          'away': ('claude', base + '/away/messages'), 'broken': ('claude', base + '/broken/messages'), 'refused': ('claude', base + '/refused/messages'), 'bad': ('claude', base + '/bad/messages'), 'silent': ('claude', base + '/silent/messages', '1'),
          'nobody': ('claude', f'http://127.0.0.1:{closed}/x'), 'list': ('list', base + '/v1/chat/completions'), 'nolist': ('list', base + '/none/messages'), 'far': ('claude', 'https://example.com/v1') }
with ThreadPoolExecutor(6) as pool:
    jobs = {k: pool.submit(run, k, *v) for k, v in cases.items()}
    jobs['scan'] = pool.submit(run, 'scan', 'chat', base + '/v1/chat/completions', file='scan.pdf'); jobs['no'] = pool.submit(run, 'no', 'claude', base + '/claude/messages', file='no.pdf')
    r = {k: j.result() for k, j in jobs.items()}
before = len(seen['/claude']); r['kept'] = run('kept', 'claude', base + '/claude/messages', '0', KEY); r['keptaway'] = run('keptaway', 'claude', base + '/away/messages', '0', KEY); r['keptchat'] = run('keptchat', 'chat', base + '/v1/chat/completions', '0', KEY)

bad = 0
def check(what, ok, shown=''):
    global bad
    if not ok: bad += 1; print('FAIL', what, repr(shown)[:300])
def says(name, *words):
    for w in words: check(f'{name}: {w}', w in r[name][1], r[name][1])
_, h, b = seen['/claude'][0]; j = json.loads(b)
check('headers', h.get('anthropic-version') == '2026-10-21' and h.get('anthropic-beta') == 'server-side-fallback-2026-07-01' and h.get('content-type') == 'application/json' and h.get('user-agent') == 'Melange' and 'x-api-key' not in h, h)
check('the PDF whole', base64.b64decode(j['messages'][0]['content'][0]['source']['data']) == sheet and j['model'] == 'test-model')
says('claude', 'pages=3\n', 'text=MELANGE COMPONENT \u00b5\u03a9\n', 'error=\n', 'tokens=1000 200'); check('progress', int(r['claude'][1].split('news=')[1].split()[0]) >= 3, r['claude'][1])
posts = seen['/v1/chat/completions']; j = json.loads(posts[0][2]); t = j['messages'][0]['content']
says('chat', 'text=local\n', 'error=\n'); check('the model asked for', j['model'] == 'local-model' and '=== page 3 ===\nThird page: supply current 2 mA' in t and '=== page 2 ===\n\n' in t, t)
says('list', 'local-model', '"other"', 'error=\n'); says('nolist', 'does not know'); check('the list where it is', '/none/models' in seen); says('key', 'It wants a key'); check('asked once', len(seen['/key']) == 1); says('busy', 'text=third time', 'error=\n'); check('three times', len(seen['/busy']) == 3)
says('limit', 'monthly limit'); check('no waiting for minutes', r['limit'][2] < 8 and len(seen['/limit']) == 1, r['limit'][2])
says('away', 'does not follow'); check('never led away', '/stolen' not in seen); says('broken', 'broke off'); says('refused', 'declined'); says('bad', 'prompt is too long'); says('nobody', 'No server answers')
check('only this computer', r['far'][0] == 3, r['far']); says('scan', 'pages=2', 'no text in it'); says('no', 'is not a PDF')
time.sleep(0.5); check('stopped at once', gone.get('/silent') is True and int(r['silent'][1].split('joined=')[1].split()[0]) < 1000 and r['silent'][2] < 6, (gone, r['silent']))
says('kept', 'kept=yes', 'forgotten=yes', 'text=MELANGE'); check('the key sent', seen['/claude'][before][1].get('x-api-key') == KEY); says('keptaway', 'does not follow'); check('the key not led away', '/stolen' not in seen)
check('the key as chat servers want it', posts[-1][1].get('authorization') == 'Bearer ' + KEY and 'x-api-key' not in posts[-1][1])
listing = subprocess.run(['cmdkey', '/list'], capture_output=True, text=True).stdout; check('no key left behind', f'Melange:127.0.0.1:{port}' not in listing)
print(' '.join(f'{k} {v[2]:.1f}' for k, v in r.items()))
print(f'ask: {len(r)} cases, {bad} problems'); sys.exit(1 if bad else 0)
