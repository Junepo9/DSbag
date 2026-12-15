#include "dsbag.h"
#include <cstdio>
#include <fstream>
#include <algorithm>
namespace dsbag {
static uint32_t rd32le(const uint8_t*p,size_t o){ uint32_t v=0; memcpy(&v,p+o,4); return v; }
System::System(){ bus.cpu9=&cpu9; bus.cpu7=&cpu7; bus.g3d=&g3d; gpu.bus=&bus; gpu.g3d=&g3d; g3d.bus=&bus; }
bool System::loadRom(const std::string& path){ std::ifstream f(path,std::ios::binary); if(!f) return false; f.seekg(0,std::ios::end); std::streamoff end=f.tellg(); if(end<0) return false; size_t n=(size_t)end; f.seekg(0); bus.rom.resize(n); if(n&&!f.read((char*)bus.rom.data(),n)) return false; reset(); return true; }
bool System::loadRomMemory(const void* d,size_t n){ const uint8_t*p=(const uint8_t*)d; bus.rom.assign(p,p+n); reset(); return true; }
void System::reset(){
  cpu9=Cpu{}; cpu7=Cpu{};
  bus.mainRam.fill(0); bus.wram.fill(0); bus.iwram.fill(0); bus.vram.fill(0); bus.io.fill(0); bus.io7.fill(0);
  bus.itcm.fill(0); bus.dtcm.fill(0); bus.keyHeld=0; bus.powerDown=false; bus.wramShare=2; bus.vcount=0;
  for(auto&t:bus.t9) t=Bus::Timer{}; for(auto&t:bus.t7) t=Bus::Timer{};
  gpu.reset(); g3d.reset();
  uint32_t romMask=0xFFFFFFFFu; if(bus.rom.size()>4){ size_t sz=1; while(sz<bus.rom.size()) sz<<=1; romMask=(uint32_t)(sz-1); } bus.romMask=romMask;
  uint32_t a9entry=0x02000000, a9ram=0x02000000, a9size=0, a7entry=0x03800000, a7ram=0x03800000, a7size=0;
  if(bus.rom.size()>=0xC0){ a9entry=rd32le(bus.rom.data(),0x24); a9ram=rd32le(bus.rom.data(),0x28); a9size=rd32le(bus.rom.data(),0x2C); a7entry=rd32le(bus.rom.data(),0x30); a7ram=rd32le(bus.rom.data(),0x34); a7size=rd32le(bus.rom.data(),0x38); }
  if(a9size&&a9ram>=0x02000000&&a9ram<0x02400000){ size_t off=0x4000; uint32_t dst=a9ram-0x02000000; size_t avail=0x400000-dst; size_t cnt=(size_t)std::min<uint32_t>(a9size,(uint32_t)std::min(avail, bus.rom.size()>off? bus.rom.size()-off:0)); if(cnt) memcpy(&bus.mainRam[dst],&bus.rom[off],cnt); }
  if(a7size&&a7ram>=0x03800000){ size_t off=0x4000+(size_t)a9size; uint32_t dst=a7ram-0x03800000; size_t avail=0x10000-(dst&0xFFFF); size_t cnt=(size_t)std::min<uint32_t>(a7size,(uint32_t)std::min(avail, bus.rom.size()>off? bus.rom.size()-off:0)); if(cnt) memcpy(&bus.iwram[dst&0xFFFF],&bus.rom[off],cnt); }
  cpu9.cpsr=0x13; setSP(cpu9,0x03007F00); cpu9.r[15]=(a9entry&~3u); if(a9entry&1){ cpu9.cpsr|=0x20; cpu9.r[15]=a9entry&~1u; }
  cpu7.cpsr=0x13; setSP(cpu7,0x0380FF00); cpu7.r[15]=(a7entry&~3u); if(a7entry&1){ cpu7.cpsr|=0x20; cpu7.r[15]=a7entry&~1u; }
  bus.cpu9=&cpu9; bus.cpu7=&cpu7; bus.g3d=&g3d; gpu.bus=&bus; gpu.g3d=&g3d; g3d.bus=&bus;
}
void System::runFrame(){
  const int total=(int)CYCLES_PER_FRAME; int step=13964; int done=0;
  while(done<total){ int u9=cpuStep(cpu9,bus,step); int u7=cpuStep(cpu7,bus,step/2); bus.tickTimers(u9,true); bus.tickTimers(u7,false); bus.serviceIrq(cpu9,true); bus.serviceIrq(cpu7,false); bus.vcount=(uint16_t)((bus.vcount+1)%263); bus.io[0x004>>2]=(uint32_t)bus.vcount; bus.io7[0x004>>2]=(uint32_t)bus.vcount; if(bus.vcount>=192) bus.raiseIrq(true,0); done+=std::max(u9,1); }
  gpu.render();
}
bool writePPM(const char* path,const uint16_t* fb256x192,bool sub){
  (void)sub; FILE*f=fopen(path,"wb"); if(!f) return false;
  fprintf(f,"P6\n256 384\n255\n");
  for(int y=0;y<192;y++) for(int x=0;x<256;x++){ uint16_t v=fb256x192[y*256+x]; uint8_t rgb[3]={(uint8_t)((v&31)<<3),(uint8_t)(((v>>5)&31)<<3),(uint8_t)(((v>>10)&31)<<3)}; fwrite(rgb,1,3,f); }
  for(int y=0;y<192;y++) for(int x=0;x<256;x++){ uint8_t rgb[3]={0,0,0}; fwrite(rgb,1,3,f); }
  fclose(f); return true;
}
} // namespace dsbag
