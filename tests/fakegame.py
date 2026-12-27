"""python3 fakegame.py <output warhogs_.exe>: builds the stand-in with the header values of GOG's exe."""
import os, struct, subprocess, sys, tempfile
src = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fakegame.c')
def build(n):
    out = os.path.join(tempfile.mkdtemp(), 'g.exe')
    subprocess.check_call(['i686-w64-mingw32-gcc', '-s', '-DPADN=%d' % n, src, '-o', out, '-mwindows', '-Wl,--image-base,0x400000', '-Wl,--disable-dynamicbase'])
    d = bytearray(open(out, 'rb').read()); pe = struct.unpack_from('<I', d, 60)[0]
    return d, pe, struct.unpack_from('<I', d, pe + 0x50)[0]
d, pe, size = build(1000000)
d, pe, size = build(1000000 + 0x15E000 - size)
assert size == 0x15E000, hex(size)
struct.pack_into('<I', d, pe + 8, 0x3A069F75)
open(sys.argv[1], 'wb').write(d)
dll = os.path.join(tempfile.mkdtemp(), 'd.c')
open(dll, 'w').write('__attribute__((section(".text"))) const char pad[0xA000] = { 1 };\nchar data[0x1C00000];')
subprocess.check_call(['i686-w64-mingw32-gcc', '-s', '-shared', dll, '-o', os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '_d3d.dll')])
