# The weekly pack's lists (reaper-weekly workflow): plugins.tsv (name, category, beta 0/1 from tools/site_content.json),
# changed.txt (plugins whose plain JSFX, GFX or native files changed in the last N days of git history) and the
# harness's beta.txt (summarize.py: the count, then the names). Shared includes are not followed: a plugin they reach
# is measured in its turn of the rotation.
# python3 -I pack_lists.py <repo root> <pack dir> [--days 8]
import json, os, re, subprocess, sys

root, out = sys.argv[1], sys.argv[2]
days = int(sys.argv[sys.argv.index('--days') + 1]) if '--days' in sys.argv else 8
fx = os.path.join(root, 'DATA', 'Effects', 'null_jsfx')
names = sorted(f[:-5] for f in os.listdir(fx) if re.fullmatch(r'[a-z0-9_]+\.jsfx', f))
site = json.load(open(os.path.join(root, 'tools', 'site_content.json'), encoding='utf-8'))
beta = sorted(n for n in names if isinstance(site.get(n), dict) and site[n].get('beta'))

def category(n):
    for line in open(os.path.join(fx, n + '.jsfx'), encoding='utf-8', errors='replace'):
        if line.startswith('//category:'): return line.split(':', 1)[1].strip()
    return ''

os.makedirs(out, exist_ok=True)
with open(os.path.join(out, 'plugins.tsv'), 'w', encoding='utf-8') as f:
    for n in names: f.write(f"{n}\t{category(n)}\t{1 if n in beta else 0}\n")
# the diff since the last commit before the window, without the version footer (a version bump touches every file)
base = subprocess.run(['git', '-C', root, 'rev-list', '-1', f'--before={days} days ago', 'HEAD'], capture_output=True, text=True).stdout.strip()
diff = subprocess.run(['git', '-C', root, 'diff', '--unified=0', base or '4b825dc642cb6eb9a060e54bf8d69288fbee4904', 'HEAD', '--',
                       'DATA/Effects/null_jsfx', 'native/plugins'], capture_output=True, text=True, check=True).stdout
changed, cur = set(), None
for line in diff.splitlines():
    if line.startswith('+++ ') or line.startswith('--- '):
        if line.startswith('+++ '):
            p = line[6:] if line.startswith('+++ b/') else ''
            m = re.fullmatch(r'DATA/Effects/null_jsfx/(?:gfx/)?([a-z0-9_]+?)(?:_gfx)?\.jsfx', p) or re.match(r'native/plugins/([a-z0-9_]+)/', p)
            cur = m.group(1) if m and m.group(1) in names else None
        continue
    if cur and line[:1] in '+-' and not re.search(r'NULL JSFX v\d', line): changed.add(cur)
open(os.path.join(out, 'changed.txt'), 'w', encoding='utf-8').write(''.join(n + '\n' for n in sorted(changed)))
h = os.path.join(out, 'harness')
if os.path.isdir(h):
    open(os.path.join(h, 'beta.txt'), 'w', encoding='utf-8').write(f"{len(beta)}\n{' '.join(beta)}\n")
print(f'{len(names)} plugins, {len(changed)} changed in {days} days, {len(beta)} beta')
