"""Read-only compatibility check of patterns in the user-supplied archives.
Matches are candidates only, not ABI or structure-layout verification.
"""
import hashlib
import json
import re
import sys
from pathlib import Path

root=Path(sys.argv[1])
patterns=[
    ('Games8Th GeneratePrimitives vtable', 'scenesystem.dll', '48 8D 05 ? ? ? ? 48 89 07 48 8B 7C 24 48'),
    ('Games8Th GeneratePrimitives fallback', 'scenesystem.dll', '48 8B C4 4C 89 48 20 4C 89 40 18 48 89 50 10 48 89 48 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 B8 FE FF FF 48 81'),
    ('Games8Th SortPrimitives','scenesystem.dll','45 85 C9 0F 84 ? ? ? ? 55 56 57 48 83 EC 30'),
    ('Games8Th CreateMaterial','materialsystem2.dll','48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 48 89 7C 24 ? 41 56 48 81 EC ? ? ? ? 48 8B 05 ? ? ? ? 48 8B F2'),
    ('Games8Th CreateMaterial fallback','materialsystem2.dll','48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 81 EC 10 01 00 00 48 8B 05 ? ? ? ? 4C 8B F2 BA'),
    ('Games8Th SetTypeKV3','tier0.dll','40 53 48 83 EC 30 80 FA 06 0F B6 C2 41 B9 16'),
    ('Games8Th DestroyKV3','tier0.dll','40 57 41 57 48 83 EC 38 4C 8B 01 44 8B FA 49 8B C0 48 8B F9 48 C1 E8 02'),
    ('OpenSource2 GetMaterialForDraw','scenesystem.dll','48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 49 8B 41'),
    ('OpenSource2 DrawArrayExt','scenesystem.dll','48 8B C4 48 89 50 10 55 41 54'),
]
data={name:(root/name).read_bytes() for _,name,_ in patterns}
result={'files':{name:{'path':str(root/name),'sha256':hashlib.sha256(value).hexdigest()} for name,value in data.items()},'patterns':[]}
for name,module,pattern in patterns:
    expression=b''.join(b'.' if '?' in token else re.escape(bytes([int(token,16)])) for token in pattern.split())
    matches=[hex(hit.start()) for hit in re.finditer(expression,data[module],re.DOTALL)]
    result['patterns'].append({'name':name,'module':module,'pattern':pattern,'file_offsets':matches,'count':len(matches)})
print(json.dumps(result,indent=2))
