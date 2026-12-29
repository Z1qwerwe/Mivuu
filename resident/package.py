"""Package the resident ELF and emit a matching code layout for the test loader."""
from pathlib import Path
import struct, subprocess, sys, zlib
root = Path(__file__).resolve().parent.parent
out = Path(sys.argv[1])
out.mkdir(exist_ok=True, parents=True)
(out/'home_flag.h').write_bytes((root/'source/home_flag.h').read_bytes())
(out/'home_titles.h').write_bytes((root/'resident/home_titles.h').read_bytes())
elf = (root / 'MivuuHome.elf').read_bytes()
assert elf[:6] == b'\x7fELF\x01\x01' and struct.unpack_from('<H',elf,18)[0] == 40
offset = struct.unpack_from('<I',elf,28)[0]
stride, count = struct.unpack_from('<HH',elf,42)
assert stride == 32 and count == 3
image = bytearray()
header = ['// Generated from MivuuHome.elf. Do not reuse with another image.']
for i, name in enumerate(('TEXT','RO','DATA')):
    kind, start, va, _, length, memory, flags, _ = struct.unpack_from('<8I',elf,offset+i*stride)
    assert kind == 1 and va == 0x100000+len(image) and flags == (5,4,6)[i]
    assert 0 < length <= memory and start+length <= len(elf)
    assert i == 2 or memory == length
    pages = (length+4095)//4096
    header.append(f'#define MV_{name} {{ {va}, {pages}, {length} }}')
    image += elf[start:start+length].ljust(pages*4096,b'\0')
assert image[4:8] == b'_prm' and struct.unpack_from('<I',image,12)[0] == 0x300
struct.pack_into('<I',image,12,0x101)
(out/'home.bin').write_bytes(image)
subprocess.run(['mkromfs3ds',root/'romfs',out/'home.romfs'],check=True,stdout=subprocess.DEVNULL)
assets = (out/'home.romfs').read_bytes()
assert assets[:4] == b'\x28\0\0\0'
header.extend([f'#define MV_BSS {memory-length}', f'#define MV_SIZE {len(image)}',
               f'#define MV_CRC 0x{zlib.crc32(image):08x}u',f'#define MV_ASSETS {len(assets)}'])
(out/'home_layout.h').write_text('\n'.join(header)+'\n')
print(*header,sep='\n')
