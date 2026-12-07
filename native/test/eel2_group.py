#!/usr/bin/env python3
# NULL JSFX - regroup C++ arithmetic the way EEL2 groups it (Bible B32).
# EEL2 (eel2.y) binds, low to high: +  -  *  /  %, each left-associative, so a * b / c is
# a * (b / c) and a + b - c is a + (b - c); a native port written in C order differs in the
# last bit. This adds the brackets that make a C++ line compute what the same text computes
# in EEL2, keeping the rest of the line as it is.
#
# usage: python3 native/test/eel2_group.py [--write] FILE...
#   prints each line it would change; --write changes the files.
#
# Only right where the C++ line is a copy of the JSFX text. Before keeping a change:
#   - native/test/eel2_hazards.py on the JSFX: groups the JSFX wrote in C order on purpose,
#     such as "(a * b) / c"; the C++ copy of those lines must not be regrouped;
#   - native/test/int_div.py on the header: a new "(i / n)" of two integers divides as integers
#     (write "(double(i) / n)");
#   - native/test/exact.sh --exact-params: the plugin must not get further from its JSFX.
import re, sys

NUM = r'(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?[fFlLuU]*'
TOK = re.compile(r'\s*(' + NUM + r'|[A-Za-z_]\w*|::|->|\+\+|--|\+=|-=|\*=|/=|%=|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%()\[\]{}<>=!?:;,.&|^~])')
LEVEL = {'+': 0, '-': 1, '*': 2, '/': 3, '%': 4}
CPP = {'+': 1, '-': 1, '*': 2, '/': 2, '%': 2}

class Fail(Exception):
    pass

def tokenize(s):
    out, i = [], 0
    while i < len(s):
        m = TOK.match(s, i)
        if not m:
            if s[i:].strip() == '':
                break
            raise Fail('tok')
        ws = s[i:m.start(1)]
        out.append((ws, m.group(1)))
        i = m.end()
    return out

def is_ident(t):
    return re.match(r'[A-Za-z_]\w*$', t) is not None

def is_num(t):
    return re.match(NUM + '$', t) is not None

KEYWORDS = {'return', 'const', 'double', 'float', 'int', 'auto', 'if', 'else', 'for', 'while', 'case', 'static', 'constexpr', 'inline', 'void', 'bool', 'uint32_t', 'int32_t', 'size_t', 'unsigned', 'long', 'new', 'delete', 'sizeof', 'template', 'typename'}

class P:
    def __init__(self, toks):
        self.t, self.i = toks, 0
    def peek(self, k=0):
        j = self.i + k
        return self.t[j][1] if j < len(self.t) else None
    def ws(self):
        return self.t[self.i][0]
    def take(self):
        x = self.t[self.i][1]; self.i += 1; return x
    def takew(self):
        x = self.t[self.i][0] + self.t[self.i][1]; self.i += 1; return x

def group(p, close):
    # p at token after an opening bracket: returns transformed inner text until matching close
    inner = []
    depth = 0
    while True:
        t = p.peek()
        if t is None:
            raise Fail('unbalanced')
        if t in '([{':
            depth += 1
        elif t in ')]}':
            if depth == 0:
                break
            depth -= 1
        inner.append(p.t[p.i]); p.i += 1
    closing = p.takew()
    return expr_text(inner), closing

def atom(p):
    """parse a primary with prefixes/postfixes; returns its text or None if not an operand"""
    pre = ''
    t = p.peek()
    while t in ('-', '+', '!', '~'):
        pre += p.takew() if pre else p.take(); t = p.peek()
    if t is None:
        raise Fail('eol')
    first = pre == ''
    tk = (lambda: p.take()) if first else (lambda: p.takew())
    if t == '(':
        o = tk(); g, c = group(p, ')'); body = o + g + c
    elif is_num(t):
        body = tk()
    elif is_ident(t) and t not in KEYWORDS:
        body = tk()
        while True:
            n = p.peek()
            if n in ('::', '.', '->') and p.peek(1) and is_ident(p.peek(1)):
                body += p.takew() + p.takew()
            elif n == '(':
                o = p.takew(); g, c = group(p, ')'); body += o + g + c
            elif n == '[':
                o = p.takew(); g, c = group(p, ']'); body += o + g + c
            elif n == '<' and body in ('static_cast', 'std::numeric_limits', 'reinterpret_cast'):
                raise Fail('template')
            else:
                break
    else:
        if pre:
            raise Fail('prefix')
        return None
    while p.peek() in ('++', '--'):
        body += p.takew()
    return pre + body

