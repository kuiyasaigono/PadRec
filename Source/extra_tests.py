# SPDX-License-Identifier: GPL-3.0-or-later
"""PadRec standalone codec and buffer regression tests. Python 3.9+, Pillow,
Windows x64 Clang or Linux cc (CLANG overrides the default). No media files or playback.
Uses a child process so the temporary DLL can be removed on Windows.
"""
from pathlib import Path
import ctypes as ct
import io
import os
import random
import struct
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parent
SEED = 1234506
GUARD = bytes(range(64))
MAX_JPEG = 320 * 1024
PROFILES = (
    ('', 854, 480, [5, 3, 3, 5], [4, 4, 6, 11]),
    ('_lite', 512, 288, [8, 6, 5, 8], [9, 9, 12, 24]),
)
NFRAMES = 6000
PCM = 4800 * 4
U, P = ct.c_uint, ct.c_void_p


class Guarded:
    def __init__(self, n, payload=None):
        if payload is None:
            payload = b'\x9d' * n
        assert len(payload) == n
        self.size = n
        data = GUARD + payload + GUARD
        self.buf = ct.create_string_buffer(data, len(data))
        self.ptr = ct.addressof(self.buf) + len(GUARD)

    def read(self, n=None, offset=0):
        if n is None:
            n = self.size - offset
        assert 0 <= offset <= self.size and 0 <= n <= self.size - offset
        return ct.string_at(self.ptr + offset, n)

    def check(self):
        assert self.buf[:len(GUARD)] == GUARD
        assert self.buf[-len(GUARD):] == GUARD


class Avi(ct.Structure):
    _fields_ = ([(k, U) for k in ('frames', 'media', 'peak', 'have_audio', 'sound')]
                + [('idx', P), ('width', U), ('height', U)])


def interface(dll):
    for name, result, args in (
            ('encode_jpeg', U, [P, P, U]),
            ('encode_jpeg_lite', U, [P, P, U]),
            ('audio_begin', None, []), ('audio_end', None, []),
            ('audio_push', None, [P, U, U]), ('audio_take', U, [P, U]),
            ('avi_begin', None, [P, P, U]), ('avi_begin_lite', None, [P, P, U]),
            ('avi_header', None, [P, P]),
            ('avi_pair', U, [P, P, U, ct.c_int])):
        fn = getattr(dll, name)
        fn.restype, fn.argtypes = result, args


def jpeg(dll):
    for suffix, w, h, yq, cq in PROFILES:
        test_jpeg(getattr(dll, 'encode_jpeg'+suffix), w, h, yq, cq)


