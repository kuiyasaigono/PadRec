# SPDX-License-Identifier: GPL-3.0-or-later
"""Host checks for linear GX2 pixels. Run with Python 3.9+ and a host C compiler.
Builds a temporary native wrapper around the same header as the PPC plugin.
No GX2 calls, live device, media file or game data are needed.
"""
import ctypes as ct
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile


SCRIPT = Path(__file__).resolve()
ROOT = SCRIPT.parent.parent
WRAPPER = """
#include <stdint.h>
#include "pixels.h"
unsigned test_size(unsigned fmt) { return pixel_bytes(fmt); }
void test_unpack(unsigned fmt, const unsigned char *src, unsigned char *dst) {
    unpack(fmt, src, dst);
}
"""

# Numeric channel masks in a little-endian texel, independent of host order.
MASKS = {
    0x08: (2, 0x001f, 0x07e0, 0xf800),
    0x0a: (2, 0x001f, 0x03e0, 0x7c00),
    0x0b: (2, 0x000f, 0x00f0, 0x0f00),
    0x0c: (2, 0xf800, 0x07c0, 0x003e),
    0x19: (4, 0x000003ff, 0x000ffc00, 0x3ff00000),
    0x1a: (4, 0x000000ff, 0x0000ff00, 0x00ff0000),
    0x1b: (4, 0xffc00000, 0x003ff000, 0x00000ffc),
    0x1f: (8, 0xffff, 0xffff0000, 0xffff00000000),
}
MASKS.update({0x11a: MASKS[0x1a], 0x419: MASKS[0x19], 0x41a: MASKS[0x1a]})


def level(value):
    return 0 if math.isnan(value) else round(min(max(value, 0), 1) * 255)


def vectors():
    rng = random.Random(8008)
    for fmt, (size, r, g, b) in MASKS.items():
        full = (1 << (size * 8)) - 1
        alpha = full ^ (r | g | b)
        for value in (0, r, g, b, r | g | b, full, alpha, alpha | r, alpha | g, alpha | b):
            yield fmt, value.to_bytes(size, 'little'), tuple(255 if value & m else 0 for m in (r,g,b)), 0
        # Exhaust all 16-bit words. Sample 32/64-bit words deterministically.
        values = range(65536) if size == 2 else (rng.getrandbits(size * 8) for _ in range(4096))
        for value in values:
            expected = tuple(round((value & m) * 255 / m) for m in (r,g,b))
            yield fmt, value.to_bytes(size, 'little'), expected, 1

    # R11G11B10 unsigned floats have binary16's exponent but shorter mantissas.
    # Shift into a binary16 field and let Python decode it, including NaNs.
    for i in range(2048):
        code = (i, (i * 67 + 19) % 2048, (i * 13 + 1) % 1024)
        src = struct.pack('<I', code[0] | (code[1] << 11) | (code[2] << 22))
        halves = struct.pack('<3H', code[0] << 4, code[1] << 4, code[2] << 5)
        yield 0x816, src, tuple(map(level, struct.unpack('<3e', halves))), 1

    # Each channel visits every finite, negative, subnormal and special value.
    for i in range(65536):
        src = struct.pack('<4H', i, (i * 29 + 7) & 65535, (i * 173 + 83) & 65535, 65535-i)
        yield 0x820, src, tuple(map(level, struct.unpack_from('<3e', src))), 1


def check(dll):
    dll.test_size.argtypes = [ct.c_uint]
    dll.test_size.restype = ct.c_uint
    dll.test_unpack.argtypes = [ct.c_uint, ct.c_void_p, ct.c_void_p]
    dll.test_unpack.restype = None
    sizes = {fmt: v[0] for fmt, v in MASKS.items()}
    sizes.update({0x816: 4, 0x820: 8})
    for fmt, size in sizes.items():
        assert dll.test_size(fmt) == size, (hex(fmt), dll.test_size(fmt), size)
    for fmt in (0, 0x31, 0x81, 0x3e7, 0x431, 0x811, 0xffffffff):
        assert not dll.test_size(fmt), hex(fmt)

    # Deliberate unaligned starts. Guard both ends and vary surrounding bytes.
    guard = bytes(range(13))
    src, dst = ct.create_string_buffer(34), ct.create_string_buffer(30)
    src_at, dst_at = ct.addressof(src) + len(guard), ct.addressof(dst) + len(guard)
    for count, (fmt, data, expected, tolerance) in enumerate(vectors(), 1):
        assert len(data) == sizes[fmt]
        sentinel = bytes([count & 255])
        original = guard + data + sentinel * (8-len(data)) + guard
        src.raw, dst.raw = original, guard + sentinel * 4 + guard
        dll.test_unpack(fmt, src_at, dst_at)
        assert src.raw == original, ('input changed', hex(fmt), data.hex())
        out = dst.raw
        assert out[:13] == guard == out[17:], ('output overrun', hex(fmt), data.hex())
        actual = out[13:16]  # The JPEG encoder ignores alpha.
        assert all(abs(x-y) <= tolerance for x,y in zip(actual, expected)), (
            hex(fmt), data.hex(), tuple(actual), expected)
    print('Pixels:', len(sizes), 'formats,', count, 'RGB vectors, byte guards and unknown formats OK')


def main():
    if not __debug__:
        raise RuntimeError('Run with assertions enabled')
    if len(sys.argv) == 3 and sys.argv[1] == '--check':
        check(ct.CDLL(sys.argv[2]))
        return
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / 'wrap.c').write_text(WRAPPER, encoding='ascii')
        cc = [os.environ.get('CLANG', 'clang' if os.name == 'nt' else 'cc')]
        if os.name == 'nt':
            cc += ['--target=x86_64-w64-windows-gnu']
        else:
            cc += ['-fPIC']
        module = root / ('pixels.dll' if os.name == 'nt' else 'pixels.so')
        subprocess.run(cc + ['-O2', '-shared', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                            '-I', str(ROOT), 'wrap.c', '-o', str(module)], cwd=tmp, check=True)
        # Windows can remove this DLL as soon as the test process exits.
        subprocess.run([sys.executable, str(SCRIPT), '--check', str(module)], cwd=tmp, check=True)


if __name__ == '__main__':
    main()
