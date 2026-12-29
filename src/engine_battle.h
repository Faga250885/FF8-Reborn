// Battles. The engine's battle logic keeps its 15 ticks per second: its
// animations, camera scripts and effects are authored per tick. Between two
// logic ticks the engine itself draws three more frames: this file hands it
// the camera, each actor's placement and every bone at the positions in
// between, asks it to draw the stage and the actors again, and lets it
// present. Nothing is built from finished images; every frame is the
// engine's own projection of its own models.
namespace battle {
static constexpr Edition camera_at={0x1d97778,0x229b858},frame_at={0x1d8e04c,0x229212c},prim_at={0x1d8e054,0x2292134},prim_limit_at={0x1d969a8,0x229aa88},
    pool_base={0x1c48828,0x214e7c0},pool_at={0x1ca8828,0x21ae7c0},sky_at={0x1d96da4,0x229ae84},stage_block={0x1d98980,0x229ca60};
static constexpr uint32_t pool_size=0x60000,ot_start=0x4484;
static constexpr Edition stage_draw_rva={0x7d5020,0x80f550},actor_draw_rva={0x7dd150,0x817680},mesh_rva={0x7f9310,0x833840},mesh_flag={0xb8b9f8,0xd8f718};
static uint32_t rd32(uint32_t address){uint32_t v=0;native_pose::fetch(address,&v,4);return v;}
static void wr32(uint32_t address,uint32_t v){store(address,(const BYTE*)&v,4);}
static uint32_t& reg(void* cpu,unsigned offset){return *(uint32_t*)((BYTE*)cpu+offset);}
struct Shot {
    uint32_t actor=0,skeleton=0,weapon=0,weapon_skeleton=0,prim_begin=0,prim_end=0;
    BYTE matrix[0x20]{},weapon_matrix[0x20]{};
    // The actor's flags, ground height and extent as its draw found them:
    // they decide whether its shadow and its weapon are drawn, and where.
    BYTE head[0x40]{};bool head_set=false;
    std::vector<BYTE> bones,weapon_bones;
};
// Any other model the battle draws through the engine's mesh routine (a
// summon, Angelo, the solid parts of an effect): its bones as the routine
// received them, already in view space.
struct Extra {
    uint32_t args[5]{},skeleton=0,prim_begin=0,prim_end=0;unsigned ordinal=0;
    BYTE context[0x40]{};std::vector<BYTE> bones;
};
struct Generation {
    unsigned serial=0;uint32_t frame=0,prim_end=0,prim_limit=0,sky=0;
    bool camera_set=false,sky_set=false;BYTE camera[0x20]{};
    std::vector<Shot> shots;std::vector<std::pair<uint32_t,uint32_t>> stage;std::vector<Extra> extras;
};
static Generation generations[3];static unsigned serial=1;
static bool redrawing=false,drew=false;
// The camera of the frame being drawn and of the tick it belongs to, for whoever places the
// engine's remaining primitives (see geometry.cpp).
static Generation& current(){
    Generation& g=generations[serial%3];
    if(g.serial!=serial){g.serial=serial;g.frame=0;g.camera_set=g.sky_set=false;g.shots.clear();g.stage.clear();g.extras.clear();}
    return g;
}
static void see_camera(Generation& g){if(!g.camera_set)g.camera_set=native_pose::fetch(camera_at,g.camera,0x20);}
static bool read_skeleton(uint32_t model,uint32_t& skeleton,std::vector<BYTE>& bytes){
    skeleton=model?rd32(model):0;bytes.clear();BYTE count=0;
    if(!skeleton||!native_pose::fetch(skeleton,&count,1)||!count||count>120)return false;
    bytes.resize(0x10+0x30*count);
    if(!native_pose::fetch(skeleton,bytes.data(),bytes.size())){bytes.clear();return false;}
    return true;
}
// ---- blending of the engine's fixed-point matrices (3x3 of 4.12, then a
// 32-bit translation at +0x14) ----
static bool split(const int16_t* m,float* R,float* s){
    for(int c=0;c<3;++c){
        float x=m[c]/4096.f,y=m[3+c]/4096.f,z=m[6+c]/4096.f;s[c]=sqrtf(x*x+y*y+z*z);
        if(s[c]<1e-3f)return false;
        R[c]=x/s[c];R[3+c]=y/s[c];R[6+c]=z/s[c];
    }
    const float det=R[0]*(R[4]*R[8]-R[5]*R[7])-R[1]*(R[3]*R[8]-R[5]*R[6])+R[2]*(R[3]*R[7]-R[4]*R[6]);
    const float skew=fabsf(R[0]*R[1]+R[3]*R[4]+R[6]*R[7])+fabsf(R[0]*R[2]+R[3]*R[5]+R[6]*R[8])+fabsf(R[1]*R[2]+R[4]*R[5]+R[7]*R[8]);
    return det>.8f&&skew<.08f;
}
static void to_quat(const float* R,float* q){
    const float tr=R[0]+R[4]+R[8];
    if(tr>0){float s=sqrtf(tr+1)*2;q[3]=.25f*s;q[0]=(R[7]-R[5])/s;q[1]=(R[2]-R[6])/s;q[2]=(R[3]-R[1])/s;}
    else if(R[0]>R[4]&&R[0]>R[8]){float s=sqrtf(1+R[0]-R[4]-R[8])*2;q[3]=(R[7]-R[5])/s;q[0]=.25f*s;q[1]=(R[1]+R[3])/s;q[2]=(R[2]+R[6])/s;}
    else if(R[4]>R[8]){float s=sqrtf(1+R[4]-R[0]-R[8])*2;q[3]=(R[2]-R[6])/s;q[0]=(R[1]+R[3])/s;q[1]=.25f*s;q[2]=(R[5]+R[7])/s;}
    else{float s=sqrtf(1+R[8]-R[0]-R[4])*2;q[3]=(R[3]-R[1])/s;q[0]=(R[2]+R[6])/s;q[1]=(R[5]+R[7])/s;q[2]=.25f*s;}
}
static void from_quat(const float* q,float* R){
    const float x=q[0],y=q[1],z=q[2],w=q[3];
    R[0]=1-2*(y*y+z*z);R[1]=2*(x*y-z*w);R[2]=2*(x*z+y*w);
    R[3]=2*(x*y+z*w);R[4]=1-2*(x*x+z*z);R[5]=2*(y*z-x*w);
    R[6]=2*(x*z-y*w);R[7]=2*(y*z+x*w);R[8]=1-2*(x*x+y*y);
}
static int16_t fixed(float v){return (int16_t)std::max(-32768.f,std::min(32767.f,roundf(v)));}
// Writes the matrix a fraction t of the way from a to b; returns the angle
// between them and, for a view matrix, how far the eye moved.
static float blend_matrix(const BYTE* a,const BYTE* b,float t,BYTE* out,bool view=false,float* moved=nullptr){
    int16_t ma[9],mb[9],mo[9];int32_t ta[3],tb[3],to[3];
    memcpy(ma,a,18);memcpy(mb,b,18);memcpy(ta,a+0x14,12);memcpy(tb,b+0x14,12);
    if(out)memcpy(out,b,0x20);
    float Ra[9],Rb[9],Ro[9],sa[3],sb[3],so[3],angle=0;
    const bool rigid=split(ma,Ra,sa)&&split(mb,Rb,sb);
    if(rigid){
        float qa[4],qb[4],q[4];to_quat(Ra,qa);to_quat(Rb,qb);
        float dot=qa[0]*qb[0]+qa[1]*qb[1]+qa[2]*qb[2]+qa[3]*qb[3];
        if(dot<0){dot=-dot;for(float& v:qb)v=-v;}
        dot=std::min(1.f,dot);angle=2*acosf(dot);
        float wa=1-t,wb=t;
        if(angle>2.4f){wa=t<.5f?1.f:0.f;wb=1-wa;}
        else if(dot<.9995f){const float half=angle*.5f,sine=sinf(half);wa=sinf((1-t)*half)/sine;wb=sinf(t*half)/sine;}
        float norm=0;for(int i=0;i<4;++i){q[i]=wa*qa[i]+wb*qb[i];norm+=q[i]*q[i];}
        norm=sqrtf(norm);for(float& v:q)v/=norm;
        from_quat(q,Ro);
        for(int c=0;c<3;++c)so[c]=sa[c]+(sb[c]-sa[c])*t;
        for(int r=0;r<3;++r)for(int c=0;c<3;++c)mo[r*3+c]=fixed(Ro[r*3+c]*so[c]*4096.f);
    } else for(int i=0;i<9;++i)mo[i]=fixed(ma[i]+(mb[i]-ma[i])*t);
    if(view&&rigid){
        float pa[3],pb[3],distance=0;
        for(int c=0;c<3;++c){
            pa[c]=-(Ra[c]*ta[0]+Ra[3+c]*ta[1]+Ra[6+c]*ta[2])/sa[c];
            pb[c]=-(Rb[c]*tb[0]+Rb[3+c]*tb[1]+Rb[6+c]*tb[2])/sb[c];
            distance+=(pb[c]-pa[c])*(pb[c]-pa[c]);
        }
        if(moved)*moved=sqrtf(distance);
        for(int r=0;r<3;++r){float v=0;for(int c=0;c<3;++c)v-=Ro[r*3+c]*so[c]*(pa[c]+(pb[c]-pa[c])*t);to[r]=(int32_t)lroundf(v);}
    } else {
        float distance=0;
        for(int i=0;i<3;++i){const float d=float(tb[i])-float(ta[i]);distance+=d*d;to[i]=(int32_t)lroundf(ta[i]+d*t);}
        if(moved)*moved=sqrtf(distance);
    }
    if(out){memcpy(out,mo,18);memcpy(out+0x14,to,12);}
    return angle;
}
// ---- the same matrices as floats, for models known only in view space ----
struct Mat {float r[9],t[3];};
static Mat load(const BYTE* b){
    Mat m;int16_t s[9];int32_t t[3];memcpy(s,b,18);memcpy(t,b+0x14,12);
    for(int i=0;i<9;++i)m.r[i]=s[i]/4096.f;for(int i=0;i<3;++i)m.t[i]=(float)t[i];return m;
}
static void save(const Mat& m,BYTE* b){
    int16_t s[9];int32_t t[3];
    for(int i=0;i<9;++i)s[i]=fixed(m.r[i]*4096.f);for(int i=0;i<3;++i)t[i]=(int32_t)lroundf(m.t[i]);
    memcpy(b,s,18);memcpy(b+0x14,t,12);
}
static Mat mul(const Mat& a,const Mat& b){
    Mat o;
    for(int r=0;r<3;++r){
        for(int c=0;c<3;++c)o.r[r*3+c]=a.r[r*3]*b.r[c]+a.r[r*3+1]*b.r[3+c]+a.r[r*3+2]*b.r[6+c];
        o.t[r]=a.r[r*3]*b.t[0]+a.r[r*3+1]*b.t[1]+a.r[r*3+2]*b.t[2]+a.t[r];
    }
    return o;
}
static bool inverse(const Mat& a,Mat& o){
    const float* m=a.r;
    const float det=m[0]*(m[4]*m[8]-m[5]*m[7])-m[1]*(m[3]*m[8]-m[5]*m[6])+m[2]*(m[3]*m[7]-m[4]*m[6]);
    if(fabsf(det)<1e-4f)return false;
    const float k=1/det;
    o.r[0]=(m[4]*m[8]-m[5]*m[7])*k;o.r[1]=(m[2]*m[7]-m[1]*m[8])*k;o.r[2]=(m[1]*m[5]-m[2]*m[4])*k;
    o.r[3]=(m[5]*m[6]-m[3]*m[8])*k;o.r[4]=(m[0]*m[8]-m[2]*m[6])*k;o.r[5]=(m[2]*m[3]-m[0]*m[5])*k;
    o.r[6]=(m[3]*m[7]-m[4]*m[6])*k;o.r[7]=(m[1]*m[6]-m[0]*m[7])*k;o.r[8]=(m[0]*m[4]-m[1]*m[3])*k;
    for(int r=0;r<3;++r)o.t[r]=-(o.r[r*3]*a.t[0]+o.r[r*3+1]*a.t[1]+o.r[r*3+2]*a.t[2]);
    return true;
}
static bool splitf(const float* m,float* R,float* s){
    for(int c=0;c<3;++c){
        const float x=m[c],y=m[3+c],z=m[6+c];s[c]=sqrtf(x*x+y*y+z*z);
        if(s[c]<1e-3f)return false;
        R[c]=x/s[c];R[3+c]=y/s[c];R[6+c]=z/s[c];
    }
    const float det=R[0]*(R[4]*R[8]-R[5]*R[7])-R[1]*(R[3]*R[8]-R[5]*R[6])+R[2]*(R[3]*R[7]-R[4]*R[6]);
    const float skew=fabsf(R[0]*R[1]+R[3]*R[4]+R[6]*R[7])+fabsf(R[0]*R[2]+R[3]*R[5]+R[6]*R[8])+fabsf(R[1]*R[2]+R[4]*R[5]+R[7]*R[8]);
    return det>.8f&&skew<.08f;
}
static Mat mix(const Mat& a,const Mat& b,float t,float* moved){
    Mat o=b;float Ra[9],Rb[9],Ro[9],sa[3],sb[3],distance=0;
    for(int i=0;i<3;++i){const float d=b.t[i]-a.t[i];distance+=d*d;o.t[i]=a.t[i]+d*t;}
    if(moved)*moved=sqrtf(distance);
    if(splitf(a.r,Ra,sa)&&splitf(b.r,Rb,sb)){
        float qa[4],qb[4],q[4];to_quat(Ra,qa);to_quat(Rb,qb);
        float dot=qa[0]*qb[0]+qa[1]*qb[1]+qa[2]*qb[2]+qa[3]*qb[3];
        if(dot<0){dot=-dot;for(float& v:qb)v=-v;}
        dot=std::min(1.f,dot);const float angle=2*acosf(dot);
        float wa=1-t,wb=t;
        if(angle>2.4f){wa=t<.5f?1.f:0.f;wb=1-wa;}
        else if(dot<.9995f){const float half=angle*.5f,sine=sinf(half);wa=sinf((1-t)*half)/sine;wb=sinf(t*half)/sine;}
        float norm=0;for(int i=0;i<4;++i){q[i]=wa*qa[i]+wb*qb[i];norm+=q[i]*q[i];}
        norm=sqrtf(norm);for(float& v:q)v/=norm;
        from_quat(q,Ro);
        for(int r=0;r<3;++r)for(int c=0;c<3;++c)o.r[r*3+c]=Ro[r*3+c]*(sa[c]+(sb[c]-sa[c])*t);
    } else for(int i=0;i<9;++i)o.r[i]=a.r[i]+(b.r[i]-a.r[i])*t;
    return o;
}
// ---- the engine's draw list: an ordering table whose entries point at pool
// nodes; each node names a primitive and continues through the primitive's
// tag (low 24 bits) and its own byte at +0x16 (high 8 bits) ----
static unsigned unlink(uint32_t list,const std::vector<std::pair<uint32_t,uint32_t>>& ranges){
    uint32_t at=list,previous=0;bool previous_node=false;unsigned removed=0;
    for(unsigned n=0;n<0x20000&&at;++n){
        if(at>=pool_base&&at<pool_base+pool_size){
            const uint32_t prim=rd32(at);uint32_t tag=0;BYTE high=0;
            if(!prim||!native_pose::fetch(prim,&tag,4)||!native_pose::fetch(at+0x16,&high,1))break;
            const bool last=(tag&0xffffff)==0xffffff;
            const uint32_t next=(uint32_t(high)<<24)|(tag&0xffffff);
            bool drop=false;for(const auto& r:ranges)drop|=prim>=r.first&&prim<r.second;
            if(drop&&previous){
                if(previous_node){
                    const uint32_t owner=rd32(previous);
                    wr32(owner,(rd32(owner)&0xff000000u)|(tag&0xffffff));store(previous+0x16,&high,1);
                } else wr32(previous,next);
                ++removed;
            } else {previous=at;previous_node=true;}
            if(last)break;
            at=next;
        } else {
            uint32_t next=0;if(!native_pose::fetch(at,&next,4))break;
            previous=at;previous_node=false;
            if((next&0xffffff)==0xffffff)break;
            at=next;
        }
    }
    return removed;
}
static void call_guest(void* cpu,uint32_t rva,uint32_t stack,const uint32_t* arguments,unsigned count){
    const uint32_t sp=stack-4*(count+1);
    for(unsigned i=0;i<count;++i)wr32(sp+4+4*i,arguments[i]);
    reg(cpu,0x2c)=sp;
    ((void(__cdecl*)(void*))((BYTE*)engine+rva))(cpu);
}
static uint32_t guest(void* cpu,uint32_t rva,uint32_t stack,std::initializer_list<uint32_t> arguments){
    call_guest(cpu,rva,stack,arguments.begin(),(unsigned)arguments.size());return reg(cpu,0);
}
// What the battle loop does between drawing its table and starting the next
// frame: flush the driver's layers, present, clear, begin the next scene.
static void present_and_begin(void* cpu,uint32_t stack){
    uint32_t object=guest(cpu,at(0x9f410,0xa0130),stack,{});
#ifdef GEO_QA_FULL
    // Test builds only: the display object as a Steam Deck has shown it.
    static const bool no_object_test=GetFileAttributesA("FF8_geometry_noobject_test.enabled")!=INVALID_FILE_ATTRIBUTES;
    if(no_object_test)object=0xffffffffu;
#endif
    // The engine's display object is not always usable: a Steam Deck closed as a battle started, with
    // the engine reading through a bad one in the first call below. Without it this in-between
    // frame is simply not shown; the tick's last frame is presented by the game itself.
    uint32_t probe=0;
    if(!object||!native_pose::fetch(object+0xa74,&probe,4)){
        static unsigned told=0;
        if(told<4){++told;char line[120];snprintf(line,sizeof(line),"engine battle: no display object (%08x), in-between frame not shown\n",object);log(line);}
        return;
    }
    if(!rd32(at(0x1cff844,0x22057dc))){
        guest(cpu,at(0x2fe020,0x311130),stack,{});guest(cpu,at(0x2441a0,0x244e50),stack,{});
        guest(cpu,at(0x104830,0x105550),stack,{1,object});guest(cpu,at(0x305f20,0x319e20),stack,{});
    }
    wr32(at(0x1b477f4,0x204d78c),0);
    guest(cpu,at(0x104a90,0x1057b0),stack,{object});
    // The outer loop presents after the frame handler returns (41DF0C).
    {const uint32_t wanted=rd32(object+0xb88);wr32(object+0xb88,1);guest(cpu,at(0x100e00,0x101b20),stack,{object});wr32(object+0xb88,wanted);}
    const bool own=!rd32(object+0xba8);
    if(own)guest(cpu,at(0x2190d0,0x219d70),stack,{0,0,0x280,0x1e0});
    const uint32_t color=stack+0xc0,black[4]={0,0,0,0x3f800000};
    store(color,(const BYTE*)black,16);
    guest(cpu,at(0x101d90,0x102ab0),stack,{color,object});
    guest(cpu,at(0x1013c0,0x1020e0),stack,{1,1,1,object});
    if(own)guest(cpu,at(0x2190d0,0x219d70),stack,{rd32(at(0x1a7764c,0x1f7d16c)),rd32(at(0x1a77648,0x1f7d168)),rd32(at(0x1a77654,0x1f7d174)),rd32(at(0x1a77650,0x1f7d170))});
    guest(cpu,at(0x104960,0x105680),stack,{0,object});
}
struct Saved {uint32_t address;std::vector<BYTE> bytes;};
static std::vector<Saved> live;
static void keep(uint32_t address,size_t size){
    if(!address||!size)return;
    Saved s{address,std::vector<BYTE>(size)};
    if(native_pose::fetch(address,s.bytes.data(),size))live.push_back(std::move(s));
}
// Statistics for the log.
static unsigned stat_extras=0,stat_extra_pairs=0;
static unsigned stat_seen=0,stat_ticks=0,stat_frames=0,stat_cuts=0,stat_alone=0,stat_removed=0,stat_tight=0;
static float stat_angle=0,stat_move=0,stat_actor=0;static double stat_time=0;static uint32_t stat_scratch=0;
static const Shot* partner(const Generation* p,const Shot& s){
    if(!p)return nullptr;
    for(const Shot& q:p->shots)if(q.actor==s.actor&&q.skeleton==s.skeleton&&q.bones.size()==s.bones.size()&&q.weapon==s.weapon&&q.weapon_bones.size()==s.weapon_bones.size())return &q;
    return nullptr;
}
// A piece that is put away or brought out between two ticks (a sheathed
// blade) has no pose in between: halfway it would sweep across the view.
static float stat_jump_move=0,stat_jump_scale=0,stat_jump_angle=0;static unsigned stat_jumps=0;
static bool jumps(const BYTE* a,const BYTE* b,bool measure=false,float turn=2.4f){
    int16_t ma[9],mb[9];int32_t ta[3],tb[3];
    memcpy(ma,a,18);memcpy(mb,b,18);memcpy(ta,a+0x14,12);memcpy(tb,b+0x14,12);
    float Ra[9],Rb[9],sa[3],sb[3];
    if(!split(ma,Ra,sa)||!split(mb,Rb,sb))return memcmp(ma,mb,18)!=0;
    float ratio=1,distance=0;
    for(int c=0;c<3;++c){
        const float low=std::min(sa[c],sb[c]),high=std::max(sa[c],sb[c]);
        ratio=std::max(ratio,low>1e-6f?high/low:1e6f);
        const float d=float(tb[c])-float(ta[c]);distance+=d*d;
    }
    distance=sqrtf(distance);
    const float angle=blend_matrix(a,b,.5f,nullptr);
    if(measure){stat_jump_move=std::max(stat_jump_move,distance);stat_jump_scale=std::max(stat_jump_scale,ratio);stat_jump_angle=std::max(stat_jump_angle,angle);}
    return ratio>1.5f||distance>2500||angle>turn;
}
// Whether a pose halfway between two ticks lies between them.
static unsigned stat_insane=0;
static bool sane(const BYTE* a,const BYTE* b){
    BYTE mid[0x20];const float whole=blend_matrix(a,b,.5f,mid);
    int16_t ma[9],mb[9],mm[9];memcpy(ma,a,18);memcpy(mb,b,18);memcpy(mm,mid,18);
    float R[9],sc[3];
    const bool ra=split(ma,R,sc),rb=split(mb,R,sc),rm=split(mm,R,sc);
    bool good=ra==rb&&(!ra||rm);
    if(good&&ra){
        const float first=blend_matrix(a,mid,.5f,nullptr),second=blend_matrix(mid,b,.5f,nullptr);
        good=first<=whole+.35f&&second<=whole+.35f;
    }
    if(!good&&++stat_insane<=6){
        char line[200];snprintf(line,sizeof(line),"engine battle weapon bone rigid %d %d %d | a %d %d %d %d %d %d %d %d %d | b %d %d %d %d %d %d %d %d %d\n",ra,rb,rm,
            ma[0],ma[1],ma[2],ma[3],ma[4],ma[5],ma[6],ma[7],ma[8],mb[0],mb[1],mb[2],mb[3],mb[4],mb[5],mb[6],mb[7],mb[8]);log(line);
    }
    return good;
}
// Only a piece that changes size or place outright counts: a fast swing or
// a whip's lash is turned through like any other motion.
static bool bones_jump(const std::vector<BYTE>& from,const std::vector<BYTE>& to){
    if(from.size()!=to.size())return true;
    for(size_t at=0x20;at+0x20<=to.size();at+=0x30)if(jumps(&from[at],&to[at],false,4.f))return true;
    return false;
}
static void write_bones(uint32_t skeleton,const std::vector<BYTE>& from,const std::vector<BYTE>& to,float t){
    if(to.empty())return;
    static std::vector<BYTE> out;out=to;
    if(from.size()==to.size()&&t<1)for(size_t at=0x20;at+0x20<=to.size();at+=0x30)blend_matrix(&from[at],&to[at],t,&out[at]);
    store(skeleton,out.data(),out.size());
}
// Draw generation g again, a fraction t of the way from generation p.
// The engine keeps adding primitives to a frame after its 3D pass (the menus
// and numbers). The highest one still in the list marks where the frame's own
// primitives end, so the redraw never writes over them.
static unsigned stat_late=0;
static uint32_t stat_late_span=0;
// What the tick's own code left in the draw list besides the pieces redrawn for each frame (the
// models and the stage): a spell's flames, sparks and light. Each is kept with its corners, in the
// list's own units (a quarter of a canvas pixel), so its triangles can be told apart on the way out.
struct Listed {BYTE code,corners;int16_t xy[4][2];};
static std::vector<Listed> listed;static bool listed_set=false;
static void list_primitives(uint32_t list,uint32_t redrawn_from,uint32_t redrawn_to){
    listed.clear();listed_set=false;
    uint32_t at=list;
    for(unsigned n=0;n<0x20000&&at;++n){
        if(at>=pool_base&&at<pool_base+pool_size){
            const uint32_t prim=rd32(at);BYTE high=0;
            const bool redrawn=prim>=redrawn_from&&prim<redrawn_to;
            BYTE data[0x34];
            if(!prim||!native_pose::fetch(prim,data,redrawn?4:sizeof(data))||!native_pose::fetch(at+0x16,&high,1))return;
            uint32_t tag;memcpy(&tag,data,4);
            const BYTE code=data[7];
            if(!redrawn&&code>=0x20&&code<0x40){
                Listed l{code,BYTE(code&8?4:3),{}};
                const unsigned step=4+(code&4?4:0)+(code&0x10?4:0);
                for(unsigned c=0;c<l.corners;++c)memcpy(l.xy[c],data+8+c*step,4);
                listed.push_back(l);
            }
            if((tag&0xffffff)==0xffffff)break;
            at=(uint32_t(high)<<24)|(tag&0xffffff);
        } else {
            uint32_t next=0;if(!native_pose::fetch(at,&next,4))return;
            if((next&0xffffff)==0xffffff)break;
            at=next;
        }
    }
    listed_set=true;
}
static uint32_t highest(uint32_t list,uint32_t from,uint32_t limit){
    uint32_t at=list,top=0;
    for(unsigned n=0;n<0x20000&&at;++n){
        if(at>=pool_base&&at<pool_base+pool_size){
            const uint32_t prim=rd32(at);uint32_t tag=0;BYTE high=0;
            if(!prim||!native_pose::fetch(prim,&tag,4)||!native_pose::fetch(at+0x16,&high,1))break;
            if(prim>=from&&prim<limit&&prim>top)top=prim;
            if((tag&0xffffff)==0xffffff)break;
            at=(uint32_t(high)<<24)|(tag&0xffffff);
        } else {
            uint32_t next=0;if(!native_pose::fetch(at,&next,4))break;
            if((next&0xffffff)==0xffffff)break;
            at=next;
        }
    }
    return top;
}
static void render(void* cpu,uint32_t stack,uint32_t list,Generation& g,const Generation* p,float t,uint32_t pool_top,uint32_t& scratch_end){
    const double began=now();
    const uint32_t frame=rd32(frame_at),prim=rd32(prim_at),limit=rd32(prim_limit_at);
    static std::vector<std::pair<uint32_t,uint32_t>> ranges;ranges=g.stage;
    for(const Shot& s:g.shots)ranges.push_back({s.prim_begin,s.prim_end});
    for(const Extra& e:g.extras)ranges.push_back({e.prim_begin,e.prim_end});
    if(scratch_end>g.prim_end)ranges.push_back({g.prim_end,scratch_end});
    stat_removed+=unlink(list,ranges);
    wr32(pool_at,pool_top);
    wr32(frame_at,g.frame);wr32(prim_at,g.prim_end);wr32(prim_limit_at,g.prim_limit);
    redrawing=true;
    BYTE camera[0x20];
    if(p&&p->camera_set&&t<1)blend_matrix(p->camera,g.camera,t,camera,true);else memcpy(camera,g.camera,0x20);
    store(camera_at,camera,0x20);
    if(!g.stage.empty()){
        // The sky turns a fixed amount per tick; give it the share of this frame.
        if(g.sky_set){
            int32_t step=p&&p->sky_set?int32_t(g.sky-p->sky):0;if(step>4096||step<-4096)step=0;
            wr32(sky_at,g.sky-(uint32_t)(int32_t)lroundf(step*(1-t)));
        }
        call_guest(cpu,stage_draw_rva,stack,nullptr,0);
    }
    for(const Shot& s:g.shots){
        const Shot* q=t<1?partner(p,s):nullptr;
        float moved=0;BYTE matrix[0x20];
        if(q){blend_matrix(q->matrix,s.matrix,t,matrix,false,&moved);if(moved>2500)q=nullptr;}
        if(!q){memcpy(matrix,s.matrix,0x20);if(t<1)++stat_alone;}
        store(s.actor+0x40,matrix,0x20);
        if(s.head_set)store(s.actor,s.head,sizeof(s.head));
        static const std::vector<BYTE> none;
        write_bones(s.skeleton,q?q->bones:none,s.bones,t);
        if(s.weapon){
            BYTE weapon[0x20];
            const Shot* w=q;
            {static int off=-1;if(off<0)off=GetFileAttributesA("FF8_geometry_noweapon.enabled")!=INVALID_FILE_ATTRIBUTES;if(off)w=nullptr;}
            if(w&&(jumps(w->weapon_matrix,s.weapon_matrix,true,4.f)||bones_jump(w->weapon_bones,s.weapon_bones))){w=nullptr;++stat_jumps;}
            if(w)blend_matrix(w->weapon_matrix,s.weapon_matrix,t,weapon);else memcpy(weapon,s.weapon_matrix,0x20);
            store(s.weapon+0x24,weapon,0x20);
            write_bones(s.weapon_skeleton,w?w->weapon_bones:none,s.weapon_bones,t);
        }
        const uint32_t arguments[]={s.actor};
        call_guest(cpu,actor_draw_rva,stack,arguments,1);
    }
    // The other models: carried to world space with each tick's own camera,
    // blended there, and returned through this frame's camera.
    Mat from_view,to_view,now_view=load(camera);
    const bool cameras=p&&p->camera_set&&g.camera_set&&inverse(load(p->camera),from_view)&&inverse(load(g.camera),to_view);
    for(const Extra& e:g.extras){
        const Extra* q=nullptr;
        if(t<1&&cameras&&p)for(const Extra& c:p->extras)if(c.args[0]==e.args[0]&&c.skeleton==e.skeleton&&c.ordinal==e.ordinal&&c.bones.size()==e.bones.size()){q=&c;break;}
        static std::vector<BYTE> out;out=e.bones;
        if(q){
            // A model that jumps (a new shot of the same summon) is not blended.
            float moved=0;
            const Mat a=mul(from_view,load(&q->bones[0x20])),b=mul(to_view,load(&e.bones[0x20]));mix(a,b,t,&moved);
            if(moved>4000)q=nullptr;
        }
        if(q){
            ++stat_extra_pairs;
            for(size_t at=0x20;at+0x20<=e.bones.size();at+=0x30){
                const Mat a=mul(from_view,load(&q->bones[at])),b=mul(to_view,load(&e.bones[at]));
                save(mul(now_view,mix(a,b,t,nullptr)),&out[at]);
            }
        }
        store(e.skeleton,out.data(),out.size());
        const uint32_t context=stack+0x40;
        store(context,e.context,sizeof(e.context));wr32(mesh_flag,0);
        const uint32_t arguments[]={e.args[0],context,e.args[2],e.args[3],rd32(prim_at)};
        call_guest(cpu,mesh_rva,stack,arguments,5);
        wr32(prim_at,reg(cpu,0));
    }
    redrawing=false;
    scratch_end=rd32(prim_at);
    stat_scratch=std::max(stat_scratch,scratch_end-g.prim_end);
    if(g.prim_limit-scratch_end<0x400)++stat_tight;
    wr32(frame_at,frame);wr32(prim_at,prim);wr32(prim_limit_at,limit);
    stat_time+=now()-began;
}
static bool in_actor=false;static unsigned stat_mesh=0,stat_mesh_unknown=0,stat_mesh_range=0;
static void __cdecl mesh(void* cpu){
    const auto original=(void(__cdecl*)(void*))((BYTE*)engine+mesh_rva);
    static int off=-1;if(off<0)off=GetFileAttributesA("FF8_geometry_noextras.enabled")!=INVALID_FILE_ATTRIBUTES;
    if(off||battle_stage<2||redrawing||in_actor||loop!=battle_loop){original(cpu);return;}
    Extra e;const uint32_t sp=reg(cpu,0x2c);
    for(int i=0;i<5;++i)e.args[i]=rd32(sp+4+4*i);
    const bool known=read_skeleton(e.args[0],e.skeleton,e.bones)&&native_pose::fetch(e.args[1],e.context,sizeof(e.context));
    e.prim_begin=e.args[4];
    original(cpu);
    e.prim_end=reg(cpu,0);
    Generation& g=current();
    ++stat_mesh;
    if(!known){++stat_mesh_unknown;return;}
    if(e.prim_end<=e.prim_begin||e.prim_end-e.prim_begin>0x40000||g.extras.size()>=96){++stat_mesh_range;return;}
    see_camera(g);
    for(const Extra& c:g.extras)if(c.args[0]==e.args[0]&&c.skeleton==e.skeleton)++e.ordinal;
    g.extras.push_back(std::move(e));++stat_extras;
}
static void (__cdecl *actor_draw_original)(void*);
static void __cdecl actor_draw(void* cpu){
    ++stat_seen;
    if(battle_stage<2||redrawing){actor_draw_original(cpu);return;}
    Shot shot;shot.actor=rd32(reg(cpu,0x2c)+4);shot.prim_begin=rd32(prim_at);
    Generation& g=current();see_camera(g);
    native_pose::fetch(shot.actor+0x40,shot.matrix,0x20);
    shot.head_set=native_pose::fetch(shot.actor,shot.head,sizeof(shot.head));
    read_skeleton(rd32(shot.actor+0x64),shot.skeleton,shot.bones);
    shot.weapon=rd32(shot.actor+0x78);
    if(shot.weapon){
        native_pose::fetch(shot.weapon+0x24,shot.weapon_matrix,0x20);
        read_skeleton(rd32(shot.weapon+4),shot.weapon_skeleton,shot.weapon_bones);
    }
    in_actor=true;actor_draw_original(cpu);in_actor=false;
    shot.prim_end=rd32(prim_at);
    if(shot.actor&&!shot.bones.empty()&&g.shots.size()<16)g.shots.push_back(std::move(shot));
}
// Called by the stage's own mesh draw (native_pose::draw_stage).
static uint32_t stage_begin=0;
static void stage_seen(void* cpu,bool after){
    if(battle_stage<2||redrawing)return;
    Generation& g=current();
    if(!after){
        see_camera(g);if(!g.sky_set){g.sky=rd32(sky_at);g.sky_set=true;}
        stage_begin=rd32(reg(cpu,0x2c)+0x14);return;
    }
    const uint32_t end=reg(cpu,0);
    if(stage_begin&&end>stage_begin&&end-stage_begin<0x40000&&g.stage.size()<8)g.stage.push_back({stage_begin,end});
}
// Which of a tick's four frames the engine drew last (0: none since it was read).
static int phase=0;
// Whether that frame is the first one shown of its tick.
static bool first=false;
// How many frames a tick is shown in: four, or two or one while four do not fit in the tick's
// fifteenth of a second (an effect of thousands of pieces, which the engine draws anew for each
// frame). The battle keeps its speed; the frames left out are the in-between ones.
static int frames_per_tick=4,showing=4;
// Four frames a tick make 60 a second, two make 30 (the menu's choice).
static int most_frames(){return battle_rate==30?2:4;}
static unsigned over_ticks=0,under_ticks=0,stat_reduced=0;
static BattleCost& cost=battle_cost;
static double left_at=0,left_swap=0;
// Whether the tick being drawn is shown blended from the one before (not across a camera cut).
static bool blending=false;
// Where in the frame being captured the engine's own pass began and ended.
static size_t draw_begin=0,draw_end=0;
static void (__cdecl *draw_original)(void*);
#ifdef GEO_QA_FULL
static bool qa_ignore_stack(){static const bool on=GetFileAttributesA("FF8_geometry_writecopy_test.enabled")!=INVALID_FILE_ATTRIBUTES;return on;}
#endif
static void __cdecl draw(void* cpu){
    if(battle_stage<2){draw_original(cpu);return;}
    const uint32_t entry=reg(cpu,0x2c),list=rd32(entry+4);
    // The engine is called below with arguments left on its stack. If they cannot be written there,
    // the tick is drawn once, as the game does.
    if(!native_pose::writable_guest(entry-0x120,4)||!native_pose::writable_guest(entry-0x100,4)){
#ifdef GEO_QA_FULL
        if(!qa_ignore_stack())
#endif
        {
        static bool told=false;if(!told){told=true;log("engine battle: the engine's stack cannot be written, battles keep the game's own frames\n");}
        draw_original(cpu);return;
        }
    }
    Generation& built=current();see_camera(built);
    built.frame=rd32(frame_at);built.prim_end=rd32(prim_at);built.prim_limit=rd32(prim_limit_at);
    Generation* g=nullptr;const Generation* p=nullptr;
    for(unsigned back=0;back<2&&!g;++back){
        Generation& c=generations[(serial+3-back)%3];
        if(c.serial!=serial-back||c.frame+ot_start!=list)continue;
        g=&c;const Generation& b=generations[(serial+2-back)%3];
        if(b.serial==serial-back-1)p=&b;
    }
    ++serial;++stat_ticks;drew=true;
    if(g&&g->shots.empty()&&g->stage.empty()&&g->extras.empty())g=nullptr;
    if(g&&p&&g->camera_set&&p->camera_set){
        float moved=0;const float angle=blend_matrix(p->camera,g->camera,.5f,nullptr,true,&moved);
        if(angle>.6f||moved>6000){++stat_cuts;p=nullptr;}
        else {stat_angle=std::max(stat_angle,angle);stat_move=std::max(stat_move,moved);}
    }
    // Without an earlier tick to come from (or across a camera cut) the tick
    // is simply shown for its whole length.
    if(!p)g=nullptr;
    live.clear();
    if(g){
        keep(camera_at,0x20);keep(sky_at,4);keep(stage_block,0xe0);
        for(const Shot& s:g->shots){
            keep(s.actor,0x60);keep(s.skeleton,s.bones.size());
            if(s.weapon){keep(s.weapon+0x24,0x20);keep(s.weapon_skeleton,s.weapon_bones.size());}
        }
        for(const Extra& e:g->extras)keep(e.skeleton,e.bones.size());
    }
    const uint32_t pool_top=rd32(pool_at);uint32_t scratch_end=0;
    if(g){
        // Whatever the engine added to this frame after its 3D pass must not
        // be written over by the redraw. The largest primitive is 0x34 bytes.
        const uint32_t late=highest(list,g->prim_end,g->prim_end+0x40000);
        if(late){stat_late_span=std::max(stat_late_span,late-g->prim_end);g->prim_end=(late+0x80)&~3u;++stat_late;}
    }
    blending=g!=nullptr;
    // Since the last tick was drawn: the game's own step and the showing of its last frame.
    // Time inside the system's swap is left out, where vertical sync waits for the screen.
    const double entered=now(),logic=left_at>0&&entered-left_at<.5?std::max(0.,entered-left_at-(real_swap_seconds-left_swap)):0;
    // Another battle, or this one after a pause, starts from all of them again.
    if(entered-left_at>=.5){frames_per_tick=most_frames();over_ticks=under_ticks=0;}
    // With the game's speed-up on, a tick lasts a third as long and is shown in one frame.
    const bool fast=boosted();
    const int shown=fast?1:frames_per_tick,stride=4/shown;double work=-real_swap_seconds;const unsigned late_before=late_frames;
    if(shown<most_frames()&&!fast)++stat_reduced;
    showing=shown;
    for(int k=stride;k<=4;k+=stride){
        wait_frame(fast?45.:15.*shown);
        const double began=now();
        if(g)render(cpu,entry-0x100,list,*g,p,k/4.f,pool_top,scratch_end);
        const double rendered=now();cost.redraw+=rendered-began;
        if(k==4)for(auto it=live.rbegin();it!=live.rend();++it)store(it->address,it->bytes.data(),it->bytes.size());
        if(g)list_primitives(list,g->prim_end,scratch_end);else listed_set=false;
        reg(cpu,0x2c)=entry;
        phase=k;first=k==stride;
        const double walked=now();cost.list+=walked-rendered;
        draw_begin=building.ops.size();
        
        draw_original(cpu);++stat_frames;

        draw_end=building.ops.size();
        const double drawn=now();cost.draw+=drawn-walked;
        if(k<4){const double swapped=real_swap_seconds;present_and_begin(cpu,entry-0x100);cost.present+=now()-drawn-(real_swap_seconds-swapped);
        }
        work+=now()-began;
    }
    ++cost.ticks;cost.frames+=shown;cost.logic+=logic;cost.late+=late_frames-late_before;
    // Three ticks in a row whose frames came late halve the frames (a late tick or two is a file
    // being read, not the scene). Four ticks in which twice as many would have fitted, by what
    // each frame cost, bring them back.
    if(!fast){
        work+=real_swap_seconds;
        const double tick=1./15,each=std::max(0.,work)/shown;const unsigned late=late_frames-late_before;
        if(shown>1&&late>=(unsigned)std::max(1,shown-1)){under_ticks=0;if(++over_ticks>=3){frames_per_tick=shown/2;over_ticks=0;}}
        else if(shown<most_frames()&&!late&&shown*2*each+logic<tick*.85){over_ticks=0;if(++under_ticks>=4){frames_per_tick=shown*2;under_ticks=0;}}
        else over_ticks=under_ticks=0;
    }
    left_at=now();left_swap=real_swap_seconds;
    reg(cpu,0x2c)=entry+4;
}
static void report(char* line,size_t size){
    {char note[120];snprintf(note,sizeof(note),"engine battle weapon jumps %u max move %.0f scale %.2f angle %.2f\n",stat_jumps,stat_jump_move,stat_jump_scale,stat_jump_angle);
     if(stat_jumps||stat_jump_move>600||stat_jump_angle>1)log(note);stat_jumps=0;stat_jump_move=stat_jump_scale=stat_jump_angle=0;}
    if(stat_late){char note[96];snprintf(note,sizeof(note),"engine battle late primitives in %u ticks, up to %u bytes past the 3D pass\n",stat_late,stat_late_span);log(note);stat_late_span=0;}
    if(stat_reduced){char note[96];snprintf(note,sizeof(note),"engine battle ticks shown in fewer than four frames: %u (now %d per tick)\n",stat_reduced,frames_per_tick);log(note);stat_reduced=0;}
    snprintf(line,size,"engine battle late %u actors seen %u extras %u paired %u (mesh calls %u unknown %u empty %u) ticks %u frames %u cuts %u unpaired %u | camera max angle %.3f move %.0f | redraw %.2f ms/frame removed %u/frame scratch %u tight %u\n",
        stat_late,stat_seen,stat_extras,stat_extra_pairs,stat_mesh,stat_mesh_unknown,stat_mesh_range,stat_ticks,stat_frames,stat_cuts,stat_alone,stat_angle,stat_move,stat_frames?stat_time*1000/stat_frames:0.,stat_frames?stat_removed/stat_frames:0,stat_scratch,stat_tight);
    stat_late=stat_extras=stat_extra_pairs=stat_mesh=stat_mesh_unknown=stat_mesh_range=0;stat_seen=stat_ticks=stat_frames=stat_cuts=stat_alone=stat_removed=stat_tight=0;stat_angle=stat_move=0;stat_time=0;stat_scratch=0;
}
}
// The swirl that opens a battle. The engine draws it from a step counter it
// advances every 33 ms (72 or 81 steps). Here the engine draws it every 1/60 s
// and the counter advances every second frame; on the frames in between the
// engine's own drawing routines receive the position half a step further.
namespace encounter {
using battle::rd32;using battle::wr32;using battle::reg;
static constexpr Edition counter_at={0x204e2e8,0x25523c8};
static unsigned fine=0,count=0,frames=0;static float fraction=0;static double stepped_at=0;
static void (__cdecl *original[2])(void*);
static void (__cdecl *spin_original)(void*);
static void (__cdecl *wipe_original)(void*);
static void (__cdecl *flash_original)(void*);
static void (__cdecl *color_original)(void*);
template<int N> static void __cdecl step(void* cpu){
    // At 30 it is the game's own: it already draws the swirl 30 times a second.
    if(battle_stage<2||battle_rate==30){original[N](cpu);return;}
    count=rd32(reg(cpu,0x2c)+4);
    if(boosted()){
        // The game's speed-up: its swirl takes a step every 11 ms. Whole steps, 90 a second, the counter left to the game.
        wait_frame(90.);fraction=0;fine=2*count+2;++frames;stepped_at=now();
        original[N](cpu);return;
    }
    if(fine/2!=count)fine=2*count;
    wait_frame(60.);
    fraction=(fine&1)*.5f;
    // The engine adds one after this call: leave it at the step of the next frame.
    wr32(counter_at,((fine+1)>>1)-1);
    ++fine;++frames;stepped_at=now();
    original[N](cpu);
    fraction=0;
}
static void add(void* cpu,float amount,float limit){
    if(battle_stage<2||fraction<=0)return;
    const uint32_t at=reg(cpu,0x2c)+8;float value=0;
    if(!native_pose::fetch(at,&value,4))return;
    value=std::min(limit,value+fraction*amount);store(at,(const BYTE*)&value,4);
}
static void __cdecl spin(void* cpu){add(cpu,.05f,1e9f);spin_original(cpu);}
static void __cdecl wipe(void* cpu){add(cpu,.02f,1e9f);wipe_original(cpu);}
static void __cdecl flash(void* cpu){add(cpu,.0125f,1.f);flash_original(cpu);}
// Second variant: the screen clears towards white from step 60.
static void __cdecl color(void* cpu){
    if(battle_stage>=2&&fraction>0&&count>=0x3c){
        const uint32_t at=rd32(reg(cpu,0x2c)+4);float c[3];
        if(at&&native_pose::fetch(at,c,12)){for(float& v:c)v+=fraction*.05f;store(at,(const BYTE*)c,12);}
    }
    color_original(cpu);
}
}
