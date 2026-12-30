#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace turn=rate::field_turn_pose;
namespace mem=geo::native_pose;
namespace motion=rate::field_motion;
// Synthetic field. The player is actor 1, model slot 7. An NPC uses
// the same clip, with a separate orientation and model record.
static constexpr uint32_t list=0x10000,actor=list+motion::stride,slot=7,model=0x11000;
static constexpr uint32_t npc=0x11200,clip=0x12000,walk=0x12100,dialogue=0x13000;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(32*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<32);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(address&4095));
}
static int yaw(int facing){return ((facing+64)<<4)&4095;}
static int seen;
static BYTE native_actor[motion::stride],native_model[0x80];
static void __cdecl draw(void*){
    const uint16_t angle=cell<uint16_t>(model+0x1c);
    assert((angle>>12)==(native_model[0x1d]>>4));
    seen=angle&4095;
    assert(!memcmp(native_actor,&cell<BYTE>(actor),sizeof(native_actor)));
    assert(!memcmp(native_model,&cell<BYTE>(model),0x1c));
    assert(!memcmp(native_model+0x1e,&cell<BYTE>(model+0x1e),sizeof(native_model)-0x1e));
    assert(cell<uint16_t>(npc+0x1c)==0x5678);
    if(cell<uint32_t>(model+8)==walk)assert(cell<int16_t>(walk)==10);
}
static int tick(int facing,bool keys=true,int dx=0,unsigned elapsed=1,int move=-1,int mismatch=0,
                uint16_t directions=0x1000){
    cell<uint32_t>(rate::field_frames)+=elapsed;
    cell<int32_t>(actor+0x190)+=dx;
    cell<uint16_t>(motion::buttons)=keys?directions:0;
    cell<uint8_t>(actor+0x23f)=uint8_t(move<0?facing:move);
    cell<uint8_t>(actor+0x241)=uint8_t(facing);
    cell<uint16_t>(model+0x1c)=uint16_t(0xa000|(((facing+64)<<4)+mismatch));
    memcpy(native_actor,&cell<BYTE>(actor),sizeof(native_actor));
    memcpy(native_model,&cell<BYTE>(model),sizeof(native_model));
    seen=-1;rate::pose(nullptr);
    assert(seen>=0&&!memcmp(native_actor,&cell<BYTE>(actor),sizeof(native_actor)));
    assert(!memcmp(native_model,&cell<BYTE>(model),sizeof(native_model)));
    return seen;
}
static void sweep(int from,int to){
    turn::reset();
    const auto prior=turn::blends;
    int old=tick(from,false);
    auto shortest=[](int a,int b){return std::min(std::abs(a-b),4096-std::abs(a-b));};
    const int distance=shortest(old,yaw(to));
    int total=0,frames=0;
    do{
        const int shown=tick(to,frames==0);
        assert(tick(to,frames==0,0,0)==shown); // no extra elapsed tick
        const int step=shortest(old,shown);
        assert(step>0&&step<distance);
        total+=step;old=shown;
        assert(total<=distance&&++frames<=7);
    }while(old!=yaw(to));
    assert(total==distance&&frames>=4&&turn::blends==prior+frames-1);
}
static void moving_arcs(){
    // Exercise every pair of stick headings, including the wrap and both
    // sides of a U-turn. Bound time spent facing away from actual motion.
    for(int i=0;i<256;++i)for(int j=0;j<256;++j){
        auto& h=turn::history;
        h={};h.shown=h.target=yaw(i);
        const int delta=turn::arc(h.shown,yaw(j)),distance=std::abs(delta);
        const int frames=distance<256?1:distance<=1024?3:4;
        int swept=0,error=0;
        for(int tick=1;tick<=frames;++tick){
            const int prior=h.shown;
            turn::advance(yaw(j),true);
            const int step=turn::arc(prior,h.shown);
            assert(!distance||step*delta>0);
            assert(std::abs(step)<=683); // 60 degrees
            swept+=step;
            const int left=std::abs(turn::arc(h.shown,yaw(j)));
            if(tick>=2)assert(left<1024);
            error+=left;
        }
        assert(h.shown==yaw(j)&&swept==delta&&error*4<=distance*5);
    }
}
static void contact_turns(){
    // Give the player distinct idle, walk and run selectors. Only the
    // first rejected step gets a probe. Check later retries and redraws.
    constexpr uint32_t run=0x12200,idle=0x12300;
    cell<uint8_t>(actor+0x250)=1;cell<uint8_t>(actor+0x251)=2;
    auto moving=[](bool on){
        cell<uint16_t>(model+0x7e)=on?2:0;
        cell<uint32_t>(model+8)=on?run:idle;
        cell<uint16_t>(model+0xc)=on?64:16;
        cell<uint16_t>(model+0x52)=on?8:0;
    };
    auto hit=[](){
        rate::field_contact::hit={actor,cell<uint32_t>(rate::field_frames)+1,cell<uint16_t>(engine_layout->field)};
    };
    rate::reset_field_animation();
    moving(true);
    assert(tick(0,true,4096)==yaw(0));
    for(int cycle=0;cycle<32;++cycle){
        moving(false);hit();
        for(int facing:{32,224,32,224,0}){
            assert(tick(facing)==yaw(0));
            assert(tick(facing,true,0,0)==yaw(0));
        }
        moving(true);
        assert(tick(0,true,4096)==yaw(0));
    }
    // A blocked reversal starts at once. Corrected headings on subsequent
    // retries must not cancel it. Finish promptly once travel resumes.
    moving(false);hit();
    int last=tick(128,true,0,1,-1,0,0x4000);
    assert(last!=yaw(0)&&last!=yaw(128));
    assert(tick(96,true,0,1,-1,0,0x4000)!=last);
    moving(true);
    for(int i=0;i<4;++i)tick(128,true,-4096,1,-1,0,0x4000);
    assert(seen==yaw(128));
    // Discrete movement back to the original heading after one small tap
    // should leave no residual turn on the released frame.
    assert(tick(160,true,4096)!=yaw(160));
    assert(tick(128,true,-4096)==yaw(128));
    moving(false);assert(tick(128,false)==yaw(128));
    // A remapped stick need not set direction bits. Check wrap, noise
    // around zero, slow deliberate changes and a direct reversal.
    rate::reset_field_animation();
    auto stick=[](int x,int y=31000){
        auto& frame=cell<uint32_t>(rate::field_frames);
        ++frame;
        const int result=rate::field_steering::resolve(actor+0x23f,y>0?0:128,{x,y});
        --frame;
        return result;
    };
    moving(true);assert(stick(760)==255&&tick(255,false,4096)==yaw(255));
    moving(false);hit();
    assert(stick(0)==0&&tick(32,false)==yaw(255));
    assert(stick(-760)==1&&tick(224,false)==yaw(255));
    assert(stick(-1520)==2&&tick(2,false)==yaw(2));
    assert(stick(0,-31000)==128);
    last=tick(128,false);
    assert(last!=yaw(2)&&last!=yaw(128));
    // Release and a real script direction change always take precedence.
    assert(tick(64,false)==yaw(64));
    rate::reset_field_animation();
    assert(tick(0)==yaw(0));
    assert(tick(64)!=yaw(0)); // stationary turn away from NPCs
}
int main(){
    mem::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);
    rate::pose_original=draw;
    cell<uint16_t>(engine_layout->field)=27;
    cell<uint32_t>(rate::others)=list;
    cell<uint8_t>(rate::other_count)=2;
    cell<uint16_t>(rate::player_index)=1;
    cell<uint8_t>(actor+0x256)=slot;
    cell<uint8_t>(motion::locked)=0;
    cell<uint32_t>(rate::field_dialogue::state_ptr)=dialogue;
    cell<uint8_t>(dialogue+0xd3)=0;
    cell<uint32_t>(rate::models)=npc;
    cell<uint32_t>(rate::models+slot*4)=model;
    for(uint32_t address:{model,npc}){
        cell<uint32_t>(address+8)=clip;
        cell<uint16_t>(address+0xc)=16;
        cell<uint16_t>(address+0xe)=3;
    }
    cell<uint32_t>(clip)=0xabcdef;
    cell<uint16_t>(npc+0x1c)=0x5678;
    geo::display_settings.smooth_field_animations=false;
    assert(tick(0)==yaw(0)&&tick(64)==yaw(64));
    geo::display_settings.smooth_field_animations=true;
    for(int i=0;i<256;i+=32)for(int j=0;j<256;j+=32)if(i!=j)sweep(i,j);
    // Fine continuous steering follows the native direction without delay.
    turn::reset();
    for(int i=0;i<300;++i)assert(tick(i&255,false,4096)==yaw(i&255));
    // Analog travel without mapped button bits, frame rollover, reversals
    // and a moving destination that must converge on the original deadline.
    turn::reset();cell<uint32_t>(rate::field_frames)=UINT32_MAX-1;
    tick(0,false);
    const int first=tick(64,false,4096);
    assert(first>yaw(0)&&first<yaw(64));
    const int reversed=tick(224,false,4096);
    assert(reversed<first&&reversed>yaw(224));
    for(int i=1;i<=5;++i)tick(224+i,false,4096);
    assert(seen==yaw(229));
    // A one-tick analog tap can start a turn and a walk transition on a
    // fractional keyframe. Let the turn finish when idle replaces walk.
    turn::reset();rate::field_locomotion::reset();tick(0,false);
    cell<int16_t>(walk+16)=20;
    cell<uint32_t>(model+8)=walk;
    cell<uint16_t>(model+0xc)=32;cell<uint16_t>(model+0x52)=8;
    const auto transitions=rate::field_locomotion::transitions;
    assert(tick(64,false,4096)==first);
    assert(rate::field_locomotion::transitions==transitions+1&&cell<int16_t>(walk)==0);
    cell<uint32_t>(model+8)=clip;
    cell<uint16_t>(model+0xc)=16;cell<uint16_t>(model+0x52)=0;
    const int released=tick(64,false);
    assert(released>first&&released<yaw(64));
    for(int i=0;i<3;++i)tick(64,false);
    assert(seen==yaw(64));
    // Stationary scripted direction, mismatched motion, independent Euler
    // rotation, stale frames, field changes, duplicate mutation and warps.
    assert(tick(32,false)==yaw(32)&&tick(0,false,4096,1,32)==yaw(0));
    assert(tick(64,true,0,1,-1,16)==yaw(64)+16&&tick(0)==yaw(0));
    assert(tick(64,true,0,2)==yaw(64)&&tick(0,true,0,0)==yaw(0));
    assert(tick(64,true,64*4096)==yaw(64));
    ++cell<uint16_t>(engine_layout->field);assert(tick(0)==yaw(0));
    ++cell<uint16_t>(actor+motion::script);assert(tick(64)==yaw(64));
    // Vertical movement alone is not a steering request. A diagonal warp
    // must reset the pose even if each axis is within the distance limit.
    cell<int32_t>(actor+0x198)+=4096;
    assert(tick(0,false)==yaw(0));
    cell<int32_t>(actor+0x194)+=48*4096;
    assert(tick(64,true,48*4096)==yaw(64));
    // A rebuild at a new position in the same tick invalidates the arc.
    assert(tick(0)!=yaw(0));
    assert(tick(0,true,1,0)==yaw(0));
    auto suspend=[](auto change){
        turn::reset();tick(0);assert(tick(64)!=yaw(64));
        change(true);assert(tick(64)==yaw(64));
        change(false);assert(tick(0)==yaw(0));
    };
    suspend([](bool on){cell<uint8_t>(actor+0x240)=on;});
    suspend([](bool on){cell<uint16_t>(model+0x1a)=on;});
    suspend([](bool on){cell<uint8_t>(model+0x60)=on;});
    suspend([](bool on){cell<uint32_t>(rate::models)=on?model:npc;});
    suspend([](bool on){cell<uint8_t>(motion::locked)=on;});
    suspend([](bool on){cell<uint8_t>(dialogue+0xd3)=on?2:0;});
    suspend([](bool on){geo::retro_panel::open=on;});
    suspend([](bool on){rate::field=!on;});
    suspend([](bool on){rate::select(on?30:60);});
    suspend([](bool on){assert(rate::lend(on));});
    suspend([](bool on){geo::display_settings.smooth_field_animations=!on;});
    suspend([](bool on){engine_layout=&engine_layouts[on?1:0];});
    suspend([](bool on){mem::guest_page_cache[model>>12].writable=!on;});
    turn::reset();tick(0);assert(tick(64)!=yaw(64));
    rate::observe_field_tick(2,7);rate::observe_field_tick(1,8);
    assert(tick(0)==yaw(0));
    moving_arcs();
    contact_turns();
    puts("Field turn arcs, fine steering, reversals, script guards and native yaw restoration passed.");
}
