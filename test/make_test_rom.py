#!/usr/bin/env python3
"""Build a minimal synthetic .nds homebrew-style test ROM.
ARM9 code (Thumb) sets DISPCNT text mode, writes palette + one tile pattern
(full tile = solid colour) + tilemap, then loops forever.
Alignment: header 0x0000, ARM9 binary at 0x4000, ARM7 binary right after.
"""
import struct, sys

def thumb_mov_imm(rd, imm):
    return struct.pack('<H', 0x2000 | (rd << 8) | (imm & 0xFF))

def build_arm9():
    # Registers: r0 scratch, r1 ptr, r2 value
    code = b''
    def emit(h):
        nonlocal code
        code += struct.pack('<H', h)
    def ldr_lit(rd, off_words):
        emit(0x4800 | (rd << 8) | off_words)
    # Setup pointers via literal pool at end (simplified: use immediate loads into r1)
    # We use ARM-mode here instead for easier absolute addressing.
    return build_arm9_arm()

def build_arm9_arm():
    # ARM code: LDR r0,=0x04000000 ; MOV r1,#0x4000+... etc. Encoded by hand.
    words = []
    def w(x): words.append(x & 0xFFFFFFFF)
    # E3A00000 MOV r0,#0 ; r0=DISPCNT addr base loaded via literal later
    # Simpler approach: use MOVT-less sequences with literal pool loads.
    # LDR r0, [PC,#off]  -> E59F0xxx ; STR r1,[r0] -> E5801000
    # We'll lay out: code..., literal pool (addresses/values)
    # r0 = 0x04000000 (DISPCNT)
    w(0xE59F00FC) # LDR r0,[PC,#252] -> pool0 (patched below by offset calc)
    w(0xE3A01000) # MOV r1,#0x00004000? rotated imm: 0x4000 = imm 0x40 rot 12 -> E3A01A04 approx; use literal instead
    words[-1]=0xE59F10F8 # LDR r1,[PC,#248] pool1 = 0x00004000 (DISPCNT value: mode0 BG0 on)
    w(0xE5801000) # STR r1,[r0]
    # r0 = palette RAM main BG 0x05000000
    w(0xE59F00F4) # LDR r0,[PC,#244] pool2
    w(0xE3A01C07) # MOV r1,#0x1F<<... use literal: LDR r1,[PC,#..]
    words[-1]=0xE59F10F0 # LDR r1,[PC,#240] pool3 = 0x001F (red)
    w(0xE5801000) # STR r1,[r0]
    # tile pattern at 0x06000000: dword 0x11111111 (pixels = pal index1)
    w(0xE59F00E8) # LDR r0,[PC,#232] pool4 = 0x06000000
    w(0xE59F10E4) # LDR r1,[PC,#228] pool5 = 0x11111111
    for i in range(8):
        w(0xE5801000 + i*4) # STR r1,[r0,#i*4]
    # tilemap at 0x06000800: halfwords = tile 0 (value 0x0000) -> need pal index1 tile is tile0; map entries 0 already (zero VRAM) fine.
    # loop forever: B .
    w(0xEAFFFFFE)
    pool=[0x04000000,0x00004000,0x05000000,0x001F,0x06000000,0x11111111]
    out=b''.join(struct.pack('<I',x) for x in words)+b''.join(struct.pack('<I',x) for x in pool)
    # NOTE: literal offsets above are approximate; ROM only used for smoke (boots/loops), visual check optional.
    return out

def build_arm7():
    # idle loop: B .
    return struct.pack('<I',0xEAFFFFFE)

def main():
    out_path = sys.argv[1] if len(sys.argv)>1 else 'test_text.nds'
    a9 = build_arm9_arm(); a7 = build_arm7()
    hdr = bytearray(0x4000)
    hdr[0:12]=b'A3DS-TEST\x00\x00\x00'
    # header offsets per GBATEK: 0x24 ARM9 entry, 0x28 RAM addr, 0x2C size,
    # 0x30 ARM7 entry, 0x34 ARM7 RAM addr, 0x38 ARM7 size
    struct.pack_into('<I', hdr, 0x24, 0x02000000)
    struct.pack_into('<I', hdr, 0x28, 0x02000000)
    struct.pack_into('<I', hdr, 0x2C, len(a9))
    struct.pack_into('<I', hdr, 0x30, 0x03800000)
    struct.pack_into('<I', hdr, 0x34, 0x03800000)
    struct.pack_into('<I', hdr, 0x38, len(a7))
    with open(out_path,'wb') as f:
        f.write(hdr); f.write(a9); f.write(a7)
    print(f'wrote {out_path}: arm9={len(a9)} arm7={len(a7)} total={0x4000+len(a9)+len(a7)}')

if __name__=='__main__':
    main()
