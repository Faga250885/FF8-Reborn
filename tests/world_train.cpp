#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace mem=geo::native_pose;
namespace rail=rate::train;

// Synthetic world data. No game process, renderer, or actual frame wait.
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(32*4096);
static size_t used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){
        assert(used+4096<=storage.size());
        p=uint32_t(uintptr_t(storage.data()+used));used+=4096;
    }
    return *reinterpret_cast<T*>(p+(address&4095));
}
static constexpr uint32_t model=0x10000,clip=0x11000;
static unsigned clocks=0,roaming=0,limits=0;
static void result(void* cpu,uint32_t value){
    *static_cast<uint32_t*>(cpu)=value;
    rate::guest_return(cpu);
}
static uint32_t call(void (__cdecl *fn)(void*)){
    uint32_t cpu[16]{};
    fn(cpu);
    assert(cpu[0x2c/4]==4);
    return cpu[0];
}
static void __cdecl clock_tick(void* cpu){result(cpu,++clocks);}
static void __cdecl route_tick(void* cpu){result(cpu,++roaming);}
static unsigned encounters=0;
static void __cdecl encounter(void* cpu){++encounters;result(cpu,1);}
static void __cdecl limiter(void* cpu){result(cpu,++limits);}
static void __cdecl frames(void* cpu){result(cpu,1234);}
static void __cdecl draw(void* cpu){result(cpu,cell<int16_t>(clip));}
static void __cdecl move(void* cpu){
    auto& v=rate::world_values;
    cell<int32_t>(v[0].address)+=15;
    cell<int32_t>(v[1].address)-=3;
    cell<int32_t>(v[2].address)+=7;
    cell<int16_t>(v[3].address)=4; // crossed 4095 from 4090
    cell<int16_t>(v[4].address)-=10;
    cell<uint16_t>(model+0x52)=15;
    result(cpu,42);
}
static void motion(bool native){
    auto& v=rate::world_values;
    for(int i=0;i<3;++i)cell<int32_t>(v[i].address)=100;
    cell<int16_t>(v[3].address)=4090;
    cell<int16_t>(v[4].address)=900;
    cell<uint16_t>(model+0x52)=0;
    assert(call(rate::world_update)==42);
    assert(cell<int32_t>(v[0].address)==(native?115:107));
    assert(cell<int32_t>(v[1].address)==(native?97:98));
    assert(cell<int32_t>(v[2].address)==(native?107:103));
    assert(cell<int16_t>(v[3].address)==(native?4:4095));
    assert(cell<int16_t>(v[4].address)==(native?890:895));
    assert(cell<uint16_t>(model+0x52)==(native?15:7));
    // A fractional pose is blended only on an accelerated world tick.
    cell<uint16_t>(model+0x52)=8;
    assert(call(rate::world_pose)==(native?0u:16u));
    assert(cell<int16_t>(clip)==0);
}
static void begin(uint32_t vehicle,int expected){
    mem::guest_pages_begin_frame();
    cell<uint32_t>(rate::world_vehicle)=vehicle;
    const auto before=clocks;
    call(rate::world_clock);
    assert(rate::world_stage_now()==expected);
    assert(clocks==before+(expected==0));
}
static void native_tick(){
    const auto previous=roaming,waits=limits;
    assert(call(rate::sites::hook<0>)==previous+1&&roaming==previous+1);
    assert(call(rate::world_frames)==1234&&rate::world_frames_held==0);
    motion(true);
    assert(rate::world_stage_now()==0);
    assert(call(rate::world_limiter)==waits+1&&limits==waits+1&&!rate::sub);
}
// Unknown route layouts must still receive the complete 30 Hz update.
static int32_t target=0;
static void __cdecl follow(void* cpu){
    cell<int32_t>(rate::world_values[0].address)=target;
    result(cpu,42);
}
static void fallback(){
    rate::world_update_original=follow;
    auto& x=cell<int32_t>(rate::world_values[0].address);
    x=target=0;
    for(int tick=0;tick<80;++tick){
        if(tick==24||tick==56){rate::lent=!rate::lent;rate::apply();}
        begin(20,0);
        assert(rate::train_ride);
        target+=tick<40?96:-96;
        const auto count=roaming;
        call(rate::sites::hook<0>);
        call(rate::world_update);
        assert(roaming==count+1&&x==target);
        call(rate::world_limiter);
    }
    assert(!rate::lent&&x==0);
    rate::world_update_original=move;
    begin(0,2);
}
// The engine samples the camera before the rail call, then draws from the
// projector's output. Simulate both consumers and an actual guest stack.
static constexpr uint32_t stack=0x13e00;
static uint32_t first,desc,followed;
static unsigned projects=0;
static int car_count;
static int step=0,script_seek=0;
static int32_t view,drawn;
static int64_t fraction;
static bool bypass=false,missing_stack=false;
static int64_t __stdcall divide(int64_t a,int64_t b){return a/b;}
static void __cdecl project(void* cpu){
    auto* r=(uint32_t*)cpu;
    assert(cell<uint32_t>(r[0x2c/4]+4)==desc);
    drawn=cell<int32_t>(followed);
    // The entire consist should be in the same sample.
    for(int i=0;i<car_count;++i){
        const auto addr=first+i*rail::stride;
        assert(cell<int32_t>(addr)==cell<int32_t>(first)+i*64);
        assert(cell<int32_t>(addr+4)==-cell<int32_t>(addr));
    }
    ++projects;
    r[1]=0xdeadbeef;
    result(cpu,123);
}
static void __cdecl simulate(void* cpu){
    for(int i=0;i<car_count;++i){
        const auto addr=first+i*rail::stride;
        cell<int32_t>(addr)+=step;cell<int32_t>(addr+4)-=step;
        ++cell<int32_t>(addr+0x20); // independent route progress
    }
    result(cpu,++roaming);
}
static void __cdecl ride(void* cpu){
    view=cell<int32_t>(rate::world_values[0].address)=cell<int32_t>(followed);
    cell<int32_t>(rate::world_values[1].address)=-cell<int32_t>(followed+8);
    cell<int32_t>(rate::world_values[2].address)=cell<int32_t>(followed+4);
    auto& frame=cell<uint16_t>(rail::frame);
    fraction=rail::fraction(int64_t(frame)*4096,128);
    if(script_seek)frame=uint16_t(script_seek);
    else ++frame;
    if(!bypass){
        const uint32_t sp=missing_stack?0:stack;
        uint32_t regs[64]{};regs[0x2c/4]=sp;regs[1]=99;
        rate::sites::hook<0>(regs);
        assert(regs[0]==roaming&&regs[1]==99&&regs[0x2c/4]==sp+4);
    }
    result(cpu,42);
}
static void ride_tick(){
    assert(call(rate::world_update)==42);
    rate::enter(rate::world_loop,2);
    assert(!rail::showing&&!rail::inserted);
}
static void timber_ride(BYTE route,int length){
    car_count=length;
    cell<BYTE>(rail::rail)=route;
    desc=rail::descriptors+(route==4?0x24:0);
    first=rail::pool+(route==4?5*rail::stride:0);
    followed=first+(route==1?1:2)*rail::stride;
    cell<uint32_t>(desc+0x18)=first;cell<BYTE>(desc+2)=BYTE(length);
    cell<uint32_t>(rail::script)=0x1234;
    auto& frame=cell<uint16_t>(rail::frame);frame=0;
    cell<uint32_t>(stack-4)=0;
    for(int i=0;i<car_count;++i){
        const uint32_t addr=first+i*rail::stride;
        cell<int32_t>(addr)=-1024+i*64;
        cell<int32_t>(addr+4)=-cell<int32_t>(addr);
        cell<int32_t>(addr+8)=31;
        cell<int32_t>(addr+0x20)=0;
        cell<int8_t>(addr+0x2e)=i==car_count-1?-1:1;
    }
    rate::sites::original[0]=simulate;
    rail::project=project;rail::divide=divide;
    rate::world_update_original=ride;
    rate::loop=rate::world_loop;rate::sub=1;
    const auto count=roaming,draws=projects;
    int endpoint=cell<int32_t>(followed),previous=endpoint;
    for(int tick=0;tick<160;++tick){
        begin(20,2);
        assert(rail::enabled&&rate::sub==(tick&1));
        step=tick<64?97:tick<96?0:-97;
        if(!(tick&1)){previous=endpoint;endpoint+=step;}
        const int expected=tick&1?previous+(endpoint-previous)/2:previous;
        ride_tick();
        assert(view==expected&&drawn==view&&cell<int32_t>(followed)==endpoint);
        assert(cell<int32_t>(rate::world_values[0].address)==expected);
        assert(cell<int32_t>(rate::world_values[1].address)==-31);
        assert(cell<int32_t>(rate::world_values[2].address)==-expected);
        assert(frame==(tick+2)/2&&fraction==tick*16);
        assert(roaming==count+frame&&projects==draws+tick+1&&cell<int32_t>(followed+0x20)==frame);
        assert(rail::ready==!(tick&1));
    }
    // Never prime the next camera sample if the projector could not run.
    missing_stack=true;step=20;begin(20,2);ride_tick();missing_stack=false;
    assert(!rail::ready&&cell<int32_t>(followed)==endpoint+step);
    begin(20,2);ride_tick();assert(view==endpoint+step&&projects==draws+160);
    // A real camera seek survives the second tick. A warp never interpolates.
    step=32;begin(20,2);ride_tick();script_seek=123;
    begin(20,2);ride_tick();assert(frame==123);script_seek=0;
    step=40000;begin(20,2);ride_tick();assert(!rail::ready);
    begin(20,2);ride_tick();assert(view==cell<int32_t>(followed));
    // If a transition omits the route call, leave no transient coordinates.
    step=-42;begin(20,2);ride_tick();endpoint=cell<int32_t>(followed);
    bypass=true;begin(20,2);ride_tick();bypass=false;
    assert(cell<int32_t>(followed)==endpoint&&!rail::ready);
    begin(20,2);ride_tick();
    rate::lent=true;rate::apply();begin(20,0);
    assert(!rail::enabled&&!rail::ready);
    rate::lent=false;rate::apply();begin(20,2);assert(!rate::sub);
    cell<uint32_t>(desc+0x18)=first+1;begin(20,0);
    cell<uint32_t>(desc+0x18)=first;cell<BYTE>(desc+2)=255;begin(20,0);
    cell<BYTE>(desc+2)=BYTE(length);cell<int8_t>(first+0x2e)=-1;begin(20,0);
    cell<BYTE>(rail::rail)=0;begin(0,2);
    rate::world_update_original=move;rate::sites::original[0]=route_tick;
}
static void check_edition(){
    cell<uint32_t>(rate::world_models)=model;
    cell<uint32_t>(model+8)=clip;
    cell<uint16_t>(model+0xc)=32;
    cell<uint16_t>(model+0xe)=1;
    cell<int16_t>(clip+8)=32;
    rate::select(60);
    // A positive result starts exactly one battle, on foot or in a vehicle.
    // A train running at the original rate has no inserted ticks to skip.
    for(unsigned n:{4u,5u}){
        rate::sites::original[n]=encounter;
        const auto draw=rate::sites::hooks[n];
        encounters=0;
        begin(0,2);rate::loop=rate::world_loop;rate::sub=0;
        assert(call(draw)==1&&encounters==1);
        rate::sub=1;
        assert(call(draw)==0&&encounters==1);
        begin(20,0);rate::sub=1;
        assert(call(draw)==1&&encounters==2);
    }
    for(uint32_t id=0;id<16;++id)begin(id,2);
    begin(23,2);begin(0x10010,2); // full-width selector
    for(uint32_t id:{32,33,40,48,49,50,64,66})begin(id,2);
    fallback();
    for(BYTE route=1;route<=4;++route)for(int length:{3,5})timber_ride(route,length);
    for(uint32_t train=16;train<=22;++train){
        // Before boarding, alternating roaming ticks and half-step motion.
        begin(0,2);
        rate::loop=rate::world_loop;
        rate::sub=0;
        const auto count=roaming;
        assert(call(rate::sites::hook<0>)==count+1);
        rate::sub=1;
        assert(call(rate::sites::hook<0>)==count+1&&roaming==count+1);
        assert(call(rate::world_frames)==1233&&rate::world_frames_held==1);
        motion(false);
        assert(rate::world_values[0].remainder==1&&rate::world_clocks[0].remainder==1);
        // Board on the tick that would normally skip the route update.
        begin(train,0);
        assert(rate::world_stage==2&&rate::stage==3&&rate::battle_stage==2);
        native_tick();
        begin(train,0);
        // The clock's decision must stay consistent until the next tick.
        cell<uint32_t>(rate::world_vehicle)=0;
        native_tick();
        begin(0,2);
        for(const auto& v:rate::world_values)assert(v.remainder==0);
        assert(rate::world_clocks[0].remainder==0);
    }
    rate::fixed=true;
    begin(16,2);
    rate::fixed=false;
    rate::lent=true;rate::apply();
    begin(16,0);native_tick();begin(0,0);native_tick();
    rate::lent=false;rate::apply();
    begin(0,2);
    for(int fps:{30,0}){
        rate::select(fps);
        begin(16,0);native_tick();begin(0,0);native_tick();
        assert(rate::world_stage==0&&rate::stage==0&&rate::battle_stage==(fps?2:0));
    }
}
int main(){
    mem::guest_page_table=pages;
    rate::test=true;rate::tilt_state=-2;
    rate::world_clock_original=clock_tick;
    rate::world_update_original=move;
    rate::world_limiter_original=limiter;
    rate::world_frames_original=frames;
    rate::world_pose_original=draw;
    rate::sites::original[0]=route_tick;
    for(const auto& layout:engine_layouts){
        engine_layout=&layout;
        check_edition();
    }
    mem::guest_page_table=nullptr;
    std::puts("World train pacing, route, camera, pose, boarding and exit verified on both layouts.");
}
