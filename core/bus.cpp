#include "a3ds.h"
namespace a3ds {
uint8_t* Bus::vramPtr(uint32_t addr){
  uint32_t a = addr & 0x1FFFFF;
  if (a < 0x20000) return &vram[a];
  if (a < 0x40000) return &vram[0x20000 + (a-0x20000)];
  if (a < 0x60000) return &vram[0x40000 + (a-0x40000)];
  if (a < 0x80000) return &vram[0x60000 + (a-0x60000)];
  if (a < 0x100000) return &vram[0x80000 + ((a-0x80000)&0xFFFF)];
  if (a < 0x110000) return &vram[0x90000 + ((a-0x100000)&0x7FFF)];
  if (a < 0x118000) return &vram[0x98000 + ((a-0x110000)&0x3FFF)];
  return &vram[(a & 0xFFFF) & 0x1FFFF];
}
uint32_t Bus::rtcRead(){ return 0; }
uint32_t Bus::ioRead32(Cpu* c, uint32_t off){
  bool is9 = (c == cpu9);
  auto& R = is9 ? io : io7;
  uint32_t o = off & 0x3FF;
  if (is9 && o == 0x130) return (uint32_t)(~(uint32_t)keyHeld & 0x3FFu);
  if (!is9 && o == 0x180) return (uint32_t)(~(uint32_t)keyHeld & 0x3FFu);
  if (is9 && o >= 0x100 && o < 0x110) return 0x80000000u;
  if (is9 && o >= 0x300 && o < 0x310) return rtcRead();
  return R[o >> 2];
}
void Bus::ioWrite32(Cpu* c, uint32_t off, uint32_t v){
  bool is9 = (c == cpu9);
  auto& R = is9 ? io : io7;
  uint32_t o = off & 0x3FF;
  if (o < 0x400) R[o >> 2] = v;
  if (is9 && o >= 0x300 && o < 0x310) { rtcReg = (uint8_t)v; rtcCmd = v; }
  // VRAMCNT_A..I at 0x240..0x248 (byte regs): stored in io[]; render uses defaults (documented).
  if (is9 && o >= 0x100 && o <= 0x10F) {
    int t = (o - 0x100) >> 2; if (t < 0) t = 0; if (t > 3) t = 3;
    uint32_t base = 0x100 + (uint32_t)t*4;
    uint32_t w = R[base >> 2];
    t9[t].reload = (uint16_t)(w & 0xFFFFu);
    t9[t].ctrl = (uint8_t)((w >> 16) & 0xFFu);
    if (t9[t].ctrl & 0x80) { t9[t].cnt = t9[t].reload; t9[t].acc = 0; }
  }
  if (!is9 && o >= 0x100 && o <= 0x10F) {
    int t = (o - 0x100) >> 2; if (t < 0) t = 0; if (t > 3) t = 3;
    uint32_t base = 0x100 + (uint32_t)t*4;
    uint32_t w = R[base >> 2];
    t7[t].reload = (uint16_t)(w & 0xFFFFu);
    t7[t].ctrl = (uint8_t)((w >> 16) & 0xFFu);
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
  if (c.cpsr & 0x80) return;
  auto& R = is9 ? io : io7;
  uint32_t ie = R[(is9 ? 0x208u : 0x200u) >> 2];
  uint32_t if_ = R[(is9 ? 0x210u : 0x202u) >> 2];
  if ((ie & if_) == 0) return;
  setMode(c, 0x12);
  setSPSR(c, c.cpsr);
  setLR(c, c.r[15] + 4);
  c.cpsr = (c.cpsr & ~0x1Fu) | 0x12; c.cpsr |= 0x80; c.cpsr &= ~0x20u;
  c.r[15] = is9 ? 0xFFFF0018u : 0x03800000u;
}
uint8_t Bus::read8(Cpu* c, uint32_t a){
  bool is9 = (c == cpu9);
  if (a >= 0x02000000u && a < 0x02400000u) return mainRam[a - 0x02000000u];
  // Shared WRAM 64K @03000000, mirrored every 128K within 03000000-037FFFFF
  if (a >= 0x03000000u && a < 0x03800000u) return wram[(a - 0x03000000u) & 0xFFFF];
  if (a >= 0x04000000u && a < 0x04001000u) { uint32_t v = ioRead32(c, a & ~3u); return (uint8_t)(v >> ((a & 3) * 8)); }
  // Palette RAM @05000000 (1K main BG,1K main OBJ,1K sub BG,1K sub OBJ) and OAM @07000000 (1K x2)
  // stored in tail of vram[] image (gpu2d PAL_OFF/OAM_OFF match these offsets).
  if (is9 && a >= 0x05000000u && a < 0x05001000u) return vram[0x9C000 + (a - 0x05000000u)];
  if (is9 && a >= 0x07000000u && a < 0x07000800u) return vram[0x9C800 + (a - 0x07000000u)];
  if (is9 && a >= 0x06000000u && a < 0x07000000u) return *vramPtr(a);
  if (is9 && a >= 0x08000000u) { uint32_t o = (a - 0x08000000u) & romMask; return o < rom.size() ? rom[o] : 0; }
  if (!is9 && a >= 0x03800000u) return iwram[(a - 0x03800000u) & 0xFFFF];
  return 0;
}
uint16_t Bus::read16(Cpu* c, uint32_t a){
  if ((a & 1) == 0) { uint8_t lo = read8(c,a), hi = read8(c,a+1); return (uint16_t)(lo | (hi<<8)); }
  return read8(c,a);
}
uint32_t Bus::read32(Cpu* c, uint32_t a){ uint16_t l = read16(c,a), h = read16(c,a+2); return l | ((uint32_t)h << 16); }
void Bus::write8(Cpu* c, uint32_t a, uint8_t v){
  if (!c) return;
  bool is9 = (c == cpu9);
  if (a >= 0x02000000u && a < 0x02400000u) { mainRam[a-0x02000000u]=v; c->tag.fill(0); return; }
  if (a >= 0x03000000u && a < 0x03800000u) { wram[(a-0x03000000u)&0xFFFF]=v; c->tag.fill(0); return; }
  if (a >= 0x04000000u && a < 0x04001000u) { uint32_t full=ioRead32(c,a&~3u); int sh=(a&3)*8; full=(full&~(0xFFu<<sh))|((uint32_t)v<<sh); ioWrite32(c,a&~3u,full); return; }
  if (is9 && a >= 0x05000000u && a < 0x05001000u) { vram[0x9C000 + (a-0x05000000u)]=v; return; }
  if (is9 && a >= 0x07000000u && a < 0x07000800u) { vram[0x9C800 + (a-0x07000000u)]=v; return; }
  if (is9 && a >= 0x06000000u && a < 0x07000000u) { *vramPtr(a)=v; return; }
  if (!is9 && a >= 0x03800000u) { iwram[(a-0x03800000u)&0xFFFF]=v; c->tag.fill(0); return; }
}
void Bus::write16(Cpu* c, uint32_t a, uint16_t v){ write8(c,a,(uint8_t)v); write8(c,a+1,(uint8_t)(v>>8)); }
void Bus::write32(Cpu* c, uint32_t a, uint32_t v){
  if (c == cpu9 && a == 0x04000400u) { if (g3d) g3d->gxFifoWrite(v); return; }
  write16(c,a,(uint16_t)v); write16(c,a+2,(uint16_t)(v>>16));
}
} // namespace a3ds
