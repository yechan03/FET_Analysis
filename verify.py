"""Verify Intel HEX records and ADuCM3029 vectors against the linker map."""
from pathlib import Path
import re
import struct
import sys

def check(condition, message):
    if not condition:
        raise ValueError(message)

build = Path(__file__).resolve().parent / "build"
image = {}
base = 0
done = False
path = Path(sys.argv[1]) if len(sys.argv) > 1 else build / "app.hex"
for line in path.read_text().splitlines():
    check(line.startswith(":") and not done, "Malformed HEX record")
    rec = bytes.fromhex(line[1:])
    check(len(rec) == rec[0]+5 and sum(rec)%256 == 0, "HEX length or checksum")
    offset, kind = struct.unpack(">HB", rec[1:4])
    data = rec[4:-1]
    if kind == 4:
        base = int.from_bytes(data, "big") << 16
    elif kind == 0:
        for i, byte in enumerate(data, base+offset):
            check(i < 0x40000 and i not in image, "Invalid flash address")
            image[i] = byte
    elif kind == 1:
        done = True
    else:
        check(kind == 5, "Unexpected record type")
check(done and len(image) <= 32768, "Missing EOF or over 32 KiB")
# Match the ADuCM3029 DFP 3.2.0 defaults in system_ADuCM3029.c.
options = struct.pack("<8I", *([0xffffffff]*4), 0xa79c3203, 127, 0xffffffff, 0xffffffff)
check(all(image.get(0x180+i) == b for i,b in enumerate(options)),
      "Missing or incorrect ADuCM3029 security options at 0x180")
print("Verified ADuCM3029 security options at 0x180")
symbols = (path.parent / "app.map").read_text(errors="replace")
for index, name in [(0,"__initial_sp"),(1,"Reset_Handler"),(17,"Ext_Int0_Handler")]:
    value = int.from_bytes(bytes(image[index*4+j] for j in range(4)), "little")
    match = re.search(r"^\s*"+name+r"\s+(0x[0-9a-fA-F]+).*",symbols,re.M)
    check(match and value == int(match[1],16), name)
    if index == 0:
        check(0x20000000 < value <= 0x20004000 and value%8 == 0, "Initial SP")
    else:
        check(value & 1 and value-1 in image, "Missing Thumb target")
    if index == 17:
        check("ADICUP3029Port.o" in match[0], "Default interrupt handler")
    print(name, hex(value))
print("Verified Intel HEX and vectors:",len(image),"flash bytes")

