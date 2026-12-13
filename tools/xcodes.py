import sys, struct, zlib, hashlib, re

OPS = {0x02: 'peek', 0x03: 'poke', 0x04: 'pci_write', 0x05: 'pci_read',
       0x06: 'and_or', 0x07: 'use_result', 0x08: 'if_goto', 0x09: 'goto',
       0x10: 'and_or_acc', 0x11: 'outb', 0x12: 'inb', 0xee: 'END'}


def xcodes(rom):
    out, pos = [], 0x80
    while pos + 9 <= len(rom):
        op, a, b = struct.unpack_from('<BII', rom, pos)
        out.append((pos, op, a, b))
        pos += 9
        if op == 0xee:
            break
    return out


def info(name, path):
    rom = open(path, 'rb').read()
    xc = xcodes(rom)
    ops = {}
    for _, op, _, _ in xc:
        ops[OPS.get(op, hex(op))] = ops.get(OPS.get(op, hex(op)), 0) + 1
    # SMBus writes (io_write to 0xC000 block) = video encoder / SMC traffic
    smb = sum(1 for _, op, a, _ in xc if op == 0x11 and 0xc000 <= a <= 0xc00f)
    # writes to address 0 = the "jmp" poked into RAM for the overflow trick
    poke0 = [(hex(a), hex(b)) for _, op, a, b in xc if op == 0x03 and a < 0x10]
    g = rom.find(b'\x1f\x8b\x08')
    img = zlib.decompressobj(31).decompress(rom[g:]) if g >= 0 else b''
    ver = sorted(set(m.group(0).decode() for m in re.finditer(rb'FlashBIOS [0-9][^\0\n]*', img)))
    top = rom[0x3ffd0:0x3ffd7]
    jmp = 'jmp far %04x:%08x' % (struct.unpack_from('<H', top, 5)[0], struct.unpack_from('<I', top, 1)[0]) if top[0] == 0xea else top.hex()
    print(f'== {name}  md5 {hashlib.md5(rom).hexdigest()[:8]}  size {len(rom)}')
    print(f'   x-codes: {len(xc)} ops, END at {hex(xc[-1][0])}, smbus writes {smb}, pokes<0x10 {poke0}')
    print(f'   ops: {ops}')
    print(f'   header[0:8]: {rom[0:8].hex()}  top: {jmp}  gzip at {hex(g)}  inflated {len(img)}  version {ver}')
    return rom, xc, img


roms = {}
for arg in sys.argv[1:]:
    name, path = arg.split('=', 1)
    roms[name] = info(name, path)

names = list(roms)
print()
for i in range(len(names)):
    for j in range(i + 1, len(names)):
        a, b = roms[names[i]], roms[names[j]]
        same_x = a[0][0x80:0xed0] == b[0][0x80:0xed0]
        same_2bl = a[0][0xed0:0x3000] == b[0][0xed0:0x3000]
        same_img = a[2] == b[2]
        diff = sum(1 for x, y in zip(a[0], b[0]) if x != y)
        print(f'{names[i]:>8} vs {names[j]:<8} xcodes {"same" if same_x else "DIFF"}  2BL area {"same" if same_2bl else "DIFF"}  main image {"same" if same_img else "DIFF"}  bytes differing {diff}')
