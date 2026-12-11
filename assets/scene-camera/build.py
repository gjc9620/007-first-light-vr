# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the original FirstLightVR camera rig using Project KNT ResourceLib."""
import argparse
import ctypes
import hashlib
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent
DEPENDENCIES = {
    "014C8E7506B217B0.TBLU": [
        "017EB8BA69A1FA27", "010E8531E78D764B", "018A91F6EE20D198",
        "0174ADFA6388839E", "01AAC2676B53EAE6", "018C9FFFCA1B929F",
    ],
    "0169F4B4788791DC.TEMP": [
        "018016EB4FD06BE3", "01EFB5AB2D4B77A3", "018F9C3146FAF19C",
        "015F065FF2E90F74", "0187805DF82329FC", "01DE9992FF082EDD",
        "014C8E7506B217B0", "013E1D5363685DCD",
    ],
}

class Blob(ctypes.Structure):
    _fields_ = [("data", ctypes.c_void_p), ("length", ctypes.c_size_t)]

BlobPtr = ctypes.POINTER(Blob)
Free = ctypes.CFUNCTYPE(None, BlobPtr)
class Generator(ctypes.Structure):
    _fields_ = [("file", ctypes.c_void_p), ("file_to_memory", ctypes.c_void_p), ("memory_to_file", ctypes.c_void_p),
                ("from_json", ctypes.CFUNCTYPE(BlobPtr, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_bool)), ("free", Free)]

class Converter(ctypes.Structure):
    _fields_ = [("file", ctypes.c_void_p), ("file_to_memory", ctypes.c_void_p), ("memory_to_file", ctypes.c_void_p),
                ("to_json", ctypes.CFUNCTYPE(BlobPtr, ctypes.c_void_p, ctypes.c_size_t)), ("free", Free)]

def read_blob(blob, free):
    if not blob:
        raise ValueError("ResourceLib rejected a camera resource")
    try:
        return ctypes.string_at(blob.contents.data, blob.contents.length)
    finally:
        free(blob)

def build(lib, output):
    catalog = bytearray()
    resources = []
    for name, references in DEPENDENCIES.items():
        identifier, kind = name.split(".")
        graph = json.loads((ROOT / "source" / (name + ".json")).read_text(encoding="utf-8"))
        source = json.dumps(graph).encode("utf-8")
        generator = lib.KNT_GetGeneratorForResource(kind.encode()).contents
        compiled = read_blob(generator.from_json(source, len(source), False), generator.free)
        converter = lib.KNT_GetConverterForResource(kind.encode()).contents
        decoded = read_blob(converter.to_json(compiled, len(compiled)), converter.free)
        if json.loads(source) != json.loads(decoded):
            raise ValueError(f"Rig graph round trip failed for {name}")
        refs = struct.pack("<I", 0xc0000000 | len(references)) + bytes([0x1f]) * len(references)
        refs += b"".join(struct.pack("<Q", int(dep, 16)) for dep in references)
        resources.append((int(identifier, 16), compiled))
        catalog += kind[::-1].encode() + struct.pack("<IIII", len(refs), len(compiled), int.from_bytes(compiled[8:12], "big"), 0xffffffff) + refs
    n = len(resources)
    header = b"2KPR" + bytes([1, 0, 0, 0, 0, 0, 1, 0x78, 0x78]) + struct.pack("<IIII", n, n * 20, len(catalog), 0)
    base = len(header) + n * 20 + len(catalog)
    index = bytearray()
    payload = bytearray()
    for identifier, compiled in resources:
        index += struct.pack("<QQI", identifier, base + len(payload), 0)
        payload += compiled
    archive = header + index + catalog + payload
    output.write_bytes(archive)
    print(hashlib.sha256(archive).hexdigest(), output.name)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--resourcelib", required=True, type=Path, help="Path to ResourceLib_KNT.dll")
    parser.add_argument("--output", type=Path, default=ROOT / "chunk0patch1.rpkg")
    args = parser.parse_args()
    library = ctypes.CDLL(str(args.resourcelib.resolve(strict=True)))
    for fn, typ in [(library.KNT_GetGeneratorForResource, Generator), (library.KNT_GetConverterForResource, Converter)]:
        fn.argtypes = [ctypes.c_char_p]
        fn.restype = ctypes.POINTER(typ)
    build(library, args.output)
