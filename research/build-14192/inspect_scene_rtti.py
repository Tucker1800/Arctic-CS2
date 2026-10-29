"""Inspect a local scenesystem.dll's MSVC RTTI without loading or changing it.

Usage: python inspect_scene_rtti.py path/to/scenesystem.dll
Results are candidates, not proof of function identity or hook compatibility.
"""
import struct
import sys
from pathlib import Path


def inspect(path):
    data = Path(path).read_bytes()
    u16 = lambda at: struct.unpack_from('<H', data, at)[0]
    u32 = lambda at: struct.unpack_from('<I', data, at)[0]
    u64 = lambda at: struct.unpack_from('<Q', data, at)[0]
    if data[:2] != b'MZ':
        raise ValueError('Not a PE file')
    pe = u32(0x3c)
    if data[pe:pe + 4] != b'PE\0\0' or u16(pe + 24) != 0x20b:
        raise ValueError('Expected a 64-bit PE file')
    image = u64(pe + 24 + 24)
    headers = pe + 24 + u16(pe + 20)
    sections = []
    for i in range(u16(pe + 6)):
        virtual_size, virtual_address, raw_size, raw_offset = struct.unpack_from('<IIII', data, headers + i * 40 + 8)
        sections.append((virtual_address, virtual_size, raw_offset, raw_size))

    def to_rva(offset):
        for va, _, raw, size in sections:
            if raw <= offset < raw + size:
                return va + offset - raw
        return None

    marker = b'.?AVCAnimatableSceneObjectDesc@@'
    name = data.find(marker)
    if name < 16 or data.find(marker, name + 1) != -1:
        raise ValueError('Expected exactly one class type descriptor')
    descriptor = to_rva(name - 16)
    if descriptor is None:
        raise ValueError('Type descriptor is outside file sections')
    print(f'Type descriptor RVA: 0x{descriptor:x}')
    locator_needle = struct.pack('<I', descriptor)
    pos = 0
    found = 0
    while True:
        i = data.find(locator_needle, pos)
        if i < 0:
            break
        pos = i + 1
        if i < 12 or i + 12 > len(data):
            continue
        locator_offset = i - 12
        locator_rva = to_rva(locator_offset)
        if locator_rva is None:
            continue
        signature, _, _, _, _, self_rva = struct.unpack_from('<IIIIII', data, locator_offset)
        if signature != 1 or self_rva != locator_rva:
            continue
        pointer = struct.pack('<Q', image + locator_rva)
        cursor = 0
        while True:
            vtable = data.find(pointer, cursor)
            if vtable < 0:
                break
            cursor = vtable + 1
            candidate = to_rva(vtable + 8)
            if candidate is not None:
                found += 1
                print(f'Candidate vtable RVA: 0x{candidate:x}')
    if not found:
        print('No candidate vtable found')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: inspect_scene_rtti.py path/to/scenesystem.dll')
    inspect(sys.argv[1])
