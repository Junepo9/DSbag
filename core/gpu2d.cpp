#include "a3ds.h"
namespace a3ds {
static const uint32_t PAL_OFF[2][2] = {{0x9C000,0x9C200},{0x9C400,0x9C600}};
static const uint32_t OAM_OFF[2] = {0x9C800, 0x9CC00};
static uint16_t rd16v(const Bus& b,uint32_t o){ uint16_t v=0; if(o+1<0xA0000) memcpy(&v,&b.vram[o],2); return v; }
static uint16_t pal555(const Bus& b,int eng,int obj,int idx){ return rd16v(b, PAL_OFF[eng][obj] + (uint32_t)(idx&0x3FF)*2); }
static uint32_t ioReg(const Bus& b,int eng,uint32_t off){ return eng==0? b.io[(off>>2)&0x3FF] : b.io7[(off>>2)&0x3FF]; }
static uint8_t priBuf[256*192];
static void blendPx(int bg,int pri,uint16_t col,uint16_t* out,int x,int y){
  if(col==0xFFFF) return; int i=y*256+x; uint8_t want=(uint8_t)((pri<<4)|bg); uint8_t cur=priBuf[i];
  if(cur==0xFF || want<cur){ out[i]=col; priBuf[i]=want; }
}
void Gpu2D::reset(){ fb0.fill(0); fb1.fill(0); frameDone=false; }
void Gpu2D::render(){ renderEngine(0); renderEngine(1); frameDone=true; }
void Gpu2D::renderEngine(int eng){
  if(!bus) return;
  Bus& b=*this->bus; uint16_t* out = eng==0? fb0.data(): fb1.data();
  memset(priBuf,0xFF,sizeof(priBuf));
  uint16_t bd=pal555(b,eng,0,0); for(int i=0;i<256*192;i++) out[i]=bd;
  uint32_t disp=ioReg(b,eng,0x000); int mode=(int)((disp>>16)&7);
  if(eng==0 && (disp&8) && g3d){ memcpy(out,g3d->fb.data(),sizeof(g3d->fb)); memset(priBuf,0,sizeof(priBuf)); }
  if(mode==0||mode==1||mode==2){
    for(int bg=3;bg>=0;bg--){
      uint32_t cnt=ioReg(b,eng,0x008+(uint32_t)bg*2);
      if(mode==0 && !((disp>>(8+bg))&1)) continue;
      if(mode==1 && bg>2) continue; if(mode==2 && bg<2) continue;
      int pri=(int)(cnt&3);
      int charBase=(int)(((cnt>>2)&0x1F)*0x4000);
      uint32_t mapBase=(uint32_t)(((cnt>>8)&0x1F)*0x800);
      int pal256 = (int)((cnt>>13)&1); // bit13: 256-colour (text) / extended palette flag approx
      int hofs=(int)(ioReg(b,eng,0x010+(uint32_t)bg*2)&0x1FF);
      int vofs=(int)((ioReg(b,eng,0x010+(uint32_t)bg*2)>>16)&0x1FF);
      bool aff = ((cnt>>13)&3)==1;
      if(!aff && !pal256){
        for(int y=0;y<192;y++){ int sy=(y+vofs)&0x1FF; int tileY=sy>>3, fineY=sy&7;
          for(int x=0;x<256;x++){ int sx=(x+hofs)&0x1FF; int tileX=sx>>3, fineX=sx&7;
            uint32_t mapOff=mapBase+(uint32_t)(tileY*32+tileX)*2; if(mapOff+1>=0xA0000) continue;
            uint16_t e=rd16v(b,mapOff); int tile=e&0x3FF; int palBank=(e>>12)&0xF;
            int px=((e>>10)&1)?7-fineX:fineX; int py=((e>>11)&1)?7-fineY:fineY;
            uint32_t toff=(uint32_t)(charBase + tile*32 + py*4 + (px>>1)); if(toff>=0xA0000) continue;
            uint8_t bits=b.vram[toff]; int pixIdx=(px&1)? ((bits>>4)&0xF) : (bits&0xF); if(!pixIdx) continue;
            blendPx(bg,pri,pal555(b,eng,0,palBank*16+pixIdx),out,x,y);
          } }
      } else if(!aff && pal256){
        // 256-colour text: tile = 64 bytes (8x8x8bpp), palette index 0..255 direct
        for(int y=0;y<192;y++){ int sy=(y+vofs)&0x1FF; int tileY=sy>>3, fineY=sy&7;
          for(int x=0;x<256;x++){ int sx=(x+hofs)&0x1FF; int tileX=sx>>3, fineX=sx&7;
            uint32_t mapOff=mapBase+(uint32_t)(tileY*32+tileX)*2; if(mapOff+1>=0xA0000) continue;
            uint16_t e=rd16v(b,mapOff); int tile=e&0x3FF;
            int px=((e>>10)&1)?7-fineX:fineX; int py=((e>>11)&1)?7-fineY:fineY;
            uint32_t toff=(uint32_t)(charBase + tile*64 + py*8 + px); if(toff>=0xA0000) continue;
            uint8_t pixIdx=b.vram[toff]; if(!pixIdx) continue;
            blendPx(bg,pri,pal555(b,eng,0,pixIdx),out,x,y);
          } }
      } else {
        uint32_t ba=0x020+(uint32_t)bg*0x20;
        auto hreg=[&](uint32_t off)->int32_t{ uint32_t w=ioReg(b,eng,off&~2u); return (int32_t)(uint16_t)((off&2)? (w>>16): (w&0xFFFFu)); };
        int32_t pa=hreg(ba+0x00), pb=hreg(ba+0x04), pcv=hreg(ba+0x08), pd=hreg(ba+0x0C);
        int32_t rx=hreg(ba+0x10), ry=hreg(ba+0x14);
        for(int y=0;y<192;y++){ int32_t sx=rx, sy=ry;
          for(int x=0;x<256;x++){ int tx=sx>>8, ty=sy>>8;
            if(tx>=0&&tx<256&&ty>=0&&ty<192){ uint32_t mapOff=mapBase+(uint32_t)(((ty>>3)*32+(tx>>3)))*2; if(mapOff+1<0xA0000){ uint16_t e=rd16v(b,mapOff); int tile=e&0x3FF; int px=tx&7, py=ty&7; uint32_t toff=(uint32_t)(charBase+tile*32+py*4+(px>>1)); uint8_t bits= toff<0xA0000? b.vram[toff]:0; int pixIdx=(px&1)?((bits>>4)&0xF):(bits&0xF); if(pixIdx){ int palBank=(e>>12)&0xF; blendPx(bg,pri,pal555(b,eng,0,palBank*16+pixIdx),out,x,y); } } }
            sx+=pa; sy+=pcv; }
          rx+=pb; ry+=pd; }
      }
    }
  }
  if(disp&0x1000){
    for(int n=127;n>=0;n--){
      uint32_t o0=rd16v(b,OAM_OFF[eng]+(uint32_t)n*8+0); uint32_t o1=rd16v(b,OAM_OFF[eng]+(uint32_t)n*8+2); uint32_t o2=rd16v(b,OAM_OFF[eng]+(uint32_t)n*8+4);
      int shape=(o0>>14)&3; int size=(o0>>30)&3; if(shape==3) continue;
      static const uint16_t SZ[4][4]={{8,8},{16,16},{32,32},{64,64}};
      static const uint16_t SZ2[4][4]={{16,8},{32,8},{32,16},{64,32}};
      static const uint16_t SZ3[4][4]={{8,16},{8,32},{16,32},{32,64}};
      int w,h; if(shape==0){w=SZ[size][0];h=SZ[size][1];} else if(shape==1){w=SZ2[size][0];h=SZ2[size][1];} else {w=SZ3[size][0];h=SZ3[size][1];}
      int x=(int)(o1&0x1FF); if(x>=256) x-=512; int y=(int)(o0&0xFF); if(y>=192) y-=256;
      int tileBase=(int)(o2&0x3FF); int pri=(int)((o2>>10)&3); int palN=(int)((o1>>12)&0xF);
      bool hflip=((o1>>12)&1)!=0; bool vflip=((o1>>13)&1)!=0;
      for(int syv=0;syv<h;syv++) for(int sxv=0;sxv<w;sxv++){ int dx=x+sxv, dy=y+syv; if(dx<0||dx>=256||dy<0||dy>=192) continue; int tx=hflip? w-1-sxv: sxv; int ty=vflip? h-1-syv: syv; int tileIdx=tileBase+(ty/8)*(w/8)+(tx/8); uint32_t phys=0x20000+(uint32_t)(tileIdx*32+(ty&7)*4+((tx&7)>>1)); if(phys>=0xA0000) continue; uint8_t bits=b.vram[phys]; int pixIdx=(tx&1)?((bits>>4)&0xF):(bits&0xF); if(!pixIdx) continue; blendPx(4,pri,pal555(b,eng,1,palN*16+pixIdx),out,dx,dy); }
    }
  }
}
} // namespace a3ds
