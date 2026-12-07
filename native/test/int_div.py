#!/usr/bin/env python3
# NULL JSFX - the lines of each C++ header that divide two integers ('/' or '%'), from clang's AST,
# to check the brackets native/test/eel2_group.py adds (an integer division where EEL2 divides doubles).
# usage: python3 native/test/int_div.py HEADER...   (needs clang++ and the DPF copy of native/test/exact.sh)
import re, subprocess, sys, os, tempfile

root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
dpf = root + '/test/.exact/dpfx/distrho'
LOC = re.compile(r'(<invalid sloc>|(?:(/[^:<>,\s]+):(\d+):(\d+))|line:(\d+):(\d+)|col:(\d+))')
INT = ("'int'", "'unsigned int'", "'long'", "'unsigned long'", "'size_t'", "'uint32_t'", "'int32_t'", "'long long'")

for h in sys.argv[1:]:
    h = os.path.abspath(h)
    with tempfile.NamedTemporaryFile('w', suffix='.cpp', delete=False) as t:
        t.write('#include <cmath>\n#include <cstdint>\n#include <cstring>\n#include <algorithm>\n#include <vector>\n#include "%s"\n' % h)
    r = subprocess.run(['clang++', '-std=gnu++17', '-fsyntax-only', '-Xclang', '-ast-dump', '-fno-color-diagnostics',
                        '-I' + os.path.dirname(h), '-I' + root + '/common', '-I' + dpf, '-I' + root + '/build/generated',
                        '-DNULL_JSFX_VERSION_MAJOR=4', '-DNULL_JSFX_VERSION_MINOR=2', '-DNULL_JSFX_VERSION_PATCH=2', t.name],
                       capture_output=True, text=True)
    os.unlink(t.name)
    if r.returncode != 0:
        print(f'{h}: ERROR {r.stderr.strip().splitlines()[:1]}')
        continue
    f, ln = None, None
    hits = set()
    for line in r.stdout.splitlines():
        first = None
        for m in LOC.finditer(line):
            if m.group(2):
                f, ln = m.group(2), int(m.group(3))
            elif m.group(5):
                ln = int(m.group(5))
            if first is None:
                first = (f, ln)
        if ('BinaryOperator' in line or 'CompoundAssignOperator' in line) and re.search(r"'(/|%|/=|%=)'", line) and any(x in line for x in INT) and first:
            if first[0] and os.path.abspath(first[0]) == h:
                hits.add(first[1])
    print(os.path.relpath(h, root + '/..') + ': ' + ' '.join(map(str, sorted(hits))))
