#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace mem=geo::native_pose;
// Synthetic field. Actor 0 uses a nonzero model slot and a packed animation.
static constexpr uint32_t actor=0x10000,model=0x11000,data=0x12000,slot=12,bytes=12;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(8*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<8);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(address&4095));
}
static uint16_t cursor;
static uint32_t clip;
static int observed;
static void __cdecl script(void*){
    cell<uint32_t>(model+8)=clip;
    cell<uint16_t>(actor+0x206)=cell<uint16_t>(model+0x52)=cursor;
}
static void __cdecl draw(void*){
    // The native builder uses whole keyframes. Only the temporary pose
    // bytes may change, never the cursor or the entity's scripted position.
    assert(cell<uint16_t>(model+0x52)==cursor&&cell<uint16_t>(actor+0x206)==cursor);
    observed=cell<int16_t>(clip+bytes*(cursor>>4));
}
static int sample(int before,int after,int first,int end,int frames,unsigned flags,
                  int speed=16,bool replace=false){
    uint32_t cpu[32]{};
    cursor=uint16_t(after);
    clip=data+(replace?2048:0);
    cell<uint32_t>(actor+0x160)=flags;
    cell<uint16_t>(actor+0x20a)=uint16_t(first*16);
    cell<uint16_t>(actor+0x20c)=uint16_t(end*16);
    cell<int16_t>(actor+0x208)=int16_t(speed);
    cell<uint32_t>(model+8)=data;
    cell<uint16_t>(model+0xc)=uint16_t(frames*16);
    cell<uint16_t>(model+0x52)=uint16_t(before);
    for(int i=0;i<frames;++i)cell<int16_t>(clip+i*bytes)=int16_t(i*10);
    const auto block=mem::writable_guest(clip,frames*bytes);
    assert(block);
    std::vector<BYTE> saved(frames*bytes);
    std::memcpy(saved.data(),block,saved.size());
    rate::odd=true;
    mem::guest_pages_begin_frame();
    rate::entities(cpu);
    rate::pose(cpu);
    if(!(after&15))assert(observed==after/16*10);
    mem::guest_pages_begin_frame();
    if(rate::active())rate::entities(cpu);
    rate::pose(cpu);
    assert(!std::memcmp(block,saved.data(),saved.size()));
    rate::restore_steps();
    assert(cell<int16_t>(actor+0x208)==speed);
    return observed;
}
int main(){
    mem::guest_page_table=pages;
    cell<uint32_t>(rate::others)=actor;
    cell<uint8_t>(rate::other_count)=1;
    cell<uint8_t>(actor+0x256)=slot;
    cell<uint32_t>(rate::models+slot*4)=model;
    cell<uint16_t>(model+0xe)=2;
    rate::entities_original=script;
    rate::pose_original=draw;
    rate::test=rate::field=true;
    rate::select(60);
    // Timber clip lengths and script ranges, with synthetic root offsets.
    // The last frame of either KEEP must stay put before the freeze flag.
    assert(sample(93*16,94*16,0,95,95,0x8000)==940);
    assert(sample(102*16,103*16,0,104,104,0x8000)==1030);
    assert(sample(92*16,93*16,90,94,95,0x2000)==915);
    assert(sample(92*16,93*16,90,94,95,0x8000)==930);
    assert(sample(92*16,93*16,0,95,95,0x8000)==935);
    assert(sample(93*16,94*16,0,95,95,0x2000)==470);
    // Fractional terminal poses, holds, reverse motion and slot reuse.
    assert(sample(48,56,0,4,4,0x8000,8)==30);
    assert(sample(48,56,0,4,4,0x2000,8)==15);
    assert(sample(48,56,0,4,4,4,8)==15);
    assert(sample(16,32,0,4,4,0x1000)==20);
    assert(sample(48,32,0,4,4,0x2000,-16)==20);
    assert(sample(16,32,0,4,4,0x8000,16,true)==20);
    assert(sample(16,32,0,4,4,0x8000)==25);
    assert(rate::lend(true));
    assert(sample(16,32,0,4,4,0x8000)==20);
    assert(rate::lend(false));
    rate::select(30);
    assert(sample(16,32,0,4,4,0x8000)==20);
    mem::guest_page_table=nullptr;
    std::puts("Scripted holds, partial and full loops, clip switches and frame modes OK");
}
