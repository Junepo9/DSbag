#include "a3ds.h"
namespace a3ds {
// Palette/OAM live in a reserved tail of the VRAM image (bus maps 0x05000000
// palette RAM and 0x07000000 OAM there). Offsets:
//  main BG pal 0x9C000, main OBJ pal 0x9C200, sub BG pal 0x9C400, sub OBJ pal 0x9C600
//  main OAM 0x9C800, sub OAM 0x9CC00
static const uint32_t PAL_OFF[2][2] = {{0x9C000,0x9C200},{0x9C400,0x9C600}};
static const uint32_t OAM_OFF[2] = {0x9C800, 0x9CC00};
static uint16_t rd16v(const Bus& b,uint32_t o){ uint16_t v; memcpy(&v,&b.vram[o],2); return v; }
static uint16_t pal555(const Bus& b,int eng,int obj,int idx){ return rd16v(b, PAL_OFF[eng][obj] + (uint32_t)(idx&0xFF)*2); }
static uint32_t ioReg(const Bus& b,int eng,uint32_t off){ return eng==0? b.io[off>>2] : b.io7[off>>2]; }
static uint16_t backdrop(const Bus& b,int eng){ return pal555(b,eng,0,0); }
void Gpu2D::reset(){ fb0.fill(0); fb1.fill(0); frameDone=false; }
void Gpu2D::render(){ renderEngine(0); renderEngine(1); frameDone=true; }
static void blendPx(const Bus& bus,int eng,int bg,int pri,uint16_t col,uint8_t* priBuf,uint16_t* out,int x,int y){
  (void)bus;(void)eng; int i=y*256+x; uint8_t cur=priBuf[i]; uint8_t want=(uint8_t)((pri<<4)|bg);
  if(col==0xFFFF) return; // transparent marker
  if(want<cur || cur==0xFF){ uint8_t o=want&0xF; if(o==0) return; out[i]=col; priBuf[i]=want; }
}
static uint8_t priBuf[256*192];
void Gpu2D::renderEngine(int eng){
  Bus& bus=*this->bus; uint16_t* out = eng==0? fb0.data(): fb1.data();
  memset(priBuf,0xFF,sizeof(priBuf));
  uint16_t bd=backdrop(bus,eng); for(int i=0;i<256*192;i++) out[i]=bd;
  uint32_t disp=ioReg(bus,eng,0x000);
  int mode=(disp>>16)&7;
  // 3D on main engine BG0 when DISPCNT bit3 set and g3d present
  if(eng==0 && (disp&8) && g3d){ memcpy(out,g3d->fb.data(),sizeof(g3d->fb)); }
  if(mode==0){
    for(int bg=0;bg<4;bg++){
      uint32_t cnt=ioReg(bus,eng,0x008+bg*2);
      int bMode=(cnt>>13)&3; int pri=(cnt>>0)&3;
      if(!((disp>>(8+bg))&1)) continue;
      int scrBase=((cnt>>13)&0x1F); (void)scrBase;
      int charBase=((cnt>>2)&0x1F)*0x4000; int palSlot=((cnt>>13)&1);
      uint32_t mapBase=((cnt>>8)&0x1F)*0x800;
      bool extPal=((cnt>>13)&1)!=0; (void)extPal;
      int hofs=(int)(ioReg(bus,eng,0x010+bg*2)&0x1FF); int vofs=(int)(ioReg(bus,eng,0x010+bg*2)>>16 &0x1FF);
      bool aff = (bMode==1);
      if(!aff){
        for(int y=0;y<192;y++){
          int sy=(y+vofs)&0x1FF; int tileY=sy>>3, fineY=sy&7;
          for(int x=0;x<256;x++){
            int sx=(x+hofs)&0x1FF; int tileX=sx>>3, fineX=sx&7;
            uint32_t mapOff=mapBase+(tileY*32+tileX)*2; if(mapOff+1>=0xA0000) continue;
            uint16_t e=rd16v(bus,mapOff); int tile=e&0x3FF; int hflip=(e>>10)&1, vflip=(e>>11)&1;
            int px=hflip?7-fineX:fineX; int py=vflip?7-fineY:fineY;
            int colMode=(cnt>>13)&1; (void)colMode; // 256-colour bit per BG handled below via pal flag bit13 approx
            uint32_t tOff=bus.vram[0] /*marker*/ + (uint32_t)(charBase + tile*32 + py*4 + (px>>1)); (void)palSlot;
            uint8_t bits=0; if(charBase+tile*32+py*4+(px>>1) < 0xA0000) bits=bus.vram[charBase+tile*32+py*4+(px>>1)];
            int pixIdx = (px&1)? (bits>>4)&0xF : bits&0xF;
            if(pixIdx==0) continue;
            uint16_t col=pal555(bus,eng,0,pixIdx + (((cnt>>13)&1)?256:0) - (((cnt>>13)&1)?256:0));
            if(((cnt>>13)&1)) col=pal555(bus,eng,0,pixIdx);
            blendPx(bus,eng,bg,pri,col,priBuf,out,x,y);
          }
        }
      } else {
        // Affine BG (mode1): BG2PA.. at 0x0020+bg*0x10 region per engine (main only exact)
        uint32_t baseOff = 0x020 + (uint32_t)bg*0x20;
        int32_t pa=(int32_t)(uint16_t)ioReg(bus,eng,baseOff+0x00);
        int32_t pb=(int32_t)(uint16_t)ioReg(bus,eng,baseOff+0x04);
        int32_t pc=(int32_t)(uint16_t)ioReg(bus,eng,baseOff+0x08);
        int32_t pd=(int32_t)(uint16_t)ioReg(bus,eng,baseOff+0x0C);
        int32_t rx=(int32_t)(uint16_t)ioReg(bus,eng,baseOff+0x10); int32_t ry=(int32_t)(uint16_t)ioReg(bus,eng,baseOff+0x14);
        (void)pc;
        for(int y=0;y<192;y++){
          int32_t sx=rx, sy=ry;
          for(int x=0;x<256;x++){
            int tx=sx>>8, ty=sy>>8;
            if(tx>=0&&tx<256&&ty>=0&&ty<192){
              uint32_t mapOff=mapBase+((ty>>3)*32+(tx>>3))*2;
              if(mapOff+1<0xA0000){ uint16_t e=rd16v(bus,mapOff); int tile=e&0x3FF; int px=tx&7, py=ty&7; uint32_t toff=(uint32_t)(charBase+tile*32+py*4+(px>>1)); uint8_t bits= toff<0xA0000? bus.vram[toff]:0; int pixIdx=(px&1)?(bits>>4)&0xF:bits&0xF; if(pixIdx){ blendPx(bus,eng,bg,pri,pal555(bus,eng,0,pixIdx),priBuf,out,x,y); } }
            }
            sx+=pa; sy+=pc;
          }
          rx+=pb; ry+=pd;
        }
      }
    }
  }
  // OBJ (sprites)
  if(disp&0x1000){
    for(int n=127;n>=0;n--){
      uint32_t o0=rd16v(bus,OAM_OFF[eng]+n*8+0); uint32_t o1=rd16v(bus,OAM_OFF[eng]+n*8+2); uint32_t o2=rd16v(bus,OAM_OFF[eng]+n*8+4);
      int shape=(o0>>14)&3; int size=(o0>>30)&3; (void)shape;
      static const uint16_t SZ[4][4]={{8,8},{16,16},{32,32},{64,64}};
      static const uint16_t SZ2[4][4]={{16,8},{32,8},{32,16},{64,32}};
      static const uint16_t SZ3[4][4]={{8,16},{8,32},{16,32},{32,64}};
      int w,h; int st=shape; if(st==0){w=SZ[size][0];h=SZ[size][1];} else if(st==1){w=SZ2[size][0];h=SZ2[size][1];} else if(st==2){w=SZ3[size][0];h=SZ3[size][1];} else continue;
      int x=o1&0x1FF; if(x>=256) x-=512; int y=o0&0xFF; if(y>=192) y-=256;
      int tileBase=(o2>>0)&0x3FF; int pri=(o2>>10)&3; int palN=(o1>>12)&0xF;
      bool hflip=((o1>>12)&1)!=0; bool vflip=((o1>>13)&1)!=0;
      // tile stride in VRAM: 32 bytes per 8x8 tile (4bpp)
      for(int sy=0;sy<h;sy++) for(int sx=0;sx<w;sx++){
        int dx=x+sx, dy=y+sy; if(dx<0||dx>=256||dy<0||dy>=192) continue;
        int tx=hflip? w-1-sx: sx; int ty=vflip? h-1-sy: sy;
        int tilesPerRow=w/8; int tileIdx=tileBase + (ty/8)*tilesPerRow + (tx/8);
        uint32_t toff=(uint32_t)(tileIdx*32 + (ty&7)*4 + ((tx&7)>>1));
        // OBJ tiles live in bank B region; view from char base 0x20000 offset image
        uint32_t phys=0x20000+toff; if(phys>=0xA0000) continue;
        uint8_t bits=bus.vram[phys]; int pixIdx=((tx&1)?(bits>>4)&0xF:bits&0xF);
        if(!pixIdx) continue;
        uint16_t col=pal555(bus,eng,1,palN*16+pixIdx);
        blendPx(bus,eng,4,pri,col,priBuf,out,dx,dy);
      }
    }
  }
  if(eng==unitDummy()){}
}
int Gpu2D::unitDummy(){ return 0; }
} // namespace a3ds
