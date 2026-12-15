#!/usr/bin/env python3
"""Build a minimal synthetic .nds test ROM.
ARM9 (ARM mode) at 0x02000000: writes DISPCNT (BG0 on, mode 0), palette[1]=red,
tile0 pattern = 0x11111111, then loops. ARM7: idle loop.
Literal-pool offsets are computed from actual layout (previous version hardcoded them wrong).
"""
import struct, sys

def build_arm9():
    words = []
    labels = {}
    def w(x): words.append(x & 0xFFFFFFFF)
    def here(): return len(words)*4
    # Each LDR rX,[PC,#imm] needs pool address; we emit placeholder then patch after pool placed.
    patches = []  # (word_index, pool_index)
    pool = [0x04000000, 0x00004000, 0x05000000, 0x001F, 0x06000000, 0x11111111]
    def ldr(rd, pool_idx):
        idx = len(words)
        w(0xE59F0000 | (rd<<12))  # LDR rd,[PC,#0] placeholder
        patches.append((idx, pool_idx))
    # DISPCNT = 0x00004000 (mode0, BG0 enable bit8 = 0x100 ... use 0x4100: mode0 BG0 on -> bits8 + bit16 mode0)
    pool[1] = 0x00000100  # DISPCNT mode0, BG0 on (bit8)
    ldr(0,0); ldr(1,1); w(0xE5801000)          # STR r1,[r0]
    ldr(0,2); ldr(1,3); w(0xE5801004)          # STR r1,[r0,#4] -> palette[2]? use #2: patch below
    words[-1]=0xE5801002                        # STRH? no: STR r1,[r0,#2] encodes imm=2 -> low byte field; keep word store to pal[1] via offset 0 then fix:
    # Simpler: store to [r0,#2] as STR (word, unaligned) is wrong. Use STRH r1,[r0,#2] = E1C010B2
    words[-1]=0xE1C010B2                        # STRH r1,[r0,#2]
    ldr(0,4); ldr(1,5)
    for i in range(8):
        w(0xE5801000 | (i*4))                   # STR r1,[r0,#i*4] tile0 pattern
    w(0xEAFFFFFE)                               # B .
    code_len = len(words)*4
    pool_off = code_len
    for idx, pidx in patches:
        pc = idx*4 + 8                          # ARM PC = addr+8
        imm = (pool_off + pidx*4) - pc
        assert 0 <= imm < 0x1000, imm
        words[idx] |= imm
    return b''.join(struct.pack('<I',x) for x in words) + b''.join(struct.pack('<I',x) for x in pool)

def build_arm7():
    return struct.pack('<I', 0xEAFFFFFE)  # B .

def main():
    out_path = sys.argv[1] if len(sys.argv)>1 else 'test_text.nds'
    a9 = build_arm9(); a7 = build_arm7()
    hdr = bytearray(0x4000)
    hdr[0:12] = b'A3DS-TEST\x00\x00\x00'
    struct.pack_into('<I', hdr, 0x24, 0x02000000)  # ARM9 entry
    struct.pack_into('<I', hdr, 0x28, 0x02000000)  # ARM9 RAM addr
    struct.pack_into('<I', hdr, 0x2C, len(a9))
    struct.pack_into('<I', hdr, 0x30, 0x03800000)  # ARM7 entry
    struct.pack_into('<I', hdr, 0x34, 0x03800000)  # ARM7 RAM addr
    struct.pack_into('<I', hdr, 0x38, len(a7))
    with open(out_path,'wb') as f:
        f.write(hdr); f.write(a9); f.write(a7)
    print(f'wrote {out_path}: arm9={len(a9)} arm7={len(a7)} total={0x4000+len(a9)+len(a7)}')

if __name__=='__main__':
    main()
