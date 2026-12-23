# SPDX-License-Identifier: GPL-3.0-or-later
"""Package PadRec's own unsigned Windows helper on a non-Windows build host.

python3 setup/rebind.py OLD/PadRecSD.exe PadRec.wps NEW/PadRecSD.exe
python3 setup/rebind.py --check OLD/PadRecSD.exe PadRec.wps NEW/PadRecSD.exe

The input is the exact v0.11.0 release build. No .NET code is run.
Only the title version and the two copies of each Pin.cs constant change.
On Windows use setup/build.py for a fresh C# build and mock drive tests.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import sys

SETUP = Path(__file__).resolve().parent
sys.path.insert(0, str(SETUP.parent))
from inspectr import get
from verify import verify

OLD_EXE_SHA256 = "9a2efc93c4d5b9f369bc6894a71107cd359d54106a7a09eae71e11b7c1e966cd"
OLD_WPS_SHA256 = "7214c982c642b1dfdbbb7346d8ecdadd2b71ae3278766f75e9c9be3fe6dcf12b"
OLD_LENGTH = 36070
OLD_VERSION, VERSION = "0.11.0", "0.12.0"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def wide(s):
    return s.encode("utf-16le")


def constants(plugin):
    require(0 < len(plugin) <= 0x7fffffff, "Invalid plugin size")
    old = wide(OLD_WPS_SHA256.upper())
    new = wide(hashlib.sha256(plugin).hexdigest().upper())
    # The offsets below are specific to the exact input release.
    return [
        (0x03d0, struct.pack("<i", OLD_LENGTH), struct.pack("<i", len(plugin))),  # ldc.i4, conv.i8
        (0x2b3f, old, new),  # #US 0xAD, shared by all six ldstr sites
        (0x30e9, wide(OLD_VERSION), wide(VERSION)),  # #US 0x64A, title
        (0x34b3, old, new),  # #Blob, Pin.Hash
        (0x3537, struct.pack("<q", OLD_LENGTH), struct.pack("<q", len(plugin))),  # #Blob, Pin.Length
    ]


def check_output(original, plugin, result):
    require(hashlib.sha256(original).hexdigest() == OLD_EXE_SHA256, "Unexpected original helper")
    require(len(result) == len(original), "Helper size mismatch")
    end = 0
    for pos, old, new in constants(plugin):
        require(pos >= end and len(old) == len(new), "Unexpected constant layout")
        require(result[end:pos] == original[end:pos], "Unexpected helper change")
        end = pos + len(old)
        require(original[pos:end] == old and result[pos:end] == new, "Incorrect constant")
    require(result[end:] == original[end:], "Unexpected trailing change")
    require(result.count(wide(hashlib.sha256(plugin).hexdigest().upper())) == 2, "Pin.Hash mismatch")
    require(result.count(wide("PadRec " + VERSION + "  |  Wii U SDカード設定")) == 1, "Title mismatch")
    require(result.count(bytes.fromhex("72 ad 00 00 70")) == 6, "Hash references changed")
    require(result[0x3cf] == 0x20 and result[0x3d4:0x3d6] == b"\x6a\x33", "Length check changed")


def package(original, plugin):
    require(hashlib.sha256(original).hexdigest() == OLD_EXE_SHA256, "Expected PadRecSD.exe v0.11.0")
    result = bytearray(original)
    for pos, old, new in constants(plugin):
        result[pos:pos+len(old)] = new
    check_output(original, plugin, result)
    return bytes(result)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--check", action="store_true", help="verify an existing result without writing")
    p.add_argument("original", type=Path)
    p.add_argument("plugin", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    require(__debug__, "Run without -O to enable the plugin checks")
    original = args.original.read_bytes()
    plugin, _, names, sections, _ = get(args.plugin)
    meta = sections[names.index(".wups.meta")].split(b"\0")
    require(("version=" + VERSION).encode("ascii") in meta, "Wrong PadRec version")
    verify(args.plugin)
    require(plugin == args.plugin.read_bytes(), "Plugin changed during verification")
    if not args.check:
        result = package(original, plugin)
        with args.output.open("xb") as f:
            f.write(result)
    check_output(original, plugin, args.output.read_bytes())
    print("Windows helper constants and all other bytes verified.",
          len(plugin), "bytes, SHA256", hashlib.sha256(plugin).hexdigest().upper())


if __name__ == "__main__":
    main()
