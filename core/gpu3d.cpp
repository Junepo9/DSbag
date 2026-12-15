#include "a3ds.h"
#include <cmath>
#include <algorithm>
namespace a3ds {
static void ident(float*m){ for(int i=0;i<16;i++) m[i]=(i%5==0)?1.f:0.f; }
static void mulm(const float*a,const float*b,float*o){ float t[16]{}; for(int r=0;r<4;r++) for(int c=0;c<4;c++){ float s=0; for(int k=0;k<4;k++) s+=a[r*4+k]*b[k*4+c]; t[r*4+c]=s; } memcpy(o,t,sizeof(t)); }
static void apply(const float*m,float x,float y,float z,float w,float*o[4]){ o[0]=m[0]*x+m[1]*y+m[2]*z+m[3]*w; o[1]=m[4]*x+m[5]*y+m[6]*z+m[7]*w; o[2]=m[8]*x+m[9]*y+m[10]*z+m[11]*w; o[3]=m[12]*x+m[13]*y+m[14]*z+m[15]*w; }
void Gpu3D::reset(){ ident(proj); ident(clip); ident(posMtx); ident(vecMtx); for(int i=0;i<32;i++){ ident(stackPos[i]); ident(stackVec[i]); ident(stackClip[i]); } pending.clear(); vcount=0; inPrim=false; gxState=0; gxGot=0; fifoCnt=0; fb.fill(0x7FFF); depth.fill(0xFFFF); }
void Gpu3D::writeReg(uint32_t off,uint32_t v){ io[(off>>2)&0x3FF]=v; }
static int gxParamCount(uint32_t cmd){
  switch(cmd){
    case 0x10:case 0x11:case 0x12:case 0x13:case 0x14:case 0x15:case 0x16:case 0x17:
    case 0x18:case 0x19:case 0x21:case 0x22:case 0x24:case 0x25:case 0x27:case 0x28:
    case 0x29:case 0x2A:case 0x2B:case 0x2E:case 0x30:case 0x31:case 0x32:case 0x34:
    case 0x40:case 0x41:case 0x42:case 0x43:case 0x44:case 0x48:case 0x60:case 0x70:
    case 0x71:case 0x80:case 0xB0:case 0xB1:case 0xB2:case 0xB5:case 0xB6:case 0xB7:
    case 0xB8:case 0xB9:case 0xBA:case 0xBB:case 0xBC:case 0xBD:case 0xBE:case 0xBF:
      return 1;
    case 0x26:case 0x2C:case 0x33:case 0x72:
      return 2;
    case 0x20:case 0x50:case 0x2D:
      return 4;
    default: return 0;
  }
}
void Gpu3D::gxFifoWrite(uint32_t v){
  if(gxState==0){
    gxCmd=v>>24; gxGot=0; gxParamsLeft=gxParamCount(gxCmd);
    if(gxParamsLeft==0){ gxExecute(gxCmd,nullptr,0); return; }
    gxState=1; return;
  }
  if(gxGot<16) gxParams[gxGot]=v;
  gxGot++;
  if(gxGot>=gxParamsLeft){ gxExecute(gxCmd,gxParams,gxGot); gxState=0; gxGot=0; gxParamsLeft=0; }
}
void Gpu3D::pushVert(float x,float y,float z){
  Vert nv; float o[4],oc[4]; apply(posMtx,x,y,z,1,o); apply(clip,o[0],o[1],o[2],o[3],oc);
  nv.x=oc[0]; nv.y=oc[1]; nv.z=oc[2]; nv.w=oc[3]; nv.col=polyCol;
  if(vcount<1024) vbuf[vcount++]=nv;
  flushPrim();
}
void Gpu3D::flushPrim(){
  if(!inPrim) return;
  auto emit=[&](int a,int b,int c){ Tri tr; tr.v[0]=vbuf[a]; tr.v[1]=vbuf[b]; tr.v[2]=vbuf[c]; pending.push_back(tr); };
  if(primMode==0){ if(vcount>=3){ emit(vcount-3,vcount-2,vcount-1); vcount-=3; } }
  else if(primMode==1){ if(vcount>=3) emit(vcount-3,vcount-2,vcount-1); }
  else if(primMode==2){ if(vcount>=3) emit(vcount-3,vcount-2,vcount-1); }
  else if(primMode==3){ if(vcount>=4){ emit(vcount-4,vcount-3,vcount-2); emit(vcount-4,vcount-2,vcount-1); vcount-=2; } }
}
static uint16_t rgb5(uint32_t v){ uint32_t r=v&31u, g=(v>>5)&31u, b=(v>>10)&31u; return (uint16_t)(r|(g<<5)|(b<<10)); }
void Gpu3D::gxExecute(uint32_t cmd,const uint32_t* p,int n){
  (void)n;
  switch(cmd){
    case 0x14: if(p) mode=(int)(p[0]&3u); break;
    case 0x15: if(p){ int id=(int)(p[0]&31u); if(id<32) memcpy(stackPos[spPos],stackPos[id],sizeof(float)*16); } break;
    case 0x16: if(spPos<31){ spPos++; memcpy(stackPos[spPos],posMtx,sizeof(float)*16); } break;
    case 0x17: if(spPos>0){ memcpy(posMtx,stackPos[spPos],sizeof(float)*16); spPos--; } break;
    case 0x18: if(spVec<31){ spVec++; memcpy(stackVec[spVec],vecMtx,sizeof(float)*16); } break;
    case 0x19: if(spVec>0){ memcpy(vecMtx,stackVec[spVec],sizeof(float)*16); spVec--; } break;
    case 0x1A: memcpy(clip,stackClip[spClip],sizeof(float)*16); break;
    case 0x20: { float t[16],o[16]; for(int i=0;i<16;i++) t[i]=(i%5==0)?1.f:0.f; if(p&&n>=4){ for(int i=0;i<16&&i<n;i++) t[i]=(float)(int32_t)p[i]/4096.f; } mulm(posMtx,t,o); memcpy(posMtx,o,sizeof(o)); } break;
    case 0x24: break;
    case 0x25: break;
    case 0x28: if(p) polyCol=rgb5(p[0]); break;
    case 0x30: if(p){ primMode=(int)(p[0]&3u); } inPrim=true; vcount=0; break;
    case 0x31: inPrim=false; vcount=0; break;
    case 0x32: if(p){ int32_t x=(int32_t)(int16_t)(p[0]&0xFFFFu); int32_t y=(int32_t)(int16_t)((p[0]>>16)&0xFFFFu); pushVert((float)x/4096.f,(float)y/4096.f,0.f); } break;
    case 0x33: if(p&&n>=2){ int32_t x=(int32_t)(int16_t)(p[0]&0xFFFFu); int32_t y=(int32_t)(int16_t)((p[0]>>16)&0xFFFFu); int32_t z=(int32_t)(int16_t)(p[1]&0xFFFFu); pushVert((float)x/4096.f,(float)y/4096.f,(float)z/4096.f); } break;
    case 0x34: if(p){ int32_t x=(int32_t)(int8_t)(p[0]&0xFFu); int32_t y=(int32_t)(int8_t)((p[0]>>8)&0xFFu); int32_t z=(int32_t)(int8_t)((p[0]>>16)&0xFFu); pushVert((float)x,(float)y,(float)z); } break;
    case 0x80: swap(); break;
    default: break;
  }
}
void Gpu3D::swap(){ render(); }
void Gpu3D::render(){
  fb.fill(0x0000); depth.fill(0xFFFF);
  for(auto& tr: pending){
    float sx[3],sy[3],sz[3];
    for(int i=0;i<3;i++){
      float w=tr.v[i].w; if(std::fabs(w)<1e-6f) w=1.f;
      float x=tr.v[i].x/w, y=tr.v[i].y/w, z=tr.v[i].z/w;
      sx[i]=(x*0.5f+0.5f)*255.f; sy[i]=(0.5f-y*0.5f)*191.f; sz[i]=z;
    }
    float area=(sx[1]-sx[0])*(sy[2]-sy[0])-(sy[1]-sy[0])*(sx[2]-sx[0]);
    if(std::fabs(area)<1e-6f) continue;
    float mnx=std::min({sx[0],sx[1],sx[2]}), mxx=std::max({sx[0],sx[1],sx[2]});
    float mny=std::min({sy[0],sy[1],sy[2]}), mxy=std::max({sy[0],sy[1],sy[2]});
    int minx=std::max(0,(int)std::floor(mnx)); int maxx=std::min(255,(int)std::ceil(mxx));
    int miny=std::max(0,(int)std::floor(mny)); int maxy=std::min(191,(int)std::ceil(mxy));
    for(int y=miny;y<=maxy;y++) for(int x=minx;x<=maxx;x++){
      float w0=((sx[1]-x)*(sy[2]-y)-(sy[1]-y)*(sx[2]-x))/area;
      float w1=((sx[2]-x)*(sy[0]-y)-(sy[2]-y)*(sx[0]-x))/area;
      float w2=1.f-w0-w1;
      if(w0<-0.001f||w1<-0.001f||w2<-0.001f) continue;
      float z=w0*sz[0]+w1*sz[1]+w2*sz[2];
      int idx=y*256+x;
      float dn=(z*0.5f+0.5f)*65535.f; if(dn<0.f) dn=0.f; if(dn>65535.f) dn=65535.f;
      uint16_t d=(uint16_t)dn;
      if(d<depth[(size_t)idx]){ depth[(size_t)idx]=d; fb[(size_t)idx]=tr.v[0].col; }
    }
  }
}
} // namespace a3ds
