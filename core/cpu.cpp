#include "a3ds.h"
namespace a3ds {
int modeIndex(uint32_t m){ switch(m){case 0x13:return 1;case 0x17:return 2;case 0x1B:return 3;case 0x12:return 4;case 0x11:return 5;default:return 0;} }
static bool isFiq(uint32_t m){ return m==0x11; }
uint32_t getReg(Cpu& c,int n){
  if(n==15) return c.r[15] + (c.thumb()?2:4);
  if(n==13){ return (c.mode()==0x10||c.mode()==0x1F)?c.r[13]:c.bk13[modeIndex(c.mode())]; }
  if(n==14){ return (c.mode()==0x10||c.mode()==0x1F)?c.r[14]:c.bk14[modeIndex(c.mode())]; }
  if(n>=8&&n<=14&&isFiq(c.mode())) return c.bk8[n-8];
  return c.r[n];
}
void setReg(Cpu& c,int n,uint32_t v){
  if(n==15){ c.r[15]=v; return; }
  if(n==13){ if(c.mode()==0x10||c.mode()==0x1F) c.r[13]=v; else c.bk13[modeIndex(c.mode())]=v; return; }
  if(n==14){ if(c.mode()==0x10||c.mode()==0x1F) c.r[14]=v; else c.bk14[modeIndex(c.mode())]=v; return; }
  if(n>=8&&n<=14&&isFiq(c.mode())){ c.bk8[n-8]=v; return; }
  c.r[n]=v;
}
uint32_t getSP(Cpu& c){ return getReg(c,13); } uint32_t getLR(Cpu& c){ return getReg(c,14); }
void setSP(Cpu& c,uint32_t v){ setReg(c,13,v); } void setLR(Cpu& c,uint32_t v){ setReg(c,14,v); }
uint32_t getSPSR(Cpu& c){ int i=modeIndex(c.mode()); return i<6?c.spsr[i]:c.cpsr; }
void setSPSR(Cpu& c,uint32_t v){ int i=modeIndex(c.mode()); if(i<6) c.spsr[i]=v; }
void setMode(Cpu& c,uint32_t nm){
  uint32_t om=c.mode(); if(om==nm) return;
  int oi=modeIndex(om), ni=modeIndex(nm);
  if(om!=0x10&&om!=0x1F){ c.bk13[oi]=c.r[13]; c.bk14[oi]=c.r[14]; }
  if(isFiq(om)){ for(int i=8;i<=14;i++) c.bk8[i-8]=c.r[i]; }
  if(isFiq(nm)){ for(int i=8;i<=14;i++) c.r[i]=c.bk8[i-8]; }
  c.cpsr=(c.cpsr&~0x1Fu)|nm;
  if(nm!=0x10&&nm!=0x1F){ c.r[13]=c.bk13[ni]; c.r[14]=c.bk14[ni]; }
}
static inline void setNZ(Cpu& c,uint32_t r){ c.cpsr&=~0x60000000u; if(!r)c.cpsr|=0x40000000u; if(r&0x80000000u)c.cpsr|=0x80000000u; }
static inline void setNZC(Cpu& c,uint32_t r,bool cy){ setNZ(c,r); c.cpsr&=~0x20000000u; if(cy)c.cpsr|=0x20000000u; }
static inline void setNZCV(Cpu& c,uint32_t r,bool cy,bool ov){ setNZC(c,r,cy); c.cpsr&=~0x10000000u; if(ov)c.cpsr|=0x10000000u; }
static bool condPass(Cpu& c,uint32_t cond){
  bool N=c.cpsr&0x80000000u,Z=c.cpsr&0x40000000u,C=c.cpsr&0x20000000u,V=c.cpsr&0x10000000u;
  switch(cond){case 0:return Z;case 1:return !Z;case 2:return C;case 3:return !C;case 4:return N;case 5:return !N;case 6:return V;case 7:return !V;case 8:return C&&!Z;case 9:return !C||Z;case 10:return N==V;case 11:return N!=V;case 12:return !Z&&(N==V);case 13:return Z||(N!=V);default:return true;}
}
static uint32_t shifter(Cpu& c,uint32_t insn,bool& carry){
  if(insn&0x02000000u){ uint32_t imm=insn&0xFF; int rot=((insn>>8)&0xF)*2; uint32_t v=rot?((imm>>rot)|(imm<<(32-rot))):imm; carry=(c.cpsr&0x20000000u)!=0; if(rot) carry=(v>>31)!=0; return v; }
  uint32_t v=getReg(c,insn&0xF); uint32_t type=(insn>>5)&3;
  if(insn&0x10){ uint32_t amt=getReg(c,(insn>>8)&0xF)&0xFF; if(amt==0){carry=(c.cpsr&0x20000000u)!=0;return v;} amt&=31;
    switch(type){case 0:carry=(v>>(32-amt))&1;return v<<amt;case 1:carry=(v>>(amt-1))&1;return (uint32_t)((int32_t)v>>(int)amt);case 2:carry=(v>>(amt-1))&1;return v>>amt;default:carry=(v>>(amt-1))&1;return (v>>amt)|(v<<(32-amt));} }
  uint32_t amt=(insn>>7)&0x1F;
  switch(type){case 0:if(amt==0){carry=(c.cpsr&0x20000000u)!=0;return v;}carry=(v>>(32-amt))&1;return v<<amt;
    case 1:if(amt==0){carry=(v>>31)&1;return (int32_t)v<0?0xFFFFFFFFu:0;}carry=(v>>(amt-1))&1;return (uint32_t)((int32_t)v>>(int)amt);
    case 2:if(amt==0){carry=(v>>31)&1;return 0;}carry=(v>>(amt-1))&1;return v>>amt;
    default:if(amt==0){bool oc=(c.cpsr&0x20000000u)!=0;carry=(v>>31)&1;return (v>>1)|(oc?0x80000000u:0);}carry=(v>>(amt-1))&1;return (v>>amt)|(v<<(32-amt));}
}
static void doBX(Cpu& c,uint32_t t){ c.cpsr&=~0x20u; if(t&1){ c.cpsr|=0x20u; c.r[15]=t&~1u; } else c.r[15]=t&~3u; }
static void exception(Cpu& c,uint32_t mode,uint32_t vec,bool thumbSav,uint32_t lrOff){
  setMode(c,mode); setSPSR(c,c.cpsr | (thumbSav?0x20u:0)); setLR(c,getReg(c,15)+lrOff);
  c.cpsr=(c.cpsr&~0x1Fu)|mode; c.cpsr|=0x80; c.cpsr&=~0x20u; c.r[15]=vec;
}
static int stepArm(Cpu& c,Bus& b){
  uint32_t pc=c.r[15]; uint32_t insn=b.read32(&c,pc); c.r[15]+=4;
  if((insn&0x0FFFFFF0u)==0x012FFF10u){ doBX(c,getReg(c,insn&0xF)); return 3; }
  if(!condPass(c,insn>>28)) return 1;
  uint32_t op=(insn>>25)&7;
  if(op==5){ int32_t off=(int32_t)((insn&0xFFFFFFu)<<8)>>8; if(insn&0x01000000u) setReg(c,14,getReg(c,15)-4); c.r[15]=getReg(c,15)+(uint32_t)(off<<2); return 3; }
  if(op==7 && ((insn>>24)&1)){ uint32_t imm=insn&0xFFFFFFu; (void)imm; exception(c,0x13,0x08,c.thumb(),0); setLR(c,getReg(c,15)-4); return 4; } // SWI (approx LR)
  if(op==4){ // LDM/STM: P U S W L, Rn, reglist
    bool P=(insn>>24)&1,U=(insn>>22)&1,S=(insn>>21)&1,W=(insn>>20)&1,L=(insn>>... ) ; (void)P;(void)0; return 1; }
  return 1;
}
int cpuStep(Cpu& c,Bus& b,int cycles){ (void)c;(void)b;(void)cycles; return 0; }
} // namespace a3ds
