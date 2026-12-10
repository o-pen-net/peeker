# Damages a pack on purpose (for tools/regress.sh: the door must refuse each kind):  breakpack.py <in> <out> <how>
# how: op (unknown step), clip (missing clip), noend (script without END), thing (bad thing slot), crc (broken checksum),
# sync / build / toygo (a step that is for visits only: numbers 32, 33, 34 in include/script.h)
import struct, sys, zlib
src, dst, how = sys.argv[1], sys.argv[2], sys.argv[3]; d = bytearray(open(src, 'rb').read()); n = struct.unpack_from('<H', d, 6)[0]
ents = {struct.unpack_from('<22s', d, 32 + 32 * i)[0].rstrip(b'\0').decode(): struct.unpack_from('<22sBBII', d, 32 + 32 * i) for i in range(n)}
_, _, _, off, ln = ents['SC_0']
if how == 'op': d[off] = 99                                           # an unknown step
if how in ('sync', 'build', 'toygo'): d[off] = {'sync': 32, 'build': 33, 'toygo': 34}[how]
if how == 'clip': struct.pack_into('<h', d, off + 10 * 4 + 2, 300)   # step 5 (CLIP) with a clip that does not exist
if how == 'noend': d[off + ln - 10] = 6                               # the END becomes a WAIT: the script runs off its end
if how == 'thing': struct.pack_into('<h', d, off + 10 * 5 + 2, 9)    # THING into slot 9 of 3
if how != 'crc': struct.pack_into('<I', d, 12, zlib.crc32(bytes(d[32:])) & 0xFFFFFFFF)
else: d[-5] ^= 0xFF                                                   # damaged in transit: the checksum no longer matches
open(dst, 'wb').write(d)
