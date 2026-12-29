#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace locomotion=rate::field_locomotion;
namespace motion=rate::field_motion;
namespace mem=geo::native_pose;

// Compare the physical rotation, since multiple packed triples produce
// the same joint. The field builder composes Rx Ry Rz (EFIGS D80380).
struct Joint {int x,y,z;};
struct Rotation {double m[9];};
static Rotation matrix(Joint v){
    constexpr double unit=3.14159265358979323846/512;
    const double cx=std::cos(v.x*unit),sx=std::sin(v.x*unit);
    const double cy=std::cos(v.y*unit),sy=std::sin(v.y*unit);
    const double cz=std::cos(v.z*unit),sz=std::sin(v.z*unit);
    return {{cy*cz,-cy*sz,sy,
             cx*sz+sx*sy*cz,cx*cz-sx*sy*sz,-sx*cy,
             sx*sz-cx*sy*cz,sx*cz+cx*sy*sz,cx*cy}};
}
static void same_rotation(Joint a,Joint b){
    const auto left=matrix(a),right=matrix(b);
    double squared=0;
    for(int i=0;i<9;++i){
        const double d=left.m[i]-right.m[i];
        squared+=d*d;
    }
    assert(squared<.0004); // less than 0.82 degrees, allowing ten-bit rounding
}
static uint32_t pack(Joint v,unsigned flags){
    const unsigned x=v.x&1023,y=v.y&1023,z=v.z&1023;
    return (x&255)|((y&255)<<8)|((z&255)<<16)|
           ((x>>8)<<24)|((y>>8)<<26)|((z>>8)<<28)|((flags&3)<<30);
}
static Joint unpack(uint32_t p){
    return {int((p&255)|((p>>16)&768)),int(((p>>8)&255)|((p>>18)&768)),
            int(((p>>16)&255)|((p>>20)&768))};
}
static Joint alternate(Joint v){return {v.x+512,512-v.y,v.z+512};}

