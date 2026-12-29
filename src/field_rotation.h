#pragma once
// Included in engine_rate. The field decoder at 88AE23 expands three
// 10-bit angles to 12-bit turns. D80380 builds Rx * (Ry * Rz). Distinct
// encodings can give the same rotation, especially near +/- 90 degrees.
namespace field_rotation {
constexpr double pi=3.14159265358979323846;
struct Quaternion {
    double w,x,y,z;
    double dot(Quaternion r)const{return w*r.w+x*r.x+y*r.y+z*r.z;}
    Quaternion scale(double t)const{return {w*t,x*t,y*t,z*t};}
};
static Quaternion decode(const BYTE* p){
    const double x=(p[0]|((p[3]&3)<<8))*(pi/1024);
    const double y=(p[1]|((p[3]&12)<<6))*(pi/1024);
    const double z=(p[2]|((p[3]&48)<<4))*(pi/1024);
    const double cx=std::cos(x),sx=std::sin(x),cy=std::cos(y),sy=std::sin(y);
    const double cz=std::cos(z),sz=std::sin(z);
    return {cx*cy*cz-sx*sy*sz,sx*cy*cz+cx*sy*sz,
            cx*sy*cz-sx*cy*sz,cx*cy*sz+sx*sy*cz};
}
static void encode(BYTE* out,Quaternion q,BYTE flags){
    // Use the squared norm directly, including for a near-parallel lerp.
    const auto [w,x,y,z]=q;
    const double n=q.dot(q);
    const double r00=n-2*(y*y+z*z),r01=2*(x*y-w*z),r02=2*(x*z+w*y);
    const double c=std::sqrt(r00*r00+r01*r01);
    const bool pole=c<1e-9*n;
    const double angles[]={
        pole?std::atan2(2*(y*z+w*x),n-2*(x*x+z*z)):std::atan2(2*(w*x-y*z),n-2*(x*x+y*y)),
        std::atan2(r02,c),pole?0.:std::atan2(-r01,r00)
    };
    out[3]=flags&0xc0;
    for(unsigned k=0;k<3;++k){
        const unsigned angle=unsigned(std::lround(angles[k]*(512/pi)))&1023;
        out[k]=BYTE(angle);
        out[3]|=BYTE((angle>>8)<<(2*k));
    }
}
// Start on the shorter arc. During a crossfade keep the moving target on
// the same quaternion hemisphere as its previous sample. This avoids
// changing direction when the target crosses a half-turn from the source.
static void between(BYTE* dst,const BYTE* a,const BYTE* b,double t,BYTE flags,
                    Quaternion* history=nullptr,bool start=true){
    if(!history&&!memcmp(a,b,3)&&!((a[3]^b[3])&63)){
        memcpy(dst,a,3);dst[3]=(a[3]&63)|(flags&192);return;
    }
    const auto from=decode(a);
    auto to=decode(b);
    if(to.dot(history&&!start?*history:from)<0)to=to.scale(-1);
    double dot=from.dot(to);
    // A discontinuous replacement target can otherwise nearly cancel the source.
    if(dot< -0.5){to=to.scale(-1);dot=-dot;}
    if(history)*history=to;
    double u=1-t,v=t;
    if(dot<0.9995){
        const double theta=std::acos(dot),inv=1/std::sin(theta);
        u=std::sin(u*theta)*inv;v=std::sin(v*theta)*inv;
    }
    encode(dst,{from.w*u+to.w*v,from.x*u+to.x*v,from.y*u+to.y*v,from.z*u+to.z*v},flags);
}
static void subframe(BYTE* out,const BYTE* a,const BYTE* b,unsigned bones,unsigned fraction){
    for(unsigned j=2;j<=bones;++j){
        const unsigned offset=j*4;
        between(out+offset,a+offset,b+offset,fraction/16.,a[offset+3]);
    }
}
}
