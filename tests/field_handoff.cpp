#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace motion=rate::field_motion;
namespace steer=rate::field_steering;
namespace stick=geo::retro_panel::field_stick;

// Two leaders take turns using the same model and field, with non-default
// idle / walk / run selectors. The other actor never owns the player's input.
constexpr uint32_t list=0x10000,model=0x10600,clips=0x10800;
constexpr BYTE idle=9,run=11,special=38;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(16*4096);
static unsigned used=0;
template<class T>static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<16);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(address&4095));
}
static uint32_t player(){return list+cell<uint16_t>(rate::player_index)*motion::stride;}
static uint32_t frame(){return cell<uint32_t>(rate::field_frames);}
static int root,angle;
static void __cdecl draw(void*){
    root=cell<int16_t>(cell<uint32_t>(model+8));
    angle=cell<uint16_t>(model+0x1c);
}
static void tick(BYTE clip,BYTE heading,bool hit=false){
    const auto actor=player(),data=clips+32u*clip;
    ++cell<uint32_t>(rate::field_frames);
    rate::observe_field_tick(1,frame());
    cell<BYTE>(actor+0x23f)=cell<BYTE>(actor+0x241)=heading;
    if(clip==run)cell<int32_t>(actor+0x190)+=4096;
    cell<uint32_t>(model+8)=data;
    cell<uint16_t>(model+0xc)=clip==run?32:16;
    cell<uint16_t>(model+0x1c)=uint16_t((heading+64)<<4);
    cell<uint16_t>(model+0x7e)=clip;
    cell<int16_t>(data)=clip;
    if(hit)rate::field_contact::hit={actor,frame(),27};
    BYTE before[4096];
    memcpy(before,&cell<BYTE>(list),sizeof(before));
    rate::pose(nullptr);
    assert(!memcmp(before,&cell<BYTE>(list),sizeof(before)));
}
static void blocked(){
    rate::reset_field_animation();
    cell<uint16_t>(motion::buttons)=0x1000;
    tick(run,64);
    tick(idle,0,true);
    assert(root==run&&angle==2048);
}
static BYTE direction(uint32_t actor){
    return steer::resolve(actor+0x23f,0,stick::current(frame()));
}
int main(){
    geo::native_pose::guest_page_table=pages;
    geo::display_settings.smooth_field_animations=true;
    rate::test=true;rate::select(60);rate::pose_original=draw;
    cell<uint16_t>(engine_layout->field)=27;
    cell<uint32_t>(rate::others)=list;cell<BYTE>(rate::other_count)=2;
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0;
    cell<BYTE>(motion::locked)=0;
    cell<uint32_t>(rate::models+12)=model;cell<uint16_t>(model+0xe)=2;
    for(uint32_t a:{list,list+motion::stride}){
        cell<BYTE>(a+0x256)=3;
        for(int i=0;i<3;++i)cell<BYTE>(a+0x24f+i)=idle+i;
    }
    XINPUT_STATE pad{};
    pad.Gamepad.sThumbLX=10000;pad.Gamepad.sThumbLY=30000;
    // The menu, battle, map or card game can run without calling pose().
    // Pull the controller before the field resumes on the very next tick.
    for(int mode:{6,3,2,geo::card_transition::mode}){
        blocked();
        stick::observe(0,ERROR_SUCCESS,&pad,false,frame());
        assert(direction(player())==243);
        rate::observe_field_tick(mode,frame());
        assert(direction(player())==0&&!steer::requested(player(),frame()));
        stick::observe(0,ERROR_DEVICE_NOT_CONNECTED,nullptr,false,frame());
        tick(idle,0);
        assert(root==idle&&angle==1024&&direction(player())==0);
    }
    for(int speed:{0,30,60}){
        blocked();
        if(speed==60)assert(rate::lend(true));else rate::select(speed);
        assert(!motion::animations_enabled());
        if(speed==60)assert(rate::lend(false));else rate::select(60);
        tick(idle,0);
        assert(root==idle&&angle==1024);
    }
    blocked();
    tick(special,32);
    assert(root==special&&angle==1536);
    tick(idle,0);
    assert(root==idle&&angle==1024);
    // A new run followed by idle can still be in the old contact window.
    // The game can also confirm new contact on the very first run tick.
    enum Change { leader,script,reset };
    for(auto change:{leader,script,reset})for(bool fresh:{false,true}){
        blocked();
        auto& index=cell<uint16_t>(rate::player_index);
        if(change==leader)index^=1;
        if(change==script)++cell<uint16_t>(player()+motion::script);
        if(change==reset)rate::field_locomotion::reset();
        tick(run,64,fresh);
        stick::observe(0,ERROR_SUCCESS,&pad,false,frame());
        assert(direction(player())==243&&direction(list+(index^1)*motion::stride)==0);
        tick(idle,0);
        assert(root==(fresh?run:idle));
        assert(rate::field_locomotion::history.stride.blocked==unsigned(fresh));
    }
    puts("Field control handoff, mode transitions and controller disconnect passed.");
}
