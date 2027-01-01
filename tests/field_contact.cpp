#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace contact=rate::field_contact;
namespace motion=rate::field_motion;
static constexpr uint32_t list=0x10000,actor=list+motion::stride,stack=0x12ff8;
static constexpr uint16_t field_id=27;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(16*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& page=pages[address/4096];
    if(!page){assert(used<16);page=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(page+(address&4095));
}

// Guest EAX holds the result, and the translated routine pops the return
// address. The NPC touch byte can be set even when the actor is passable.
static uint32_t cpu[24],result;
static unsigned calls;
static void __cdecl native_probe(void* context){
    assert(context==cpu);
    ++calls;
    cpu[0]=result;cpu[0x2c/4]+=4;
    cell<uint8_t>(list+0x248)=1;
}
static void probe(uint16_t moving=1,uint32_t blocked=1,uint32_t sp=stack){
    cell<uint32_t>(stack+4)=0xaa550000|moving;
    cell<uint32_t>(stack+8)=0x1a772b8;
    cell<uint8_t>(list+0x248)=0;
    cpu[0x2c/4]=sp;result=blocked;
    const unsigned before=calls;
    contact::site.hook(cpu);
    assert(calls==before+1&&cpu[0]==blocked&&cpu[0x2c/4]==sp+4);
    assert(cell<uint32_t>(stack+4)==(0xaa550000|moving));
    assert(cell<uint8_t>(list+0x248)==1);
}
int main(){
    geo::native_pose::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);
    *contact::site.original=native_probe;
    cell<uint16_t>(engine_layout->field)=field_id;
    cell<uint32_t>(rate::others)=list;
    cell<uint8_t>(rate::other_count)=2;
    cell<uint16_t>(rate::player_index)=1;
    auto& lock=cell<uint8_t>(motion::locked);
    auto& frame=cell<uint32_t>(rate::field_frames);
    frame=40;
    auto recent=[&](){return contact::recent(actor,field_id,frame);};
    geo::display_settings.smooth_field_animations=false;
    probe();assert(!recent()); // With the smoothing off, nothing is noted.
    geo::display_settings.smooth_field_animations=true;
    probe(0);assert(!recent()); // NPC approaching the player
    probe(1,0);assert(!recent()); // nonblocking touch
    probe(1,2);assert(!recent());
    for(unsigned slot:{0x30/4,0x28/4}){
        cpu[slot]=4;probe(1,0);assert(recent()&&cpu[slot]==4);
        contact::reset();
        probe(0,0);assert(!recent()); // NPC has a side obstruction
        cpu[slot]=0;
    }
    probe();assert(recent());
    probe(1,0);probe(0);assert(recent()); // slide retry, unrelated NPC
    ++frame;assert(recent()&&recent()); // duplicated pose
    ++frame;assert(recent());
    ++frame;assert(!recent());
    frame=UINT32_MAX;probe();frame=0;assert(recent());
    contact::reset();assert(!recent());
    probe();assert(!contact::recent(list,field_id,frame)&&!recent());
    probe();assert(!contact::recent(actor,field_id+1,frame)&&!recent());
    probe(1,1,0);probe(1,1,0x20000);probe(1,1,UINT32_MAX-3);assert(!recent());
    cell<uint8_t>(rate::other_count)=1;probe();assert(!recent());
    cell<uint8_t>(rate::other_count)=2;
    lock=1;probe();assert(!recent());lock=0;
    geo::retro_panel::open=true;probe();assert(!recent());geo::retro_panel::open=false;
    rate::field=false;probe();assert(!recent());rate::field=true;
    rate::select(30);probe();assert(!recent());rate::select(60);
    engine_layout=&engine_layouts[1];probe();assert(!recent());engine_layout=&engine_layouts[0];
    probe();assert(recent());
}
