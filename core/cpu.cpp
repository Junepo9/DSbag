#include "a3ds.h"
namespace a3ds {
int modeIndex(uint32_t m){ switch(m){case 0x13:return 1;case 0x17:return 2;case 0x1B:return 3;case 0x12:return 4;case 0x11:return 5;default:return 0;} }
static bool isFiq(uint32_t m){ return m==0x11; }
uint32_t getReg(Cpu& c,int n){
  if(n==15) return c.r[15] + (c.thumb()?2:4);
  if(n==13) return (c.mode()==0x10||c.mode()==0x1F)?c.r[13]:c.bk13[modeIndex(c.mode())];
  if(n==14) return (c.mode()==0x10||c.mode()==0x1F)?c.r[14]:c.bk14[modeIndex(c.mode())];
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
  if(isFiq(om)) for(int i=8;i<=14;i++) c.bk8[i-8]=c.r[i];
  if(isFiq(nm)) for(int i=8;i<=14;i++) c.r[i]=c.bk8[i-8];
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
static int stepArm(Cpu& c,Bus& b){
  uint32_t pc=c.r[15]; uint32_t insn=b.read32(&c,pc); c.r[15]+=4;
  if((insn&0x0FFFFFF0u)==0x012FFF10u){ doBX(c,getReg(c,insn&0xF)); return 3; }
  if(!condPass(c,insn>>28)) return 1;
  uint32_t op=(insn>>25)&7;
  if(op==5){ int32_t off=(int32_t)((insn&0xFFFFFFu)<<8)>>8; if(insn&0x01000000u) setReg(c,14,getReg(c,15)-4); c.r[15]=getReg(c,15)+(uint32_t)(off<<2); return 3; }
  if(op==7 && ((insn>>24)&1)){ setMode(c,0x13); setSPSR(c,c.cpsr); setLR(c,getReg(c,15)-4); c.cpsr|=0x80; c.cpsr&=~0x20u; c.r[15]=0x08; return 4; }
  if(op==4){ bool P=(insn>>24)&1,U=(insn>>22)&1,S=(insn>>21)&1,W=(insn>>20)&1,L=(insn>>20+0)&1; bool load=(insn>>20)&1; (void)L; load=(insn>>20)&1; int rn=(insn>>16)&0xF; uint32_t list=insn&0xFFFF; uint32_t base=getReg(c,rn); int cnt=0; for(int i=0;i<16;i++) if(list>>i&1) cnt++; uint32_t addr=base; if(!P) { addr=base; } else { addr = U ? base+4 : base-4; if(U) addr=base+4; } if(P&&!U) addr=base-4; if(!P&&U) addr=base; if(!P&&!U) addr=base; if(P&&U) addr=base+4; uint32_t start=addr; if(!U && !P) start=base-(cnt*4)+4; if(!U && P) start=base-(cnt*4); if(U && !P) start=base; if(U && P) start=base+4; uint32_t a=start; uint32_t savedPC=0; bool hasPC=false; for(int i=0;i<16;i++){ if(!(list>>i&1)) continue; if(load){ uint32_t v=b.read32(&c,a); if(i==15){ savedPC=v; hasPC=true; } else setReg(c,i,v); } else { uint32_t v=(i==15)? getReg(c,15)+4 : getReg(c,i); b.write32(&c,a,v); } a+=4; } if(W){ uint32_t nb = U ? base+(cnt*4) : base-(cnt*4); setReg(c,rn,nb); } if(load&&S&&hasPC){ c.cpsr=getSPSR(c); } if(hasPC){ doBX(c,savedPC); } if(S&&P&&list&0x8000){} return 3+cnt; }
  if(op==2||op==3){
    if(op==3 && ((insn>>4)&0xF)==9){ // MUL/MLA: cond 0000xxS Rd Rn Rs 1001 Rm
      int rd=(insn>>16)&0xF, rn=(insn>>12)&0xF, rs=(insn>>8)&0xF, rm=insn&0xF; bool acc=(insn>>21)&1, S=(insn>>20)&1;
      uint32_t res=getReg(c,rm)*getReg(c,rs); if(acc) res+=getReg(c,rn); setReg(c,rd,res); if(S) setNZ(c,res); return 4;
    }
    if(op==3 && ((insn>>7)&1) && ((insn>>4)&1) && !(insn&0x10)){ // extra load/store halfword/signed
      bool P=(insn>>24)&1,U=(insn>>22)&1,W=(insn>>20)&1,L=(insn>>20)&1; L=(insn>>20)&1; bool sh=(insn>>5)&1; bool sign=(insn>>6)&1; (void)sh;
      int rd=(insn>>12)&0xF, rn=(insn>>16)&0xF;
      bool immOff=(insn>>22)&1; uint32_t off; if(immOff) off=((insn>>4)&0xF0)|(insn&0xF); else off=getReg(c,insn&0xF);
      uint32_t base=getReg(c,rn); uint32_t addr=base; if(P) addr=U? base+off: base-off; else addr=U? base+off: base-off;
      uint32_t cls=(insn>>5)&3;
      if(L){ uint32_t v=0; if(cls==1) v=b.read16(&c,addr&~1u); else if(cls==2) v=(uint32_t)(int8_t)b.read8(&c,addr); else v=(uint32_t)(int16_t)b.read16(&c,addr&~1u); if(cls==3) v=(uint32_t)(int8_t)b.read8(&c,addr); setReg(c,rd,v); }
      else { if(cls==1) b.write16(&c,addr&~1u,(uint16_t)getReg(c,rd)); else if(((insn>>5)&3)==0) b.write8(&c,addr,(uint8_t)getReg(c,rd)); else b.write16(&c,addr,(uint16_t)getReg(c,rd)); }
      if(W&&P) setReg(c,rn,addr); if(!P) setReg(c,rn,addr); if(P&&W) setReg(c,rn,addr);
      return 3;
    }
    // word/byte load-store
    bool P=(insn>>24)&1,U=(insn>>22)&1,Bb=(insn>>21)&1,W=(insn>>20)&1,L=(insn>>20)&1; L=(insn>>20)&1;
    int rn=(insn>>16)&0xF, rd=(insn>>12)&0xF;
    bool carry=false; uint32_t off=shifter(c,insn,carry);
    uint32_t base=getReg(c,rn); uint32_t addr= P ? (uint32_t)(U? base+off: base-off) : base;
    if(L){ uint32_t v = Bb? b.read8(&c,addr) : b.read32(&c,addr); if(rd==15) doBX(c,v); else setReg(c,rd,v); }
    else { uint32_t v=getReg(c,rd); if(Bb) b.write8(&c,addr,(uint8_t)v); else b.write32(&c,addr,v); }
    if(W) setReg(c,rn,addr); if(!P) setReg(c,rn,U? base+off: base-off);
    return 3;
  }
  if(op==6){ // MRS/MSR + coprocessor space (simplified)
    if((insn&0x0FB00000u)==0x01000000u){ bool R=(insn>>22)&1; int rd=(insn>>12)&0xF; setReg(c,rd, R? getSPSR(c): c.cpsr); return 1; }
    if((insn&0x0FB00000u)==0x01200000u){ bool R=(insn>>22)&1; bool carry=false; uint32_t v=shifter(c,insn,carry); uint32_t mask=0; if(insn&0x10000) mask|=0xF0000000u; if(insn&0x20000) mask|=0x0F000000u; if(insn&0x40000) mask|=0x00FF0000u; if(insn&0x80000) mask|=0x0000FF00u; if(R){ uint32_t nv=(getSPSR(c)&~mask)|(v&mask); setSPSR(c,nv); } else { c.cpsr=(c.cpsr&~mask)|(v&mask); } return 1; }
    return 1;
  }
  if(op==7){ return 1; }
  // data processing op 0/1
  { uint32_t opc=(insn>>21)&0xF; bool S=(insn>>20)&1; int rn=(insn>>16)&0xF, rd=(insn>>12)&0xF;
    bool carry=false; uint32_t operand2=shifter(c,insn,carry); uint32_t a=getReg(c,rn); uint32_t res=0; bool setFlags=false;
    switch(opc){case 0:res=a&operand2;break;case 1:res=a^operand2;break;case 2:res=a-operand2; setFlags=true; break;case 3:res=operand2-a; setFlags=true; break;case 4:res=a+operand2; setFlags=true; break;case 5:res=a+operand2+((c.cpsr&0x20000000u)?1:0); setFlags=true; break;case 6:res=a-operand2-((c.cpsr&0x20000000u)?0:1); setFlags=true; break;case 7:res=operand2-a-((c.cpsr&0x20000000u)?0:1); setFlags=true; break;case 8:res=a&operand2; setFlags=true; break;case 9:res=a^operand2; setFlags=true; break;case 10:res=a-operand2; setFlags=true; break;case 11:res=operand2-a; setFlags=true; break;case 12:res=operand2; break;case 13:res=a&operand2; setFlags=true; break;case 14:res=operand2; break;default:res=!operand2; break;}
    // correct ops per ARM: 0 AND,1 EOR,2 SUB,3 RSB,4 ADD,5 ADC,6 SBC,7 RSC,8 TST,9 TEQ,10 CMP,11 CMN,12 ORR,13 MOV,14 BIC,15 MVN
    if(opc==12) res=a|operand2; if(opc==13) res=operand2; if(opc==14) res=a&~operand2; if(opc==15) res=~operand2;
    if(opc==2||opc==10){ bool ov=((a^operand2)&0x80000000u)&&(((a-operand2)^a)&0x80000000u); if(S||opc==10) setNZCV(c,res, a>=operand2, ov); }
    else if(opc==3||opc==11){ bool ov=((operand2^a)&0x80000000u)&&(((operand2-a)^operand2)&0x80000000u); if(S||opc==11) setNZCV(c,res, operand2>=a, ov); }
    else if(opc==4||opc==5||opc==7){ uint64_t full=(uint64_t)a+operand2+((opc==5&&(c.cpsr&0x20000000u))?1:0); if(opc==7) full=(uint64_t)operand2-a-((c.cpsr&0x20000000u)?0:1); res=(uint32_t)full; bool cy=(full>>32)!=0; bool ov=(((a^res)&(operand2^res))&0x80000000u)!=0; if(S) setNZCV(c,res,cy,ov); }
    else if(opc==6){ uint32_t sub=a-operand2-((c.cpsr&0x20000000u)?0:1); res=sub; if(S) setNZCV(c,res, a>=operand2+((c.cpsr&0x20000000u)?0:1), ((a^operand2)&0x80000000u)&&(((sub^a)&0x80000000u))); }
    else if(opc==0||opc==1||opc==12||opc==13||opc==14||opc==15){ if(S){ bool oldV=c.cpsr&0x10000000u; setNZC(c,res,carry); if(oldV) c.cpsr|=0x10000000u; } }
    if(opc==8||opc==9||opc==10||opc==11){ if(opc==8||opc==9){ bool oldV=c.cpsr&0x10000000u; setNZC(c,res,carry); if(oldV)c.cpsr|=0x10000000u; } return 1; }
    setFlags=setFlags; (void)setFlags;
    if(rd==15){ uint32_t t=res; if(S){ c.cpsr=getSPSR(c); } doBX(c,t); return 3; }
    setReg(c,rd,res); return 1;
  }
}
static int stepThumb(Cpu& c,Bus& b){
  uint32_t pc=c.r[15]; uint16_t t=(uint16_t)b.read16(&c,pc); c.r[15]+=2;
  if(t<0x2000){ // shift immediate: 000xx imm5 Rm Rd (MOVS/LSLS/LSRS/ASRS)
    int type=(t>>11)&3; int imm=(t>>6)&0x1F; int rm=(t>>3)&7, rd=t&7;
    uint32_t v=getReg(c,rm), res=0; bool cy=(c.cpsr&0x20000000u)!=0;
    if(type==0){ if(imm==0){res=v;cy=(v>>31)!=0;} else {cy=(v>>(32-imm))&1;res=v<<imm;} }
    else if(type==1){ if(imm==0) imm=32; cy=(v>>(imm-1))&1; res=v>>imm; if(imm==32) res=0; }
    else { if(imm==0){cy=(v>>31)&1;res=(int32_t)v<0?0xFFFFFFFFu:0;} else {cy=(v>>(imm-1))&1;res=(uint32_t)((int32_t)v>>imm);} }
    setReg(c,rd,res); setNZC(c,res,cy); return 1;
  }
  if(t<0x4000){ // subtract/add immediate 001xx
    int opc=(t>>11)&3; int rd=(t>>8)&7; uint32_t imm=(t)&0xFF; uint32_t a=getReg(c,rd); uint32_t res=0; bool cy=false;
    if(opc==2){ res=a+imm; cy=(res<a); } else if(opc==3){ res=a-imm; cy=(a>=imm); } else if(opc==0){ res=imm; } else { res=imm; }
    if(opc==0) res=imm; setReg(c,rd,res); setNZ(c,res); if(opc==2||opc==3){ c.cpsr&=~0x20000000u; if(cy)c.cpsr|=0x20000000u; } return 1;
  }
  if(t<0x4400){ // ALU reg 010000
    int opc=(t>>6)&0xF; int rm=(t>>3)&7, rd=t&7; if(t&0x80) rd|=8; if(t&0x40) rm|=8;
    uint32_t a=getReg(c,rd), bv=getReg(c,rm); uint32_t res=0;
    switch(opc){case 0:res=a&bv;break;case 1:res=a^bv;break;case 2:res=a-bv;break;case 3:res=bv-a;break;case 4:res=a+bv;break;case 5:res=a+bv+((c.cpsr&0x20000000u)?1:0);break;case 6:res=a-bv-((c.cpsr&0x20000000u)?0:1);break;case 7:res=bv-a-((c.cpsr&0x20000000u)?0:1);break;case 8:res=a&bv;setNZ(c,res);return 1;case 9:res=a^bv;setNZ(c,res);return 1;case 10:res=a-bv;setNZ(c,res);return 1;case 11:res=a+bv;setNZ(c,res);return 1;case 12:res=a&bv;break;case 13:res=bv;break;case 14:res=a&~bv;break;default:res=~bv;break;}
    if(opc==2||opc==10){} if(rd==15){ doBX(c,res); return 3; } setReg(c,rd,res); setNZ(c,res); return 1;
  }
  if(t<0x4800){ // hi-reg ops 010001
    int opc=(t>>8)&3; int rm=(t>>3)&0xF, rd=t&7; if(t&0x80) rd|=8;
    if(opc==0) setReg(c,rd,getReg(c,rd)+getReg(c,rm));
    else if(opc==1) setReg(c,rd,getReg(c,rm));
    else if(opc==2) doBX(c,getReg(c,rm));
    if(rd==15&&opc!=2){} if(opc==2) return 3; if(rd==15) return 3; return 1;
  }
  if(t<0x5000){ int rd=(t>>8)&7; uint32_t imm=(t&0xFF)*4; uint32_t cur = (t>>11)&1? getReg(c,13): getReg(c,rd); setReg(c,rd,cur+imm); return 1; }
  if(t<0x6000){ bool L=(t>>11)&1; int rm=(t>>6)&7, rb=(t>>3)&7, rd=t&7; uint32_t addr=getReg(c,rb)+(rm*4); if(L) setReg(c,rd,b.read32(&c,addr)); else b.write32(&c,addr,getReg(c,rd)); return 2; }
  if(t<0x7000){ bool L=(t>>11)&1; int imm=((t>>6)&0x1F)*4; int rb=(t>>3)&7, rd=t&7; uint32_t addr=getReg(c,rb)+imm; if(L) setReg(c,rd,b.read32(&c,addr)); else b.write32(&c,addr,getReg(c,rd)); return 2; }
  if(t<0x8000){ bool B=(t>>12)&1; bool L=(t>>11)&1; int imm=((t>>6)&0x1F); int rb=(t>>3)&7, rd=t&7; uint32_t addr=getReg(c,rb)+imm; if(B){ if(L) setReg(c,rd,b.read8(&c,addr)); else b.write8(&c,addr,(uint8_t)getReg(c,rd)); } else { if(L) setReg(c,rd,b.read16(&c,addr)); else b.write16(&c,addr,(uint16_t)getReg(c,rd)); } return 2; }
  if(t<0x9000){ bool L=(t>>11)&1; int rd=(t>>8)&7; uint32_t addr=getReg(c,13)+((t&0xFF)*4); if(L) setReg(c,rd,b.read32(&c,addr)); else b.write32(&c,addr,getReg(c,rd)); return 2; }
  if(t<0xA000){ bool sp=(t>>11)&1; int rd=(t>>8)&7; uint32_t base= sp? getReg(c,13) : (getReg(c,15)+ (pc&~3u)) ; if(sp) base=getReg(c,13); else base=( (pc+4)&~3u ); setReg(c,rd, base+((t&0xFF)*4)); return 1; }
  if(t<0xB000){ // misc: add/sub SP, push/pop, svc, bkpt
    if((t&0xFF00)==0xB000){ bool sub=(t>>7)&1; setReg(c,13, getReg(c,13) + (sub? -((t&0x7F)*4): ((t&0x7F)*4))); return 1; }
    if((t&0xFE00)==0xB400){ bool M=(t>>8)&1; uint32_t sp=getReg(c,13)-4; int cnt=0; for(int i=0;i<8;i++){ if(t>>i&1){ b.write32(&c,sp,getReg(c,i)); sp-=4; cnt++; } } if(M){ b.write32(&c,sp,getReg(c,14)); sp-=4; } setReg(c,13,sp); return 2+cnt; }
    if((t&0xFE00)==0xBC00){ bool P=(t>>8)&1; uint32_t sp=getReg(c,13); uint32_t pcv=0; bool has=false; for(int i=7;i>=0;i--){ if(t>>i&1){ sp+=4; setReg(c,i,b.read32(&c,sp)); } } if(P){ sp+=4; pcv=b.read32(&c,sp); has=true; } setReg(c,13,sp); if(has) doBX(c,pcv); return 3; }
    if((t&0xFF00)==0xDF00){ // SVC
      setMode(c,0x13); setSPSR(c,c.cpsr); setLR(c,getReg(c,15)); c.cpsr|=0x80; c.cpsr&=~0x20u; c.r[15]=0x08; return 4; }
    return 1;
  }
  if(t<0xC000){ bool L=(t>>11)&1; int rb=(t>>8)&7; uint32_t addr=getReg(c,rb); int cnt=0; if(L){ for(int i=0;i<8;i++) if(t>>i&1){ setReg(c,i,b.read32(&c,addr)); addr+=4; cnt++; } setReg(c,rb,addr); } else { for(int i=0;i<8;i++) if(t>>i&1){ b.write32(&c,addr,getReg(c,i)); addr+=4; cnt++; } setReg(c,rb,addr); } return 2+cnt; }
  if(t<0xE000){ uint32_t cond=(t>>8)&0xF; if(condTouch(cond,c)) { int32_t off=(int8_t)(t&0xFF); c.r[15]= ( (pc+4)&~3u ) + (off<<1); return 3; } return 1; }
  if(t<0xF800){ int32_t off=(int32_t)(((t&0x7FF)<<21)>>21); c.r[15]= ((pc+4)&~3u) + (off<<1); return 3; }
  // BL/BLX prefix
  { uint32_t hi=t&0x7FF; uint16_t t2=(uint16_t)b.read16(&c,pc+2); c.r[15]+=2;
    int32_t off = (int32_t)((hi<<12)) ; if(hi&0x400) off|=(int32_t)0xFFFFF000u; // simplified
    int32_t off2 = t2&0x7FF; uint32_t target = ((pc+4)&~3u) + (off<<1) + (off2<<1);
    if(hi&0x800){ setReg(c,14, ((pc+4)&~1u)|1); c.r[15]=target&~3u; c.cpsr&=~0x20u; } else { setReg(c,14, ((pc+4)&~1u)|1); c.cpsr|=0x20u; c.r[15]=target&~1u; }
    return 3; }
}
static bool condTouch(uint32_t cond,Cpu& c){ bool N=c.cpsr&0x80000000u,Z=c.cpsr&0x40000000u,C=c.cpsr&0x20000000u,V=c.cpsr&0x10000000u; switch(cond){case 0:return Z;case 1:return !Z;case 2:return C;case 3:return !C;case 4:return N;case 5:return !N;case 6:return V;case 7:return !V;case 8:return C&&!Z;case 9:return !C||Z;case 10:return N==V;case 11:return N!=V;case 12:return !Z&&(N==V);case 13:return Z||(N!=V);case 14:return false;default:return true;} }
int cpuStep(Cpu& c,Bus& b,int cycles){
  if(cycles<=0) return 0; int used=0; int guard=0;
  while(used<cycles && guard++<2000000){ int n = c.thumb()? stepThumb(c,b): stepArm(c,b); if(n<=0) n=1; used+=n; c.cycles+=n; }
  return used;
}
} // namespace a3ds
