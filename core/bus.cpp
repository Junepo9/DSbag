#include "a3ds.h"
namespace a3ds {
static inline uint16_t rd16(const uint8_t*p,uint32_t a){uint16_t v; memcpy(&v,p+a,2); return v;}
static inline uint32_t rd32(const uint8_t*p,uint32_t a){uint32_t v; memcpy(&v,p+a,4); return v;}
static inline void wr16(uint8_t*p,uint32_t a,uint16_t v){memcpy(p+a,&v,2);}
static inline void wr32(uint8_t*p,uint32_t a,uint32_t v){memcpy(p+a,&v,4);}
// ---- VRAM bank windows (GBATEK): A 0x06000000(128K)+0x06800000 mirror,
// B 0x06020000(128K), C 0x06040000(128K), D 0x06060000(128K), E 0x06400000(64K),
// F 0x06500000(32K), G 0x06600000(16K), H 0x06800000(32K main), I 0x06810000(16K sub).
// Bank mapping registers VRAMCNT_A..I at 0x04000240.. select destination.
uint8_t* Bus::vramPtr(uint32_t addr){
  uint32_t cnt = io[0x240>>2]; // VRAMCNT_A
  (void)cnt;
  // Physical layout in vram[]: A 0x00000 B 0x20000 C 0x40000 D 0x60000 E 0x80000
  // F 0x90000 G 0x98000 H 0xA0000(overlap A mirror) I second half of H window.
  // Practical homebrew: banks default-mapped at boot by firmware/HBIOS; we
  // honour written VRAMCNTs at engine-render time via phys offsets below.
  uint32_t a = addr & 0x1FFFFF;
  if(a < 0x20000) return &vram[a];                 // 06000000 A
  if(a < 0x40000) return &vram[0x20000+(a-0x20000)]; // 06020000 B
  if(a < 0x60000) return &vram[0x40000+(a-0x40000)]; // 06040000 C
  if(a < 0x80000) return &vram[0x60000+(a-0x60000)]; // 06060000 D
  if(a < 0x100000){ uint32_t b=(a-0x80000)&0xFFFF; return &vram[0x80000+b]; } // 06400000 E
  if(a < 0x110000){ uint32_t b=(a-0x100000)&0x7FFF; return &vram[0x90000+b]; } // F
  if(a < 0x118000){ uint32_t b=(a-0x110000)&0x3FFF; return &vram[0x98000+b]; } // G
  uint32_t b = a & 0xFFFF; // 06800000 mirrors A+main/sub BG
  return &vram[b & 0x1FFFF];
}
uint32_t Bus::ioRead32(Cpu* c, uint32_t off){
  bool is9 = (c==cpu9);
  auto &R = is9 ? io : io7;
  uint32_t o = off & 0x3FF;
  if(o==0x130 && is9) return (uint32_t)(~bus_key() & 0x3FF); // KEYINPUT active-low
  if(o==0x000) return R[0]; // DISPCNT
  if(o>=0x100 && o<0x110 && is9) return 0; // GX FIFO status (3D stub reads)
  if(o==0x180 && !is9) return (uint32_t)(~bus_key() & 0x3FF);
  if(o>=0x300 && o<0x310 && is9) return rtcRead();
  if(o==0x004) return 0x000001FF; // VCOUNT-ish (912 dot line)
  return R[o>>2];
}
uint16_t Bus::bus_key() const { return keyHeld; }
uint32_t Bus::rtcRead(){
  // Minimal RTC: status/command regs return sane defaults.
  return 0;
}
void Bus::ioWrite32(Cpu* c, uint32_t off, uint32_t v){
  bool is9 = (c==cpu9);
  auto &R = is9 ? io : io7;
  uint32_t o = off & 0x3FF;
  if(o < 0x400) R[o>>2]=v;
  if(is9 && o==0x240) wramShare=(uint8_t)(v&3);
  if(is9 && o>=0x100 && o<0x110){ if(g3dHook) g3dHook(o,v); }
  if(!is9 && o==0x130) { /* KEYCNT */ }
  if(is9 && o>=0x300 && o<0x310){ rtcReg=(uint8_t)v; rtcCmd=v; }
  // Timer reload/control mirrored into structs for tickTimers()
  if(o>=0x100 && o<0x110){}
  if((o&0xFFF)>=0x100 && (o&0xFFF)<0x110){}
  if(is9 && o>=0x100 && o<0x110){}
  // timers: TM0CNT_L 0x100, _H 0x102 ... replicated in tick via io regs
  if(o>=0x100 && o<=0x10F && is9){
    int t=(o-0x100)>>2; uint32_t base=0x100+t*4;
    t9[t].reload=(uint16_t)R[base>>2]; t9[t].ctrl=(uint8_t)(R[(base+2)>>2]>>8);
    t9[t].cnt=t9[t].reload; t9[t].acc=0;
  }
  if(!is9 && o>=0x100 && o<=0x10F){
    int t=(o-0x100)>>2; uint32_t base=0x100+t*4;
    t7[t].reload=(uint16_t)R[base>>2]; t7[t].ctrl=(uint8_t)(R[(base+2)>>2]>>8);
    t7[t].cnt=t7[t].reload; t7[t].acc=0;
  }
}
void Bus::tickTimers(int cycles, bool is9){
  Timer* T = is9 ? t9 : t7;
  for(int i=0;i<4;i++){
    if(!(T[i].ctrl&0x80)) continue;
    int presc = 1 << ((T[i].ctrl&3)*0 + (T[i].ctrl&3)); // 1,64,256,1024 approx via table
    static const int PT[4]={1,64,256,1024}; presc=PT[T[i].ctrl&3];
    T[i].acc += (uint32_t)cycles;
    while(T[i].acc >= (uint32_t)presc){
      T[i].acc -= (uint32_t)presc;
      if(T[i].cnt==0xFFFF){ T[i].cnt=T[i].reload; if(T[i].ctrl&0x40) raiseIrq(is9, 3+i); }
      else T[i].cnt++;
    }
  }
}
void Bus::raiseIrq(bool is9,int bit){
  auto &R = is9 ? io : io7;
  uint32_t o = is9 ? 0x210 : 0x200; // IF
  R[o>>2] |= (1u<<bit);
}
uint8_t Bus::read8(Cpu* c,uint32_t a){
  bool is9=(c==cpu9);
  if(a>=0x02000000u && a<0x02400000u) return mainRam[a-0x02000000u];
  if(a>=0x03000000u && a<0x03800000u){ uint32_t o=a-0x03000000u; if(o<0x10000) return wram[o]; uint32_t m=o&0x1FFFF; if(m<0x10000) return wram[m]; return 0; }
  if(a>=0x04000000u && a<0x04001000u){ uint32_t v=ioRead32(c,a&~3u); return (uint8_t)(v>>((a&3)*8)); }
  if(!is9 && a>=0x03800000u && a<0x03810000u) return iwram[a-0x03800000u];
  if(is9 && a>=0x06000000u && a<0x07000000u){ uint8_t* p=vramPtr(a); return *p; }
  if(is9 && a>=0x08000000u){ uint32_t o=(a-0x08000000u)&romMask; if(o<rom.size()) return rom[o]; return 0; }
  if(a>=0x03800000u && a<0x03FFFFFFu){ uint32_t o=a&0xFFFF; if(o<0x10000) return iwram[o]; return 0; }
  return 0;
}
uint16_t Bus::read16(Cpu* c,uint32_t a){
  if((a&1)==0){ uint8_t lo=read8(c,a), hi=read8(c,a+1); return (uint16_t)(lo|(hi<<8)); }
  uint8_t lo=read8(c,a); return lo;
}
uint32_t Bus::read32(Cpu* c,uint32_t a){
  if((a&3)==0){ uint16_t l=read16(c,a), h=read16(c,a+2); return l|((uint32_t)h<<16); }
  if((a&1)==0){ uint16_t l=read16(c,a), h=read16(c,a+2); return l|((uint32_t)h<<16); }
  return read8(c,a);
}
void Bus::write8(Cpu* c,uint32_t a,uint8_t v){
  bool is9=(c==cpu9);
  if(a>=0x02000000u && a<0x02400000u){ mainRam[a-0x02000000u]=v; return; }
  if(a>=0x03000000u && a<0x03800000u){ uint32_t o=a-0x03000000u; if(o<0x10000) wram[o]=v; return; }
  if(a>=0x04000000u && a<0x04001000u){ uint32_t full=ioRead32(c,a&~3u); int sh=(a&3)*8; full=(full&~(0xFFu<<sh))|((uint32_t)v<<sh); ioWrite32(c,a&~3u,full); return; }
  if(!is9 && a>=0x03800000u && a<0x03810000u){ iwram[a-0x03800000u]=v; return; }
  if(is9 && a>=0x06000000u && a<0x07000000u){ *vramPtr(a)=v; return; }
}
void Bus::write16(Cpu* c,uint32_t a,uint16_t v){
  if((a&1)==0){ write8(c,a,(uint8_t)v); write8(c,a+1,(uint8_t)(v>>8)); }
  else write8(c,a,(uint8_t)v);
}
void Bus::write32(Cpu* c,uint32_t a,uint32_t v){
  write16(c,a,(uint16_t)v); write16(c,a+2,(uint16_t)(v>>16));
}
} // namespace a3ds
