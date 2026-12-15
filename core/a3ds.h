#pragma once
// a3ds - tiny Nintendo DS emulator core for very low-end devices (Redmi A3 class).
// Pure C++17, zero dependencies. See README.md for design + roadmap.
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <array>
#include <vector>
#include <string>
namespace a3ds {
struct Bus;
struct Gpu3D;
struct Cpu {
  uint32_t r[16]{};
  uint32_t cpsr = 0xD3;
  uint32_t spsr[6]{};              // USR SVC ABT UND IRQ FIQ (index: mode>>3 clamped)
  uint32_t bk13[6]{}, bk14[6]{};   // banked SP/LR per mode
  uint32_t bk8[7]{};               // FIQ banked r8..r14
  uint64_t cycles = 0;
  std::vector<uint32_t> cache;     // predecode cache (cpu.cpp)
  std::array<uint8_t, 1 << 20> tag{}; // valid tags, cleared on write
  bool thumb() const { return (cpsr >> 5) & 1u; }
  uint32_t mode() const { return cpsr & 0x1Fu; }
};
int modeIndex(uint32_t m);
void setMode(Cpu& c, uint32_t nm);
uint32_t getSP(Cpu& c); void setSP(Cpu& c, uint32_t v);
uint32_t getLR(Cpu& c); void setLR(Cpu& c, uint32_t v);
uint32_t getSPSR(Cpu& c); void setSPSR(Cpu& c, uint32_t v);
uint32_t getReg(Cpu& c, int n); void setReg(Cpu& c, int n, uint32_t v);

enum Key : uint16_t { KEY_A=1<<0, KEY_B=1<<1, KEY_SELECT=1<<2, KEY_START=1<<3,
  KEY_RIGHT=1<<4, KEY_LEFT=1<<5, KEY_UP=1<<6, KEY_DOWN=1<<7,
  KEY_R=1<<8, KEY_L=1<<9, KEY_X=1<<10, KEY_Y=1<<11, KEY_TOUCH=1<<12 };

struct Bus {
  Cpu *cpu9 = nullptr, *cpu7 = nullptr;
  Gpu3D* g3d = nullptr;
  void (*g3dHook)(Bus*, uint32_t, uint32_t) = nullptr;
  std::array<uint8_t,0x4000> itcm{}, dtcm{};
  std::array<uint8_t,0x400000> mainRam{};
  std::array<uint8_t,0x10000> wram{}, iwram{};
  std::array<uint32_t,0x600> io{}, io7{};
  std::array<uint8_t,0xA0000> vram{};
  std::vector<uint8_t> rom;
  uint32_t romMask = 0;
  uint8_t rtcReg = 0;
  uint32_t rtcCmd = 0;
  uint16_t keyHeld = 0;
  int16_t touchX = 0, touchY = 0;
  bool powerDown = false;
  struct Timer { uint16_t cnt=0, reload=0; uint8_t ctrl=0; uint32_t pre=0, acc=0; };
  Timer t9[4]{}, t7[4]{};
  uint32_t ipcSync = 0;
  uint8_t wramShare = 2;
  uint16_t busKey() const { return keyHeld; }
  uint32_t rtcRead();
  uint8_t* vramPtr(uint32_t addr);
  const uint8_t* vramPtrC(uint32_t addr) const { return const_cast<Bus*>(this)->vramPtr(addr); }
  uint8_t  read8(Cpu* c, uint32_t a); uint16_t read16(Cpu* c, uint32_t a); uint32_t read32(Cpu* c, uint32_t a);
  void write8(Cpu* c, uint32_t a, uint8_t v); void write16(Cpu* c, uint32_t a, uint16_t v); void write32(Cpu* c, uint32_t a, uint32_t v);
  uint32_t ioRead32(Cpu* c, uint32_t off); void ioWrite32(Cpu* c, uint32_t off, uint32_t v);
  void tickTimers(int cyc, bool is9); void raiseIrq(bool is9, int bit);
  void serviceIrq(Cpu& c, bool is9);
};

struct Gpu2D {
  Bus* bus = nullptr; Gpu3D* g3d = nullptr;
  std::array<uint16_t,256*192> fb0{}, fb1{};
  bool frameDone = false;
  void reset();
  void renderEngine(int eng);
  void render();
};

struct Gpu3D {
  Bus* bus = nullptr;
  std::array<uint32_t,0x1000> geom{};
  std::array<uint32_t,0x400> io{};
  std::array<uint16_t,256*192> fb{};
  std::array<uint16_t,256*192> depth{};
  float proj[16]{}, clip[16]{};
  float posMtx[16]{}, vecMtx[16]{};
  float stackPos[32][16]{}, stackVec[32][16]{};
  int mode = 0, spPos = 0, spVec = 0, spClip = 0;
  float stackClip[32][16]{};
  struct Vert { float x=0,y=0,z=0,w=1; uint16_t col=0x7FFF; };
  struct Tri { Vert v[3]; };
  std::vector<Tri> pending;
  Vert cur{};
  Vert vbuf[1024]{}; int vcount = 0;
  int primMode = 0; bool inPrim = false; uint16_t polyCol = 0x7FFF;
  uint32_t fifoCnt = 0;
  int gxState = 0; uint32_t gxCmd = 0; int gxParamsLeft = 0; uint32_t gxParams[16]{}; int gxGot = 0;
  bool gxError = false;
  void reset();
  void writeReg(uint32_t off, uint32_t v); // off = IO offset (0x400-based GX area handled by bus)
  void gxFifoWrite(uint32_t v);
  void gxExecute(uint32_t cmd, const uint32_t* p, int n);
  void pushVert(float x, float y, float z);
  void flushPrim();
  void render();
  void swap();
};

struct System {
  Bus bus; Cpu cpu9, cpu7; Gpu2D gpu; Gpu3D g3d;
  static constexpr uint64_t CYCLES_PER_FRAME = 33513921ULL / 60;
  System();
  bool loadRom(const std::string& path);
  bool loadRomMemory(const void* d, size_t n);
  void reset();
  void runFrame();
  void setKeys(uint16_t h) { bus.keyHeld = h; }
  void setTouch(int16_t x, int16_t y, bool dn) { bus.touchX=x; bus.touchY=y; if(dn) bus.keyHeld|=KEY_TOUCH; else bus.keyHeld&=~(uint16_t)KEY_TOUCH; }
  const uint16_t* framebuffer() const { return gpu.fb0.data(); }
  const uint16_t* subFramebuffer() const { return gpu.fb1.data(); }
  bool frameReady() const { return gpu.frameDone; }
  void clearFrameReady() { gpu.frameDone = false; }
};
int cpuStep(Cpu& c, Bus& b, int cycles);
bool writePPM(const char* path, const uint16_t* fb, bool sub);
} // namespace a3ds
