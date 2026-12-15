#include "a3ds.h"
#include <cstdio>
namespace a3ds {
static inline uint16_t rd16(const uint8_t*p){uint16_t v; memcpy(&v,p,2); return v;}
static inline uint32_t rd32(const uint8_t*p){uint32_t v; memcpy(&v,p,4); return v;}
static inline void wr16(uint8_t*p,uint16_t v){memcpy(p,&v,2);}
static inline void wr32(uint8_t*p,uint32_t v){memcpy(p,&v,4);}
uint8_t* Bus::vramPtr(uint32_t addr){
  // Physical image layout (656K): A 0x00000..0x1FFFF, B 0x20000, C 0x40000,
  // D 0x60000, E 0x80000(64K), F 0x90000(32K), G 0x98000(16K), H/I shared at
  // 0xA0000..(32K) aliased by 0x06800000 window. VRAMCNT remapping is honoured
  // coarsely: bank registers select which engine/region a bank feeds; the CPU
  // window decode below follows GBATEK defaults (most homebrew relies on it).
  uint32_t a = addr & 0x1FFFFF;
  if (a < 0x20000) return &vram[a];
  if (a < 0x40000) return &vram[0x20000 + (a-0x20000)];
  if (a < 0x60000) return &vram[0x40000 + (a-0x40000)];
  if (a < 0x80000) return &vram[0x60000 + (a-0x60000)];
  if (a < 0x100000) return &vram[0x80000 + ((a-0x80000)&0xFFFF)]; // E @0640
  if (a < 0x110000) return &vram[0x90000 + ((a-0x100000)&0x7FFF)]; // F @0650
  if (a < 0x118000) return &vram[0x98000 + ((a-0x110000)&0x3FFF)]; // G @0660
  return &vram[(a & 0xFFFF) & 0x1FFFF]; // 0680 mirror
}
uint32_t Bus::rtcRead(){ return 0; }
uint32_t Bus::ioRead32(Cpu* c, uint32_t off){
  bool is9 = (c == cpu9);
  auto& R = is9 ? io : io7;
  uint32_t o = off & 0x3FF;
  if (is9 && o == 0x130) return (uint32_t)(~(uint32_t)keyHeld & 0x3FFu); // KEYINPUT (active low)
  if (!is9 && o == 0x180) return (uint32_t)(~(uint32_t)keyHeld & 0x3FFu);
  if (is9 && o >= 0x100 && o < 0x110) return 0x80000000u; // GXSTAT: FIFO empty-ish
  if (is9 && o >= 0x300 && o < 0x310) return rtcRead();
  return R[o >> 2];
}
void Bus::ioWrite32(Cpu* c, uint32_t off, uint32_t v){
  bool is9 = (c == cpu9);
  auto& R = is9 ? io : io7;
  uint32_t o = off & 0x3FF;
  if (o < 0x400) R[o >> 2] = v;
  if (is9 && o == 0x247) wramShare = (uint8_t)(v & 3);
  if (is9 && g3d && o >= 0x400-0x400+0x0) {} // placeholder no-op
  if (is9 && o >= 0x100 && o < 0x110) {
    // GX FIFO writes (0x04000400 is outside 0x3FF mask; handled in write32 path)
  }
  if (is9 && o >= 0x300 && o < 0x310) { rtcReg = (uint8_t)v; rtcCmd = v; }
  if (is9 && o >= 0x100 && o <= 0x10F) {
    int t = (o - 0x100) >> 2; uint32_t base = 0x100 + t*4;
    // TMxCNT_L at base, TMxCNT_H at base+2 (halfwords packed in one word reg)
    uint32_t w = R[base >> 2];
    t9[t].reload = (uint16_t)w; t9[t].ctrl = (uint8_t)(w >> 16);
    if (t9[t].ctrl & 0x80) { t9[t].cnt = t9[t].reload; t9[t].acc = 0; }
  }
  if (!is9 && o >= 0x100 && o <= 0x10F) {
    int t = (o - 0x100) >> 2; uint32_t base = 0x100 + t*4;
    uint32_t w = R[base >> 2];
    t7[t].reload = (uint16_t)w; t7[t].ctrl = (uint8_t)(w >> 16);
    if (t7[t].ctrl & 0x80) { t7[t].cnt = t7[t].reload; t7[t].acc = 0; }
  }
}
void Bus::tickTimers(int cycles, bool is9){
  static const int PT[4] = {1, 64, 256, 1024};
  Timer* T = is9 ? t9 : t7;
  for (int i = 0; i < 4; i++) {
    if (!(T[i].ctrl & 0x80)) continue;
    T[i].acc += (uint32_t)cycles;
    uint32_t p = (uint32_t)PT[T[i].ctrl & 3];
    while (T[i].acc >= p) {
      T[i].acc -= p;
      if (T[i].cnt == 0xFFFF) { T[i].cnt = T[i].reload; if (T[i].ctrl & 0x40) raiseIrq(is9, 3+i); }
      else T[i].cnt++;
    }
  }
}
void Bus::raiseIrq(bool is9, int bit){
  auto& R = is9 ? io : io7;
  R[(is9 ? 0x210u : 0x200u) >> 2] |= (1u << bit);
}
void Bus::serviceIrq(Cpu& c, bool is9){
  if (c.cpsr & 0x80) return; // I bit set
  auto& R = is9 ? io : io7;
  uint32_t ie = R[(is9 ? 0x208u : 0x200u) >> 2];
  uint32_t if_ = R[(is9 ? 0x210u : 0x202u) >> 2];
  if ((ie & if_) == 0) return;
  // Enter IRQ mode: SPSR<=CPSR, LR=PC+4, CPSR=SPSR|0xD2 (IRQ, I set, T clear)
  setMode(c, 0x12);
  setSPSR(c, c.cpsr);
  setLR(c, c.r[15] + 4);
  c.cpsr = (c.cpsr & ~0x1Fu) | 0x12; c.cpsr |= 0x80; c.cpsr &= ~0x20u;
  uint32_t base = is9 ? 0xFFFF0018u : 0x03800000u;
  c.r[15] = base;
}
uint8_t Bus::read8(Cpu* c, uint32_t a){
  bool is9 = (c == cpu9);
  if (a >= 0x02000000u && a < 0x02400000u) return mainRam[a - 0x02000000u];
  if (a >= 0x03000000u && a < 0x03800000u) { uint32_t o = a - 0x03000000u; if (o < 0x10000) return wram[o]; uint32_t m = o & 0x1FFFF; if (m < 0x10000) return wram[m]; return 0; }
  if (a >= 0x04000000u && a < 0x04001000u) { uint32_t v = ioRead32(c, a & ~3u); return (uint8_t)(v >> ((a & 3) * 8)); }
  if (is9 && a >= 0x06000000u && a < 0x07000000u) return *vramPtr(a);
  if (is9 && a >= 0x08000000u) { uint32_t o = (a - 0x08000000u) & romMask; return o < rom.size() ? rom[o] : 0; }
  if (!is9 && a >= 0x03800000u) { uint32_t o = (a - 0x03800000u) & 0xFFFF; return iwram[o]; }
  if (is9 && a >= 0x03800000u && a < 0x04000000u) return 0;
  (void)rd16; (void)rd32; (void)wr16; (void)wr32;
  return 0;
}
uint16_t Bus::read16(Cpu* c, uint32_t a){
  if ((a & 1) == 0) { uint8_t lo = read8(c,a), hi = read8(c,a+1); return (uint16_t)(lo | (hi<<8)); }
  return read8(c,a);
}
uint32_t Bus::read32(Cpu* c, uint32_t a){
  uint16_t l = read16(c,a), h = read16(c,a+2); return l | ((uint32_t)h << 16);
}
void Bus::write8(Cpu* c, uint32_t a, uint8_t v){
  bool is9 = (c == cpu9);
  if (a >= 0x02000000u && a < 0x02400000u) { mainRam[a-0x02000000u]=v; c->tag.fill(0); return; }
  if (a >= 0x03000000u && a < 0x03800000u) { uint32_t o=a-0x03000000u; if(o<0x10000) wram[o]=v; c->tag.fill(0); return; }
  if (a >= 0x04000000u && a < 0x04001000u) { uint32_t full=ioRead32(c,a&~3u); int sh=(a&3)*8; full=(full&~(0xFFu<<sh))|((uint32_t)v<<sh); ioWrite32(c,a&~3u,full); return; }
  if (is9 && a >= 0x06000000u && a < 0x07000000u) { *vramPtr(a)=v; return; }
  if (!is9 && a >= 0x03800000u) { iwram[(a-0x03800000u)&0xFFFF]=v; c->tag.fill(0); return; }
}
void Bus::write16(Cpu* c, uint32_t a, uint16_t v){ write8(c,a,(uint8_t)v); write8(c,a+1,(uint8_t)(v>>8)); }
void Bus::write32(Cpu* c, uint32_t a, uint32_t v){
  // GX FIFO at 0x04000400 (ARM9): intercept before generic IO window ends.
  if (c == cpu9 && a == 0x04000400u) { if (g3d) g3d->gxFifoWrite(v); io[0x400>>2 & 0xFF] = v; return; }
  write16(c,a,(uint16_t)v); write16(c,a+2,(uint16_t)(v>>16));
}
} // namespace a3ds
