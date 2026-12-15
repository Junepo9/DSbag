#include "a3ds.h"
namespace a3ds {
// Mode indices: 0 USR(0x10) 1 SVC(0x13) 2 ABT(0x17) 3 UND(0x1B) 4 IRQ(0x12) 5 FIQ(0x11)
int modeIndex(uint32_t m){ switch(m){case 0x13:return 1;case 0x17:return 2;case 0x1B:return 3;case 0x12:return 4;case 0x11:return 5;default:return 0;} }
static bool isFiq(uint32_t m){ return m==0x11; }
uint32_t getReg(Cpu& c,int n){
  if(n==15) return c.r[15] + (c.thumb()?2:4); // pipeline-visible PC
  if(n==13){ int i=modeIndex(c.mode()); return (c.mode()==0x10||c.mode()==0x1F)?c.r[13]:c.bk13[i]; }
  if(n==14){ int i=modeIndex(c.mode()); return (c.mode()==0x10||c.mode()==0x1F)?c.r[14]:c.bk14[i]; }
  if(n>=8&&n<=14&&isFiq(c.mode())) return c.bk8[n-8];
  return c.r[n];
}
void setReg(Cpu& c,int n,uint32_t v){
  if(n==15){ c.r[15]=v; return; }
  if(n==13){ int i=modeIndex(c.mode()); if(c.mode()==0x10||c.mode()==0x1F) c.r[13]=v; else c.bk13[i]=v; return; }
  if(n==14){ int i=modeIndex(c.mode()); if(c.mode()==0x10||c.mode()==0x1F) c.r[14]=v; else c.bk14[i]=v; return; }
  if(n>=8&&n<=14&&isFiq(c.mode())){ c.bk8[n-8]=v; return; }
  c.r[n]=v;
}
uint32_t getSP(Cpu& c){ return getReg(c,13); } uint32_t getLR(Cpu& c){ return getReg(c,14); }
void setSP(Cpu& c,uint32_t v){ setReg(c,13,v); } void setLR(Cpu& c,uint32_t v){ setReg(c,14,v); }
uint32_t getSPSR(Cpu& c){ int i=modeIndex(c.mode()); return i<6?c.spsr[i]:c.cpsr; }
void setSPSR(Cpu& c,uint32_t v){ int i=modeIndex(c.mode()); if(i<6) c.spsr[i]=v; }
void setMode(Cpu& c,uint32_t nm){
  uint32_t om=c.mode(); if(om==nm) return;
  // save SP/LR of old mode; FIQ bank handled via bk8 (r8..r14 shadow live when leaving FIQ)
  int oi=modeIndex(om), ni=modeIndex(nm);
  if(om!=0x10&&om!=0x1F){ c.bk13[oi]=c.r[13]; c.bk14[oi]=c.r[14]; }
  if(isFiq(om)){ for(int i=8;i<=14;i++) c.bk8[i-8]=c.r[i]; }
  if(isFiq(nm)){ for(int i=8;i<=14;i++) c.r[i]=c.bk8[i-8]; }
  c.cpsr=(c.cpsr&~0x1Fu)|nm;
  if(nm!=0x10&&nm!=0x1F){ c.r[13]=c.bk13[ni]; c.r[14]=c.bk14[ni]; }
}
static inline void setNZ(Cpu& c,uint32_t res){
  c.cpsr &= ~0x60000000u;
  if(!res) c.cpsr|=0x40000000u; // Z
  if(res&0x80000000u) c.cpsr|=0x80000000u; // N
}
static inline void setNZC(Cpu& c,uint32_t res,bool carry){
  setNZ(c,res); c.cpsr&=~0x20000000u; if(carry) c.cpsr|=0x20000000u;
}
static bool condPass(Cpu& c,uint32_t cond){
  uint32_t f=c.cpsr; bool N=f&0x80000000u,Z=f&0x40000000u,C=f&0x20000000u,V=f&0x10000000u;
  switch(cond){case 0:return Z;case 1:return !Z;case 2:return C;case 3:return !C;case 4:return N;case 5:return !N;case 6:return V;case 7:return !V;case 8:return C&&!Z;case 9:return !C||Z;case 10:return N==V;case 11:return N!=V;case 12:return !Z&&(N==V);case 13:return Z||(N!=V);case 14:return true;default:return true;}
}
static uint32_t shifter(Cpu& c,Bus& b,uint32_t insn,bool& carryOut,int& consumed){
  (void)b;(void)consumed;
  uint32_t val;
  if(insn&0x02000000u){ // immediate, rotate by 2*bits11-8
    uint32_t imm=insn&0xFF; int rot=((insn>>8)&0xF)*2;
    val = rot? ((imm>>rot)|(imm<<(32-rot))) : imm;
    carryOut = (c.cpsr&0x20000000u)!=0;
    if(rot) carryOut = (val>>31)!=0;
    return val;
  }
  int rm=insn&0xF; uint32_t v=getReg(c,rm);
  uint32_t type=(insn>>5)&3;
  if(insn&0x10){ int rs=(insn>>8)&0xF; uint32_t amt=getReg(c,rs)&0xFF;
    if(amt==0){ carryOut=(c.cpsr&0x20000000u)!=0; return v; }
    amt&=31;
    switch(type){case 0:carryOut=(v>>(32-amt))&1; return v<<amt;case 1:carryOut=(v>>(amt-1))&1; return (int32_t)v>>amt;case 2:carryOut=(v>>(amt-1))&1; return v>>amt;default:carryOut=(v>>(amt-1))&1; uint32_t lo=v<<(32-amt); uint32_t hi=v>>amt; return hi|lo;}
  } else {
    uint32_t amt=(insn>>7)&0x1F;
    switch(type){case 0:if(amt==0){carryOut=(c.cpsr&0x20000000u)!=0;return v;} carryOut=(v>>(32-amt))&1; return v<<amt;
      case 1:if(amt==0){carryOut=(v>>31)&1; return (int32_t)v<0?0xFFFFFFFFu:0;} carryOut=(v>>(amt-1))&1; return (int32_t)v>>amt;
      case 2:if(amt==0){carryOut=(v>>31)&1; return 0;} carryOut=(v>>(amt-1))&1; return v>>amt;
      default:if(amt==0){bool oc=(c.cpsr&0x20000000u)!=0; carryOut=(v>>31)&1; return (v>>1)|(oc?0x80000000u:0);} carryOut=(v>>(amt-1))&1; return (v>>amt)|(v<<(32-amt));}
  }
}
static int stepArm(Cpu& c,Bus& b){
  uint32_t pc=c.r[15];
  uint32_t insn=b.read32(&c,pc);
  c.r[15]+=4;
  // BX/BLX (register) 00010010xxxxxxxxxxxx0001xxxx
  if((insn&0x0FFFFFF0u)==0x012FFF10u){ int rm=insn&0xF; uint32_t t=getReg(c,rm); c.cpsr&=~0x20u; if(t&1){ c.cpsr|=0x20u; c.r[15]=t&~1u; } else c.r[15]=t&~3u; return 3; }
  uint32_t cond=insn>>28;
  if(!condPass(c,cond)) return 1;
  uint32_t op=(insn>>25)&7;
  if(op==5){ // B/BL
    int32_t off=(int32_t)(insn<<8)>>8; // sign-extend 24-bit
    if(insn&0x01000000u) setReg(c,14,getReg(c,15)-4);
    c.r[15]=getReg(c,15)+(off<<2); return 3;
  }
  if(op==2||op==3){ // load/store (op3 with bit4 distinguishes extra load/store + multiply space)
    if(op==3 && (insn&0x90)==0x90){ // multiply / extra load-store
      // handled below in mul/extra block
    } else {
      bool P=(insn>>24)&1,U=(insn>>22)&1,Bb=(insn>>21)&1,W=(insn>>20)&1,L=(insn>>... ) false;
      (void)P;(void)U;(void)Bb;(void)W;(void)L;
    }
  }
  (void)pc; return 1;
}
int cpuStep(Cpu& c,Bus& b,int cycles){ (void)c;(void)b;(void)cycles; return 0; }
} // namespace a3ds
