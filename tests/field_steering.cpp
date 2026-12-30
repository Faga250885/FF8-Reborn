#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace turn=rate::field_steering;
namespace panel=geo::retro_panel;
namespace pad=panel::field_stick;
namespace motion=rate::field_motion;
static constexpr uint32_t list=0x10000,actor=list+motion::stride,angle_address=actor+0x23f;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(16*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<16);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(address&4095));
}

static XINPUT_STATE input{};
static DWORD WINAPI poll(DWORD id,XINPUT_STATE* state){
    if(id!=0)return ERROR_DEVICE_NOT_CONNECTED;
    *state=input;return ERROR_SUCCESS;
}
static void sample_test(){
    auto& s=input.Gamepad;
    s.sThumbLX=10000;s.sThumbLY=30000;
    XINPUT_STATE state{};
    panel::game_read=poll;
    assert(panel::game_pad(0,&state)==ERROR_SUCCESS);
    assert(state.Gamepad.sThumbLX==s.sThumbLX&&state.Gamepad.sThumbLY==s.sThumbLY);
    assert(pad::current(GetTickCount()).x==s.sThumbLX);
    s.wButtons=XINPUT_GAMEPAD_DPAD_UP;
    assert(panel::game_pad(0,&state)==ERROR_SUCCESS&&pad::current(GetTickCount()).y==0);
    s.wButtons=0;
    pad::observe(0,0,&input,false,0xfffffff0);
    assert(pad::current(34).y==30000&&pad::current(35).y==0);
    pad::observe(1,0,&input,false,0xfffffff0);
    state={};
    pad::observe(0,0,&state,false,0);
    assert(!pad::current(0).y&&!pad::current(1).y);
    pad::observe(1,0,&input,false,100);
    pad::observe(0,0,&state,false,101);
    assert(!pad::current(100).x);
    state={};
    pad::observe(0,0,&state,false,100);
    assert(!pad::current(101).y);
    pad::observe(0,ERROR_DEVICE_NOT_CONNECTED,nullptr,false,101);
    assert(pad::current(101).x==10000);
    for(auto* flag:{&panel::capture_pad,&panel::release_pad[1]}){
        *flag=true;
        assert(!pad::current(104).x);
        pad::observe(1,0,&input,false,102);
        *flag=false;
        assert(!pad::current(103).x);
        pad::observe(1,0,&input,false,104);
    }
    assert(panel::game_pad(1,&state)==ERROR_DEVICE_NOT_CONNECTED&&!pad::current(105).x);
}
int main(){
    sample_test();
    geo::native_pose::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);
    cell<uint16_t>(rate::player_index)=1;
    cell<uint32_t>(rate::others)=list;
    cell<uint8_t>(rate::other_count)=2;
    cell<uint8_t>(motion::locked)=0;
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0x14000;
    cell<uint8_t>(0x140d3)=0;
    cell<uint8_t>(angle_address+1)=0;
    const pad::Axes stick{10000,30000};
    auto check=[&](){return turn::resolve(angle_address,0,stick);};
    geo::display_settings.smooth_field_animations=false;assert(check()==0);
    geo::display_settings.smooth_field_animations=true;
    uint32_t base=0;
    assert(rate::entity_count(base)==2&&base==list);
    uint16_t player;
    assert(motion::read(rate::player_index,player)&&player==1);
    uint8_t b;
    assert(motion::read(motion::locked,b)&&!b);
    assert(motion::read(angle_address+1,b)&&!b);
    assert(motion::read(rate::field_dialogue::state_ptr,base)&&base==0x14000);
    assert(motion::read(base+0xd3,b)&&!b);
    // Up is 0, left is 64. FFVIII tests each axis independently.
    constexpr int directions[3][3]={{96,128,160},{64,-1,192},{32,0,224}};
    for(int i=0;i<256;++i){
        const double rad=i*3.14159265358979323846/128;
        const int x=int(std::lround(-31000*std::sin(rad))),y=int(std::lround(31000*std::cos(rad)));
        auto index=[](int n){return n>=16384?2:n<=-16384?0:1;};
        const int native=directions[index(y)][index(x)];
        assert(native>=0);
        input.Gamepad.sThumbLX=SHORT(x);input.Gamepad.sThumbLY=SHORT(y);
        XINPUT_STATE state{};
        assert(panel::game_pad(0,&state)==ERROR_SUCCESS);
        const auto sampled=pad::current(DWORD(pad::samples[0].load()>>32));
        const uint32_t frame=cell<uint32_t>(rate::field_frames)=UINT32_MAX-128+i;
        const auto got=turn::resolve(angle_address,native,sampled);
        if(got!=i)fprintf(stderr,"expected %d got %d from %d x %d y %d reads %u matched %u\n",i,int(got),native,x,y,turn::reads,turn::aligned);
        assert(got==i);
        assert(turn::requested(actor,frame)&&turn::input_heading==i);
        assert(!turn::requested(actor,frame+1)&&!turn::requested(list,frame));
        const uint8_t other=uint8_t(native+32);
        assert(turn::resolve(angle_address,other,{x,y})==other);
        assert(turn::input_heading==i);
    }
    assert(turn::aligned==256&&turn::intermediate==248);
    uint8_t result;
    assert(!turn::angle({16383,-16383},128,result));
    assert(turn::angle({16384,-16383},192,result)&&result==160);
    assert(turn::angle({-16384,16383},64,result)&&result==32);
    assert(turn::angle({-32768,-32768},96,result)&&result==96);
    assert(check()==243);
    assert(turn::resolve(angle_address-motion::stride,0,stick)==0);
    for(auto* flag:{&cell<uint8_t>(motion::locked),&cell<uint8_t>(0x140d3),&cell<uint8_t>(angle_address+1)}){
        *flag=1;assert(check()==0);*flag=0;
    }
    cell<uint32_t>(rate::field_dialogue::state_ptr)=UINT32_MAX;
    assert(check()==0);
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0;
    rate::field=false;assert(check()==0);rate::field=true;
    panel::open=true;assert(check()==0);panel::open=false;
    rate::select(30);assert(check()==0);rate::select(60);
    rate::fixed=true;assert(check()==0);rate::fixed=false;
    rate::lent=true;rate::apply();assert(check()==0);rate::lent=false;rate::apply();
    engine_layout=&engine_layouts[1];assert(check()==0);engine_layout=&engine_layouts[0];
    assert(check()==243);
}
