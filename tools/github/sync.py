"""sync.py <repository clone>: copies the tracked sources into the public clone. Internal notes and discarded files stay out.
Prints what must be looked at: secrets, personal paths, large files and files of the game."""
import re, shutil, subprocess, sys
from pathlib import Path
src, out = Path(__file__).resolve().parents[2], Path(sys.argv[1])
ls = lambda d: subprocess.run(['git', '-c', 'core.quotepath=off', 'ls-files'], cwd=d, capture_output=True, encoding='utf8').stdout.splitlines()
private = re.compile(r'^(_to_delete/|docs/(?!BUILDING\.md|history/)|reports/|research_notes/|README|index\.html|boats\.png|AGENTS|CLAUDE|COMO-CONTINUAR|PLANO-)|HANDOFF|RETOMADA')
public = set(ls(out)); mine = {f for f in ls(src) if not private.search(f)}
gone = [f for f in public if f.startswith(('app/', 'native/', 'tools/', 'translations/', 'ui/')) and f not in mine and not (src / f).exists()]
new = changed = 0
for f in sorted(mine):
    a, b = src / f, out / f
    if not a.is_file(): continue
    if not b.exists(): new += 1
    elif a.read_bytes() != b.read_bytes(): changed += 1
    else: continue
    b.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(a, b)
for f in gone: (out / f).unlink(missing_ok=True); print('removed', f)
print('new', new, 'changed', changed)
for f in sorted(mine | {str(p.relative_to(out)).replace('\\', '/') for d in ('docs', 'assets', 'pt-br', 'es') for p in (out / d).rglob('*') if p.is_file()}):
    p = out / f
    if not p.is_file(): continue
    if p.stat().st_size > 5 << 20 or re.search(r'\.(xex|xexp|apf|fsb|dat|xzp|exe|dll|so|zip|bin|mdmp|dmp)$', f): print('LOOK', p.stat().st_size, f)
    t = p.read_bytes()
    if b'\0' in t[:4000]: continue
    for k, x in (('email', rb'[\w.+-]+@(gmail|hotmail|outlook)\.com'), ('token', rb'(ghp_|github_pat_|sk-ant|AKIA|BEGIN [A-Z ]*PRIVATE KEY|x-apikey["\': ]+[0-9a-f]{64})'), ('path', rb'[A-Z]:[\\/]+Users[\\/]+\w+')):
        if re.search(x, t): print(k, f)
