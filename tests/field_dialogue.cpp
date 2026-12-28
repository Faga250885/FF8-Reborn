#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using BYTE=uint8_t;
static unsigned state_frame=0;
static uint64_t clock_ms=0;
static uint64_t GetTickCount64(){return clock_ms;}
static int mode=1;
static int game_mode(){return mode;}
static struct Layout {uint32_t field=0x1cd2fc0;} layout,*engine_layout=&layout;
static void (__cdecl *entities_original)(void*);
template<class F> struct CallSite {uint32_t call,target;F hook;F* original;};
namespace retro_panel {
static bool open=false,focus=true,attached=true;
static bool focused(bool){return focus;}
static bool is_open(){return open;}
}
namespace native_pose {
static uint8_t memory[0x2000000];
static uint32_t missing=0;
static bool fetch(uint32_t at,void* dst,size_t size){
    if(!at||at==missing||at>sizeof(memory)-size)return false;
    std::memcpy(dst,memory+at,size);return true;
}
}
#include "../src/field_dialogue.h"
namespace d=field_dialogue;
static constexpr uint32_t state=0x100000;
static uint32_t cpu[32]{},channel,window,owner,bit;
static bool sync_path,poll;
static int advances;
static void put(uint32_t addr,uint32_t value,unsigned size=1){
    std::memcpy(native_pose::memory+addr,&value,size);
}
static uint8_t __cdecl original(uint32_t address){return native_pose::memory[address];}
static void __cdecl script(void* c){
    assert(c==cpu);
    if(!poll)return;
    cpu[1]=bit;cpu[0x34/4]=channel;cpu[0x30/4]=owner;
    auto read=d::sites[sync_path].hook;
    assert(read(d::pressed+1)==original(d::pressed+1));
    if(read(d::pressed)&0xc0)++advances;
    assert(read(d::pressed)==original(d::pressed)); // never return it twice
}
static void pass(uint16_t edges=0){
    put(d::pressed,edges,2);++state_frame;clock_ms+=16;
    d::run(cpu);
    assert(!d::context&&!d::pending.state);
    assert(original(d::pressed)==uint8_t(edges));
}
static void miss(uint16_t edges=d::confirm){
    put(d::pressed,edges,2);++state_frame;clock_ms+=17;
    d::skipped_tick();
    assert(original(d::pressed)==uint8_t(edges));
}
static void setup(unsigned ch=0,bool sync=false,bool checking=true){
    d::clear();native_pose::missing=0;
    retro_panel::focus=retro_panel::attached=true;retro_panel::open=false;mode=1;
    poll=checking;sync_path=sync;channel=ch;bit=1u<<ch;owner=0x8000;
    window=d::windows+d::stride*ch;advances=0;
    put(d::state_ptr,state,4);put(layout.field,88,2);
    put(state+0xd2,0);put(state+0xd3,bit);put(state+0xd4,sync?bit:0);
    put(window+8,0x210000,4);put(window+0x1c,4096,2);put(window+0x1e,512,2);
    put(window+0x28,1);put(window+0x29,255);
    pass();
}
int main(){
    entities_original=script;d::original=original;
    for(const auto& site:d::sites)assert(site.target==0x4ec70&&site.original==&d::original);
    for(unsigned ch=0;ch<8;++ch)for(bool sync:{false,true}){
        setup(ch,sync);miss();pass();assert(advances==1);
        for(int i=0;i<6;++i){miss(0);pass();} // held confirm produces no new edge
        assert(advances==1);
        setup(ch,sync);miss(0);pass(d::confirm);assert(advances==1);
        setup(ch,sync);miss();pass(d::confirm);assert(advances==1);
        setup(ch,sync,false);miss();poll=true;pass();assert(!advances); // before MESSYNC
        setup(ch,sync);put(state+0xd2,bit);miss();put(state+0xd2,0);pass();assert(!advances);
        setup(ch,sync);put(window+0x28,0);miss();put(window+0x28,1);pass();assert(!advances);
        setup(ch,sync);put(window+0x28,0);pass();put(window+0x28,1);miss();pass();assert(advances==1);
        setup(ch,sync);miss();put(window+0x28,0);pass();assert(!advances);
        setup(ch,sync);miss();put(window+0x29,1);pass();assert(!advances);
        setup(ch,sync);miss();put(window+8,0x210010,4);pass();assert(!advances);
        setup(ch,sync);miss();put(window+0x1e,0xfe00,2);pass();assert(!advances);
    }
    setup(2,true);miss();++owner;pass();assert(!advances);
    setup();miss();poll=false;pass();poll=true;pass();assert(!advances);
    setup();miss();++state_frame;pass();assert(!advances);
    setup();miss();clock_ms+=200;pass();assert(!advances);
    setup();miss();put(layout.field,89,2);pass();assert(!advances);
    setup();miss();put(state+0xd3,3);pass();assert(!advances);
    setup();miss();retro_panel::open=true;pass();assert(!advances);
    setup();miss();retro_panel::focus=false;pass();assert(!advances);
    setup();miss();retro_panel::attached=false;pass();assert(!advances);
    setup();miss();mode=8;pass();assert(!advances);
    setup();miss();native_pose::missing=window+8;pass();assert(!advances);
    setup();miss(0x80);pass();assert(!advances);
    setup();miss(0x50);pass();assert(!advances);
    setup();miss();d::clear();pass();assert(!advances);
    assert(d::sites[0].hook(d::pressed)==0);
    std::puts("Dialogue confirm on both ticks and all channels, waits, choices and cancellation OK");
}
