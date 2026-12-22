# Rejects code that has no business in a circuit simulator.  Read-only.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parent.parent
bad = re.compile(r'\b(system|_w?popen|CreateProcess\w*|ShellExecute\w*|WinExec|DeleteFile\w*|RemoveDirectory\w*|MoveFile\w*|remove_all|filesystem::remove|unlink|_unlink|'
                 r'Reg(Set|Create|Delete)\w*|socket|WSAStartup|WinHttp\w*|Internet\w+|URLDownload\w*|LoadLibrary\w*|GetProcAddress|VirtualAlloc\w*|VirtualProtect\w*|WriteProcessMemory|'
                 r'CreateRemoteThread|SetWindowsHook\w*|SHFileOperation\w*|AdjustTokenPrivileges|__asm)\b')
n = 0
for f in sorted((root / 'src').rglob('*')):
    if f.suffix not in ('.cpp', '.h', '.rc', '.manifest'): 
        if f.is_file() and f.name != 'app.ico': print(f'{f}: unexpected file type'); n += 1
        continue
    text = f.read_text(encoding='utf-8', errors='replace')
    if len(text.encode()) > 18000: print(f'{f.relative_to(root)}: {len(text.encode())} bytes, the limit is 18000: split it'); n += 1
    for i, line in enumerate(text.splitlines(), 1):
        code = re.sub(r'"(?:[^"\\]|\\.)*"', '""', line).split('//')[0]      # text in quotes is harmless
        if f.name in ('window_update.cpp', 'window_ai.cpp', 'window_net.h'): code = re.sub(r'\bWinHttp\w*\b|#include <winhttp\.h>', '', code)   # the network: updates, and an AI service when asked
        if f.name == 'window_update.cpp': code = code.replace('ShellExecuteW', '')   # starting the installer
        if bad.search(code) or re.search(r'#\s*(include\s*<(winsock2?|wininet|winhttp|urlmon|process)\.h>|pragma\s+comment)', code):
            print(f'{f.relative_to(root)}:{i}: not allowed here: {line.strip()[:120]}'); n += 1
sys.exit(1 if n else 0)
