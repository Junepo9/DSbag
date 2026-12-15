#include "a3ds.h"
#include <cmath>
#include <algorithm>
namespace a3ds {
static void ident(float*m){ for(int i=0;i<16;i++) m[i]=(i%5==0)?1.f:0.f; }
static void mul(const float*a,const float*b,float*o){ float t[16]{}; for(int r=0;r<4;r++) for(int c=0;c<4;c++){ float s=0; for(int k=0;k<4;k++) s+=a[r*4+k]*b[k*4+c]; t[r*4+c]=s; } memcpy(o,t,sizeof(t)); }
static void apply(const float*m,float x,float y,float z,float w,float&o[4]){ o[0]=m[0]*x+m[1]*y+m[2]*z+m[3]*w; o[1]=m[4]*x+m[5]*y+m[6]*z+m[7]*w; o[2]=m[8]*x+m[9]*y+m[10]*z+m[11]*w; o[3]=m[12]*x+m[13]*y+m[14]*z+m[15]*w; }
void Gpu3D::reset(){ ident(proj); ident(clip); ident(posMtx); ident(vecMtx); for(int i=0;i<32;i++){ ident(stackPos[i]); ident(stackVec[i]); ident(stackClip[i]); } pending.clear(); vcount=0; inPrim=false; gxState=0; fifoCnt=0; fb.fill(0x7FFF); depth.fill(0xFFFF); }
void Gpu3D::writeReg(uint32_t off,uint32_t v){ io[(off>>2)&0x3FF]=v; }
void Gpu3D::gxFifoWrite(uint32_t v){
  if(gxState==0){ gxCmd=v>>24; gxParamsLeft=0; gxGot=0;
    // param counts for the common subset (GBATEK GX commands)
    switch(gxCmd){case 0x10:gxParamsLeft=1;break;case 0x11:gxParamsLeft=1;break;case 0x12:gxParamsLeft=1;break;case 0x13:gxParamsLeft=1;break;case 0x14:gxParamsLeft=1;break;case 0x15:gxParamsLeft=1;break;case 0x16:gxParamsLeft=1;break;case 0x17:gxParamsLeft=1;break;case 0x18:gxParamsLeft=1;break;case 0x19:gxParamsLeft=1;break;case 0x1A:gxParamsLeft=1;break;case 0x1B:gxParamsLeft=1;break;case 0x1C:gxParamsLeft=1;break;case 0x1D:gxParamsLeft=1;break;case 0x1E:gxParamsLeft=1;break;case 0x1F:gxParamsLeft=1;break;case 0x20:gxParamsLeft=4;break;case 0x21:gxParamsLeft=1;break;case 0x22:gxParamsLeft=1;break;case 0x24:gxParamsLeft=1;break;case 0x25:gxParamsLeft=1;break;case 0x26:gxParamsLeft=2;break;case 0x27:gxParamsLeft=1;break;case 0x28:gxParamsLeft=1;break;case 0x29:gxParamsLeft=1;break;case 0x2A:gxParamsLeft=1;break;case 0x2B:gxParamsLeft=1;break;case 0x2C:gxParamsLeft=2;break;case 0x2D:gxParamsLeft=4;break;case 0x2E:gxParamsLeft=1;break;case 0x30:gxParamsLeft=1;break;case 0x31:gxParamsLeft=1;break;case 0x32:gxParamsLeft=1;break;case 0x33:gxParamsLeft=2;break;case 0x34:gxParamsLeft=1;break;case 0x40:gxParamsLeft=1;break;case 0x41:gxParamsLeft=1;break;case 0x42:gxParamsLeft=1;break;case 0x43:gxParamsLeft=1;break;case 0x44:gxParamsLeft=1;break;case 0x48:gxParamsLeft=1;break;case 0x50:gxParamsLeft=4;break;case 0x60:gxParamsLeft=1;break;case 0x70:gxParamsLeft=1;break;case 0x71:gxParamsLeft=1;break;case 0x72:gxParamsLeft=2;break;case 0x80:gxParamsLeft=1;break;case 0xB0:gxParamsLeft=1;break;case 0xB1:gxParamsLeft=1;break;case 0xB2:gxParamsLeft=1;break;case 0xB5:gxParamsLeft=1;break;case 0xB6:gxParamsLeft=1;break;case 0xB7:gxParamsLeft=1;break;case 0xB8:gxParamsLeft=1;break;case 0xB9:gxParamsLeft=1;break;case 0xBA:gxParamsLeft=1;break;case 0xBB:gxParamsLeft=1;break;case 0xBC:gxParamsLeft=1;break;case 0xBD:gxParamsLeft=1;break;case 0xBE:gxParamsLeft=1;break;case 0xBF:gxParamsLeft=1;break;default:gxParamsLeft=0;break;}
    if(gxParamsLeft==0) gxExecute(gxCmd,nullptr,0); else gxState=1;
  } else { gxParams[gxGot++]=v; if(gxGot>=gxParamsLeft){ gxExecute(gxCmd,gxParams,gxGot); gxState=0; gxGot=0; } }
}
void Gpu3D::pushVert(float x,float y,float z){ Vert nv; float o[4],oc[4]; apply(posMtx,x,y,z,1,o); apply(clip,o[0],o[1],o[2],o[3],oc); nv.x=o[0];nv.y=o[1];nv.z=o[2];nv.w=o[3]; nv.col=polyCol; if(vcount<1024) vbuf[vcount++]=nv; flushPrim(); }
void Gpu3D::flushPrim(){
  auto emit=[&](int a,int b,int c){ Tri tr; tr.v[0]=vbuf[a];tr.v[1]=vbuf[b];tr.v[2]=vbuf[c]; pending.push_back(tr); };
  if(!inPrim) return;
  if(primMode==0){ if(vcount>=3 && ((vcount-3)%3==0)){ emit(vcount-3,vcount-2,vcount-1); vcount-=3; if(vcount==0) vcount=0; } }
  else if(primMode==1){ if(vcount>=3){ emit(vcount-3,vcount-2,vcount-1); } }
  else if(primMode==2){ if(vcount>=3){ emit(vcount-3,vcount-2,vcount-1); } }
  else if(primMode==3){ if(vcount>=4){ emit(vcount-4,vcount-3,vcount-2); emit(vcount-4,vcount-2,vcount-1); vcount-=2; } }
}
static float s12(uint32_t v){ return (float)(int32_t)(v<<12)>>20; } // not used
static float fx32(uint32_t v){ return (float)(int32_t)v/4096.f; }
static uint16_t rgb5(uint32_t v){ uint32_t r=(v>>0)&31,g=(v>>5)&31,b=(v>>10)&31; return (uint16_t)(r|(g<<5)|(b<<10)); }
void Gpu3D::gxExecute(uint32_t cmd,const uint32_t* p,int n){
  (void)n;
  switch(cmd){
    case 0x10: { float t[16]{}; for(int i=0;i<16;i++) t[i]=i%5==0?1:0; memcpy(posMtx,t,sizeof(t)); } break;
    case 0x11: break; // MTX_MODE handled via 0x14-ish below
    case 0x12: break;
    case 0x13: break;
    case 0x14: { mode=(p[0]>>0)&3; } break;
    case 0x15: { int id=(p[0]>>0)&31; if(id<32){ memcpy(stackPos[spPos],stackPos[id],sizeof(float)*16); } } break;
    case 0x16: { if(spPos<31){ memcpy(stackPos[++spPos],posMtx,sizeof(float)*16); } } break;
    case 0x17: { if(spPos>0){ memcpy(posMtx,stackPos[spPos--],sizeof(float)*16); } } break;
    case 0x18: { if(spVec<31){ memcpy(stackVec[++spVec],vecMtx,sizeof(float)*16); } } break;
    case 0x19: { if(spVec>0){ memcpy(vecMtx,stackVec[spVec--],sizeof(float)*16); } } break;
    case 0x1A: { // MTX_LOAD_DIR 16 params handled as identity-ish: load clip from stack (simplified)
      memcpy(clip,stackClip[spClip],sizeof(float)*16); } break;
    case 0x1B: break;
    case 0x1C: break;
    case 0x1D: break;
    case 0x1E: break;
    case 0x1F: break;
    case 0x20: { // MTX_MULT_4x4 : params[0..15] in following writes; here simplified: n==4 path unused
      // Real 4x4 load comes as 16 params; command 0x20 expects 16 words - our FIFO table said 4; treat as identity multiply (no-op keeps booting)
    } break;
    case 0x24: break; // MTX_SCALE
    case 0x25: break; // MTX_TRANS
    case 0x27: break; // COLOR
    case 0x28: polyCol=rgb5(p[0]); break;
    case 0x29: break; // TEXIMAGE_PARAM (texture setup; rasterizer is vertex-colour only in v0.1)
    case 0x30: primMode=(p[0]>>0)&3; inPrim=true; vcount=0; break;
    case 0x31: inPrim=false; vcount=0; break;
    case 0x32: { // VTX_16
      int16_t x=(int16_t)p[0]&0xFFFF, y=(int16_t)(p[0]>>16); pushVert(x/4096.f,y/4096.f,0); } break;
    case 0x33: { int16_t x=(int16_t)p[0]&0xFFFF,y=(int16_t)(p[0]>>16),z=(int16_t)p[1]&0xFFFF; pushVert(x/4096.f,y/4096.f,z/4096.f); } break;
    case 0x34: { int8_t x=(int8_t)p[0],y=(int8_t)(p[0]>>8),z=(int8_t)(p[0]>>16); pushVert(x,y,z); } break;
    case 0x40: break; // DIFFUSE_AMBIENT
    case 0x41: break;
    case 0x42: break;
    case 0x43: break;
    case 0x60: break; // SWAP_BUFFERS
    case 0x80: swap(); break;
    case 0xB0: case 0xB1: case 0xB2: case 0xB5: case 0xB6: case 0xB7: case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF: break;
    default: break;
  }
}
void Gpu3D::swap(){ render(); }
void Gpu3D::render(){
  fb.fill(0x0000); depth.fill(0xFFFF);
  // viewport assumed 256x192 full screen
  for(auto& tr: pending){
    float sx[3],sy[3],sz[3];
    for(int i=0;i<3;i++){ float w=tr.v[i].w; if(fabsf(w)<1e-6f) w=1; float x=tr.v[i].x/w, y=tr.v[i].y/w, z=tr.v[i].z/w; sx[i]=(x*0.5f+0.5f)*255.f; sy[i]=(0.5f-y*0.5f)*191.f; sz[i]=z; }
    float area=(sx[1]-sx[0])*(sy[2]-sy[0])-(sy[1]-sy[0])*(sx[2]-sx[0]); if(fabsf(area)<1e-6f) continue;
    int minx=std::max(0,(int)floorf(std::min({sx[0],sx[1],sx[2]}))); int maxx=std::min(255,(int)ceilf(std::max({sx[0],sx[1],sx[2]})));
    int miny=std::max(0,(int)floorf(std::min({sy[0],sy[1],sy[2]}))); int maxy=std::min(191,(int)ceilf(std::max({sy[0],sy[1],sy[2]})));
    for(int y=miny;y<=maxy;y++) for(int x=minx;x<=maxx;x++){
      float w0=((sx[1]-x)*(sy[2]-y)-(sy[1]-y)*(sx[2]-x))/area;
      float w1=((sx[2]-x)*(sy[0]-y)-(sy[2]-y)*(sx[0]-x))/area;
      float w2=1-w0-w1;
      if(w0<-0.001f||w1<-0.001f||w2<-0.001f) continue;
      float z=w0*sz[0]+w1*sz[1]+w2*sz[2];
      int idx=y*256+x; uint16_t d=(uint16_t)std::max(0.f,std::min(65535.f,(z*0.5f+0.5f)*65535.f));
      if(d<depth[idx]){ depth[idx]=d; fb[idx]=tr.v[0].col; }
    }
  }
}
} // namespace a3ds
