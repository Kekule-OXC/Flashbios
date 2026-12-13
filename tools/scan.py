import sys, os, re, zlib, ast

roots, out = sys.argv[1:-1], sys.argv[-1]
STR = re.compile(rb'"(?:[^"\\]|\\.)*"', re.S)
ESC = re.compile(rb'\\(x[0-9a-fA-F]{1,2}|[0-7]{1,3}|.)', re.S)
SIMPLE = {b'n': b'\n', b'r': b'\r', b't': b'\t', b'0': b'\0', b'\\': b'\\', b'"': b'"', b"'": b"'"}

def c_unescape(s):
    # C allows 1-digit \x escapes (e.g. "\xd"), which Python's decoder rejects
    def rep(m):
        e = m.group(1)
        if e[:1] == b'x':
            return bytes([int(e[1:], 16)])
        if e[:1].isdigit() and e[:1] in b'01234567':
            return bytes([int(e, 8) & 0xff])
        return SIMPLE.get(e, e)
    return ESC.sub(rep, s)

for r in roots:
    for dp, dn, fn in os.walk(r):
        if '.git' in dp:
            continue
        for f in fn:
            p = os.path.join(dp, f)
            d = open(p, 'rb').read()
            # C string-literal resources (e.g. x3logo.png.h): decode and pull embedded images
            if f.endswith('.h') and b'\\x' in d[:4096]:
                body = b''.join(c_unescape(m[1:-1]) for m in STR.findall(d))
                for k, ext in ((b'\x89PNG', 'png'), (b'GIF8', 'gif')):
                    i = body.find(k)
                    if i >= 0:
                        o = f'{out}/{r}__{f}.{ext}'
                        open(o, 'wb').write(body[i:])
                        print('extracted', o, len(body) - i)
                d = d + body
            if f == 'image.bin':
                g = d.find(b'\x1f\x8b\x08')
                d = d + zlib.decompressobj(31).decompress(d[g:])
            if re.search(rb'r3dux|redux', d, re.I):
                print('HIT', p)