def test_jpeg(encode, w, h, yq, cq):
    rng = random.Random(SEED)
    pixels = w*h
    colors = [(0, 0, 0), (255, 255, 255), (255, 0, 0), (0, 255, 0), (0, 0, 255)]
    red, blue = (240, 24, 24), (24, 24, 240)
    def patterns():
        for rgb in colors:
            yield 'solid', bytes((*rgb, 255)) * pixels
        yield 'bars', bytes([0, 0, 0, 0, 255, 255, 255, 0]) * (pixels // 2)
        # Last column and bottom row touch the physical end of the source.
        black, white = bytes(4), bytes([255])*4
        yield 'edge', (black*(w-1) + white)*(h-1) + white*w
        # Adjacent single-row red/blue strokes. Measure at the center of each
        # stroke so horizontal chroma interpolation doesn't bias the result.
        def stroke(rgb):
            cell = black*2 + bytes((*rgb, 255))*12 + black*2
            return (cell*((w+15)//16))[:w*4]
        band = black*(w*2) + stroke(red) + stroke(blue) + black*(w*4)
        yield 'strokes', band*(h//8)
        # Extreme binary noise also overflows the first retry for the native
        # profile, exercising the second fallback without changing geometry.
        yield 'binary', rng.randbytes(4*pixels).translate(bytes(128)+b'\xff'*128)
        for _ in range(23):
            yield 'noise', rng.randbytes(4*pixels)

    def decode(raw, fallback=None):
        assert raw.startswith(b'\xff\xd8') and raw.endswith(b'\xff\xd9')
        with Image.open(io.BytesIO(raw)) as im:
            im.load()
            assert im.size == (w, h) and im.mode == 'RGB'
            # Baseline SOF0, 8-bit components, true dimensions, Y 2x1, C 1x1.
            sof = b'\xff\xc0' + struct.pack('>HBHHB', 17, 8, h, w, 3)
            assert sof + bytes.fromhex('012100021101031101') in raw[:600]
            y, c = im.quantization[0], im.quantization[1]
            if fallback is not None:
                assert (y[0], c[0]) == fallback
            else:
                assert y[:4] == yq and c[:4] == cq
            return im.copy()

    sizes = []
    checks = retries = 0
    for i, (kind, data) in enumerate(patterns()):
        assert len(data) == 4*pixels
        src = Guarded(len(data), data)
        # Obtain the default quality output independently of the production
        # buffer limit. Only the exact production capacity can trigger retries.
        full = Guarded(1024*1024)
        n = encode(src.ptr, full.ptr, full.size)
        assert 610 <= n <= full.size
        raw = full.read(n)
        im = decode(raw)
        if kind == 'solid':
            for xy in [(0, 0), (w//2, h//2), (w-1, 0), (w-1, h-1)]:
                assert all(abs(a-b)<=4 for a,b in zip(im.getpixel(xy), colors[i]))
        elif kind == 'edge':
            for y in (0, h//2, h-2):
                assert min(im.getpixel((w-1, y))) > 220
                assert max(im.getpixel((w-2, y))) < 35
                assert max(im.getpixel((0, y))) < 35
            assert min(im.getpixel((0, h-1))) > 220
            assert min(im.getpixel((w-1, h-1))) > 220
            # A change immediately after the input must not affect the final
            # MCU, even for the 854-pixel width that ends partway through it.
            alt = Guarded(len(data)+64, data + bytes([255])*64)
            assert encode(alt.ptr, full.ptr, full.size)==n and full.read(n)==raw
            alt.check()
        elif kind == 'strokes':
            errors = []
            for y in range(2, h, 8):
                for x in range(8, w-7, 16):
                    for dy, rgb in enumerate((red, blue)):
                        got = im.getpixel((x, y+dy))
                        errors.extend(abs(a-b) for a,b in zip(got, rgb))
            assert max(errors)<50, max(errors)
            print(f'{w}x{h} one-row red/blue stroke centers: '
                  f'mean absolute error {sum(errors)/len(errors):.2f}/255 per channel')
        for capacity in (0, 609, 610, n-1, n, n+1, MAX_JPEG):
            checks += 1
            out = Guarded(capacity)
            result = encode(src.ptr, out.ptr, capacity)
            if capacity == MAX_JPEG and n > capacity:
                assert 610 <= result <= capacity
                assert kind in ('binary', 'noise')
                decode(out.read(result), (27, 28) if kind=='binary' else (13, 14))
                retries += 1
            else:
                assert result == (n if capacity >= n else 0)
                if result:
                    assert out.read(n) == raw
            if capacity == MAX_JPEG:
                sizes.append(result)
            out.check()
        src.check()
        full.check()
        assert src.read() == data
    assert encode(None, full.ptr, MAX_JPEG) == 0
    assert encode(src.ptr, None, MAX_JPEG) == 0
    assert retries == (24 if w==854 else 0)
    print(f'JPEG {w}x{h}: {len(sizes)} RGBX patterns decoded, {checks} capacity checks, '
          f'{retries} fallback frames, encoded range {min(sizes)}..{max(sizes)}')


def pcm(dll):
    rng = random.Random(SEED)
    # Integer sentinels only. Each dummy packet has two known channel values.
    expected = bytearray()
    def push(t, source=1, size=576, include=True):
        raw = struct.pack('<hh', t, -1-t) * 144
        src = Guarded(max(576, size), raw + b'\x36' * max(0, size - 576))
        dll.audio_push(src.ptr, size, source)
        src.check()
        if include:
            expected.extend(raw)
    def take(n):
        out = Guarded(4*n)
        got = dll.audio_take(out.ptr, n)
        count = min(n, len(expected) // 4)
        assert got == count
        assert out.read() == expected[:4*count] + bytes(4*(n-count))
        del expected[:4*count]
        out.check()
    dll.audio_end()
    push(1, include=False)
    take(144)
    dll.audio_begin()
    p = Guarded(578)
    dll.audio_push(None, 576, 1)
    dll.audio_push(p.ptr + 1, 576, 1)
    for invalid in (0, 1, 575, 577, 1151, 2305):
        push(2, size=invalid, include=False)
    for src in (0, 3, 65535):
        push(2, source=src, include=False)
    take(144)
    for i in range(300):
        push(i, include=i<256)
    take(143)
    push(900, include=False)  # Last sample in first slot still belongs to reader.
    take(1)
    push(901)
    while expected:
        take(rng.randrange(1, 3000))
    take(144)
    for i in range(64):
        push(i)
    take(17)
    dll.audio_end()
    expected.clear()
    take(42)
    dll.audio_begin()
    push(-32768, source=2, size=2304)
    push(32767, source=1, include=False)
    take(144)
    for run in range(120):
        dll.audio_begin()
        expected.clear()
        active = 1 + run % 2
        for i in range(20):
            push(rng.randrange(-32768, 32768), source=active, size=576*rng.randint(1,4))
            if i%2 == 0:
                push(i, source=3-active, include=False)
            if rng.randrange(3) == 0:
                take(rng.randrange(700))
        if run%2:
            take(4800)
    assert dll.audio_take(None, 100) == 0 and dll.audio_take(p.ptr, 0xffffffff) == 0
    p.check()
    dll.audio_end()
    print('PCM: overflow, partial slot, source selection, 120 restarts, byte order and underruns OK')


def avi(dll):
    for suffix,w,h,_,_ in PROFILES:
        test_avi(dll, getattr(dll,'avi_begin'+suffix), w, h)


def test_avi(dll, begin, w, h):
    for sound in (0, 1):
        rng = random.Random(SEED)
        stride = 16 * (1+sound)
        idx = Guarded(8 + stride * NFRAMES)
        out = Guarded(8 + MAX_JPEG + sound*(PCM+8))
        container = Avi()
        a = ct.byref(container)
        begin(a, idx.ptr, sound)
        assert (container.width,container.height)==(w,h)
        assert idx.read(8) == b'idx1' + bytes(4)
        for n in (0, MAX_JPEG+1, 0xffffffff):
            assert dll.avi_pair(a, out.ptr, n, 0) == 0
        assert container.frames == 0
        size = 0
        for i in range(NFRAMES):
            n = (1, 2, MAX_JPEG-1, MAX_JPEG)[i] if i<4 else rng.randint(1, MAX_JPEG)
            v = 8 + n + (n&1)
            total = v + sound * (8+PCM)
            assert dll.avi_pair(a, out.ptr, n, i==5) == total
            assert out.read(8) == struct.pack('<4sI', b'00dc', n)
            if n&1:
                assert out.read(1, 8+n) == b'\x00'
            entry = struct.pack('<4sIII', b'00dc', 16, 4+size, n)
            if sound:
                assert out.read(8, v) == struct.pack('<4sI', b'01wb', PCM)
                entry += struct.pack('<4sIII', b'01wb', 16, 4+size+v, PCM)
            assert idx.read(stride, 8+i*stride) == entry
            size += total
            assert container.media == size and container.frames == i+1
            out.check()
            idx.check()
        snapshot = idx.read()
        assert dll.avi_pair(a, out.ptr, MAX_JPEG, 1) == 0
        assert idx.read() == snapshot
        assert container.have_audio == sound
        idx.check()
        out.check()
        header = Guarded(324)
        dll.avi_header(a, header.ptr)
        header.check()
        u32 = lambda offset: int.from_bytes(header.read(4, offset), 'little')
        assert u32(4) == 324 + size + NFRAMES * stride
        assert (u32(64),u32(68)) == (u32(176),u32(180)) == (w,h)
        assert u32(160) == (w | (h<<16))
        assert u32(192) == ((w*3+3)&~3)*h
        assert 324+8+(MAX_JPEG+8+sound*(PCM+8)+stride)*NFRAMES < (1<<31)
        assert u32(48) == NFRAMES and u32(56) == 1+sound
        assert u32(264) == NFRAMES * 4800 * sound
        assert u32(316) == 4+size
        assert idx.read(8) == struct.pack('<4sI', b'idx1', NFRAMES*stride)
    print(f'AVI {w}x{h}: 12000 indexed video chunks and 6000 PCM chunks OK, both bounds checked')


def main():
    if not __debug__:
        raise RuntimeError('Run with assertions enabled')
    if len(sys.argv) == 3 and sys.argv[1] == '--run':
        dll = ct.CDLL(sys.argv[2])
        interface(dll)
        jpeg(dll)
        pcm(dll)
        avi(dll)
        return
    with tempfile.TemporaryDirectory() as tmp:
        module = Path(tmp) / ('padrec_host.dll' if os.name == 'nt' else 'padrec_host.so')
        target = ['--target=x86_64-w64-windows-gnu'] if os.name == 'nt' else ['-fPIC']
        subprocess.run([os.environ.get('CLANG','clang' if os.name == 'nt' else 'cc'), *target,
                        '-shared', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror',
                        *[str(ROOT/f) for f in ('audio.c','avi.c','jpeg.c')],
                        '-o', str(module)], cwd=tmp, check=True)
        subprocess.run([sys.executable, str(Path(__file__).resolve()), '--run', str(module)],
                       cwd=tmp, check=True)


if __name__ == '__main__':
    main()