struct Frame {BYTE root[8];uint32_t joints[5];};
static_assert(sizeof(Frame)==28);
static constexpr Joint rest[]={{0,0,0},{0,192,0},{76,247,931},{350,256,71},{40,768,780}};
static constexpr uint32_t list=0x10000,actor=list+motion::stride,model=0x11000;
static constexpr uint32_t idle=0x12000,run=0x13000;
static Frame standing,running[20],shown;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(24*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& page=pages[address/4096];
    if(!page){assert(used<24);page=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(page+(address&4095));
}
static void build(bool advancing){
    rate::reset_field_animation();
    for(unsigned i=0;i<8;++i)standing.root[i]=BYTE(20+i);
    for(unsigned k=0;k<std::size(rest);++k)standing.joints[k]=pack(rest[k],k);
    for(unsigned i=0;i<std::size(running);++i){
        auto& frame=running[i];
        for(unsigned j=0;j<8;++j)frame.root[j]=BYTE(80+j);
        for(unsigned k=0;k<std::size(rest);++k){
            Joint v=rest[k];
            // In the moving case, keyframes 1 and 2 straddle a change in
            // representation. Only the first joint really turns.
            if(!advancing||i>=2){
                if(advancing&&k==0)v.z+=32;
                if(k==3){v.x+=211;v.z-=211;}       // pitch +90 degrees
                else if(k==4){v.x+=211;v.z+=211;}  // pitch -90 degrees
                else v=alternate(v);
            }
            frame.joints[k]=pack(v,i+k+1);
        }
        cell<Frame>(run+i*sizeof(Frame))=frame;
    }
    cell<Frame>(idle)=standing;
}
static unsigned draws=0;
static void __cdecl draw(void*){
    const uint32_t data=cell<uint32_t>(model+8);
    const unsigned index=cell<uint16_t>(model+0x52)>>4;
    const auto& authored=data==idle?standing:running[index];
    shown=cell<Frame>(data+index*sizeof(Frame));++draws;
    const auto& position=locomotion::history.stride.blocked?running[0]:authored;
    assert(!memcmp(shown.root,position.root,6));
    assert(!memcmp(shown.root+6,authored.root+6,2));
    for(unsigned k=0;k<std::size(rest);++k)
        assert((shown.joints[k]>>30)==(authored.joints[k]>>30));
}
static void tick(uint32_t data,int cursor,int turn=0,bool blocked=false){
    const bool moving=data==run;
    const auto frame=++cell<uint32_t>(rate::field_frames);
    if(blocked)rate::field_contact::hit={actor,frame,27};
    if(moving)cell<int32_t>(actor+0x190)+=8192;
    cell<uint16_t>(motion::buttons)=moving||blocked?0x1000:0;
    cell<uint32_t>(model+8)=data;
    cell<uint16_t>(model+0xc)=moving?320:16;
    cell<uint16_t>(model+0x7e)=moving?2:0;
    cell<uint16_t>(actor+0x206)=cell<uint16_t>(model+0x52)=uint16_t(cursor);
    Frame prior{};
    for(int repeat=0;repeat<2;++repeat){
        const unsigned before=draws;
        rate::pose(nullptr);
        assert(draws==before+1);
        assert(cell<uint16_t>(model+0x52)==cursor&&cell<uint16_t>(actor+0x206)==cursor);
        assert(cell<int16_t>(actor+0x208)==8&&cell<uint32_t>(model+8)==data);
        assert(!memcmp(&standing,&cell<Frame>(idle),sizeof(standing)));
        assert(!memcmp(running,&cell<Frame>(run),sizeof(running)));
        if(repeat)assert(!memcmp(&prior,&shown,sizeof(prior)));
        prior=shown;
        for(unsigned k=0;k<std::size(rest);++k){
            auto expected=rest[k];
            if(k==0)expected.z+=turn;
            same_rotation(unpack(shown.joints[k]),expected);
        }
    }
}
int main(){
    mem::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);rate::pose_original=draw;
    geo::display_settings.smooth_field_animations=true;
    cell<uint16_t>(engine_layout->field)=27;
    cell<uint32_t>(rate::others)=list;cell<uint8_t>(rate::other_count)=2;
    cell<uint16_t>(rate::player_index)=1;cell<uint8_t>(actor+0x256)=7;
    cell<uint8_t>(motion::locked)=0;cell<uint32_t>(rate::field_dialogue::state_ptr)=0;
    cell<uint8_t>(actor+0x250)=1;cell<uint8_t>(actor+0x251)=2;
    cell<int16_t>(actor+0x208)=8;
    cell<uint32_t>(rate::models+7*4)=model;cell<uint16_t>(model+0xe)=6;

    // Every joint is stationary, including across a release at 24/320.
    // Different representations must never create intermediate movement.
    for(int count=1;count<=6;++count){
        build(false);tick(idle,0);
        for(int t=0;t<count;++t)tick(run,t*8);
        for(unsigned t=0;t<locomotion::duration;++t)tick(idle,0);
    }
    // No clip transition here. Exercise the standard fractional pose path.
    build(true);tick(run,16);tick(run,24,16);tick(run,32,32);
    // Release at 24/320, four ticks into a six-tick start. The 16-unit
    // turn is visible as 12 units. Continue the stop from that orientation.
    build(true);tick(idle,0);tick(run,0);tick(run,8);tick(run,16);tick(run,24,12);
    for(int angle:{11,9,6,3,1,0})tick(idle,0,angle);
    // A blocked step resets the engine cursor. On resuming, the displayed
    // stride still samples 24/320 while the native cursor reads 8/320.
    build(true);tick(run,0);tick(run,8);tick(run,16);
    tick(idle,0,0,true);
    const unsigned resumes=locomotion::resumes;
    tick(run,8,16);assert(locomotion::resumes==resumes+1);
    tick(run,16,32);
    puts("Field joint orientations, brief taps, fractional frames and contact recovery passed.");
}