class Op(str):
    # an operator that remembers the whitespace around it, so a rewritten run keeps its line breaks
    pre = ' '
    post = ' '

def build(items):
    # items: [atom, op, atom, op, atom...]; EEL2 precedence climbing (all left-assoc)
    pos = [0]
    def parse(level):
        if level > 4:
            a = items[pos[0]]; pos[0] += 1; return a
        left = parse(level + 1)
        while pos[0] < len(items) and LEVEL[items[pos[0]]] == level:
            op = items[pos[0]]; pos[0] += 1
            right = parse(level + 1)
            left = (op, left, right)
        return left
    return parse(0)

def show(n, parent=None, side=None):
    if isinstance(n, str):
        return n
    op, l, r = n
    s = show(l, op, 'L') + getattr(op, 'pre', ' ') + op + getattr(op, 'post', ' ') + show(r, op, 'R')
    if parent is None:
        return s
    need = CPP[op] < CPP[parent] or (side == 'R' and CPP[op] <= CPP[parent])
    return '(' + s + ')' if need else s

def cpp_tree(items):
    # the C++ reading, to compare
    pos = [0]
    def parse(lv):
        if lv > 2:
            a = items[pos[0]]; pos[0] += 1; return a
        left = parse(lv + 1)
        while pos[0] < len(items) and CPP[items[pos[0]]] == lv:
            op = items[pos[0]]; pos[0] += 1
            left = (op, left, parse(lv + 1))
        return left
    return parse(1)

def expr_text(toks):
    p = P(toks)
    out = []
    while p.peek() is not None:
        lead = p.ws()
        save0 = p.i
        a = atom(p)
        if a is None:
            p.i = save0
            out.append(p.takew()); continue
        items = [a]; raw = lead + a
        while p.peek() in LEVEL and p.peek(1) is not None:
            save = p.i
            opw = p.takew(); op = Op(opw.strip())
            bw = p.ws()
            op.pre, op.post = opw[:len(opw) - len(opw.lstrip())] or ' ', bw or ' '
            b = atom(p)
            if b is None:
                p.i = save; break
            items += [op, b]; raw += opw + bw + b
        if len(items) > 1:
            e, c = build(items), cpp_tree(items)
            if e != c:
                out.append(lead + show(e)); CHANGED[0] = True
            else:
                out.append(raw)
        else:
            out.append(raw)
    return ''.join(out)

CHANGED = [False]

def fix_line(code):
    """rewrite only the arithmetic runs that change; keep the rest of the text"""
    # work run by run on the original text to keep formatting: find maximal operand/op spans
    toks = tokenize(code)
    CHANGED[0] = False
    new = expr_text(toks)
    if not CHANGED[0]:
        return None
    return new

def continued(code):
    c = code.rstrip()
    return re.search(r'(?<![+\-])[-+*/]$', c) is not None

def starts_op(code):
    return re.match(r'\s*[-+*/](?![-+=/*])', code) is not None

def main():
    write = '--write' in sys.argv
    for f in [a for a in sys.argv[1:] if a != '--write']:
        lines = open(f).read().split('\n')
        changed = False
        i = 0
        while i < len(lines):
            l = lines[i]
            st = l.strip()
            if not st or st.startswith(('#', '//', '*', '/*')):
                i += 1
                continue
            # a statement over several lines: join it while a line ends with an operator or the
            # next one starts with one, and rewrite it as one piece (the line breaks stay)
            j = i
            while j + 1 < len(lines) and (continued(lines[j].split('//')[0]) or starts_op(lines[j + 1])):
                j += 1
            block = lines[i:j + 1]
            if any('//' in b or '"' in b or "'" in b for b in block[:-1]) or ('"' in block[-1] or "'" in block[-1]):
                i = j + 1
                continue
            last_code, sep, com = block[-1].partition('//')
            code = '\n'.join(block[:-1] + [last_code])
            try:
                n = fix_line(code)
            except Fail:
                n = None
            if n is not None:
                new = (n + code[len(code.rstrip()):] + (sep + com if sep else '')).split('\n')
                if len(new) == len(block):
                    print(f'{f}:{i+1}:\n  - ' + '\n    '.join(b.strip() for b in block) + '\n  + ' + '\n    '.join(b.strip() for b in new))
                    lines[i:j + 1] = new
                    changed = True
            i = j + 1
        if write and changed:
            open(f, 'w').write('\n'.join(lines))

main()
