#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace mem=geo::native_pose;
// Synthetic field. Actor 0 uses a nonzero model slot and a packed animation.
static constexpr uint32_t actor=0x10000,model=0x11000,data=0x12000,slot=12,bytes=12;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(32*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<32);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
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
    cell<uint16_t>(actor+0x206)=cell<uint16_t>(model+0x52)=uint16_t(before);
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
static void __cdecl observe_step(void*){
    observed=cell<int16_t>(cell<uint32_t>(rate::others)+0x208);
}
static void step_case(int speed){
    const auto address=cell<uint32_t>(rate::others);
    cell<uint8_t>(address+0x256)=slot;
    cell<int16_t>(address+0x208)=int16_t(speed);
    cell<uint32_t>(rate::models+4*slot)=model;
    cell<uint32_t>(model+8)=data;
    cell<uint16_t>(model+0xc)=64;
}
static void step_lifetime(){
    uint32_t cpu[32]{};
    rate::entities_original=observe_step;
    rate::odd=true;
    auto& list=cell<uint32_t>(rate::others);
    auto& id=cell<uint16_t>(engine_layout->field);
    auto& step=cell<int16_t>(actor+0x208);
    // An actor on the next field has the same index, slot, model and step
    // as the old actor's first half. The boosted script must see its own 16.
    step_case(32);rate::entities(cpu);
    assert(observed==32&&step==16);
    assert(rate::lend(true));
    list=actor+0x800;step_case(16);rate::entities(cpu);
    assert(observed==16);
    assert(rate::lend(false));
    list=actor;
    // Replace the actor before the extra tick. Neither that tick nor the
    // following script pass may claim an 8 as the first half of 17.
    auto replaced=[&](auto replace){
        step_case(17);rate::odd=true;rate::entities(cpu);
        assert(observed==17&&step==8);
        replace();
        rate::entities(cpu);assert(cell<int16_t>(list+0x208)==8);
        rate::entities(cpu);assert(observed==8);
        rate::restore_steps();list=actor;
    };
    replaced([&]{list=actor+0x800;step_case(8);});
    replaced([&]{++id;});
    if(rate::efigs())replaced([&]{++cell<uint16_t>(actor+0x178);});
    replaced([&]{cell<uint8_t>(actor+0x256)=slot+1;cell<uint32_t>(rate::models+4*(slot+1))=model;});
    replaced([&]{
        cell<uint32_t>(rate::models+4*slot)=model+0x100;
        cell<uint32_t>(model+0x108)=data;cell<uint16_t>(model+0x10c)=64;
    });
    // Walk and run replace the animation on the same actor, without a
    // speed write. Each pair must still add up to one full native step.
    auto& pointer=cell<uint32_t>(model+8);
    auto& length=cell<uint16_t>(model+0xc);
    for(int speed:{16,17,-17,1,-1})for(bool after_second:{false,true}){
        step_case(speed);rate::odd=true;
        for(int tick=0;tick<30;++tick){
            rate::entities(cpu);
            assert(observed==speed);
            const int first=step;
            if(after_second)rate::entities(cpu);
            if(tick%2)pointer=pointer==data?data+2048:data;
            else length=length==64?48:64;
            if(!after_second)rate::entities(cpu);
            assert(first+step==speed);
        }
        rate::restore_steps();assert(step==speed);
    }
    // Entering a one-frame idle or temporarily unloading the animation
    // must return the whole rate even before the next script pass.
    for(bool idle:{false,true}){
        step_case(16);rate::odd=true;rate::entities(cpu);
        if(idle)length=16;else pointer=0;
        rate::entities(cpu);assert(step==16);
        step=8;rate::restore_steps();assert(step==8);
    }
    // A real speed write wins on a clip switch. Changing to 3x during
    // another switch must give the game the original rate immediately.
    step_case(16);rate::odd=true;rate::entities(cpu);
    pointer=data+2048;step=6;rate::entities(cpu);rate::restore_steps();assert(step==6);
    step_case(16);rate::odd=true;rate::entities(cpu);
    pointer=data+2048;assert(rate::lend(true));rate::entities(cpu);
    assert(observed==16&&step==16);assert(rate::lend(false));
    for(int n:{-32768,-17,-1,1,2,17,32767}){
        step_case(n);rate::odd=true;rate::entities(cpu);
        assert(observed==n&&step==n/2);
        rate::entities(cpu);assert(step==n-n/2);
        rate::restore_steps();assert(step==n);
    }
    // A new speed written after the second half must survive even if it
    // equals the first half. No restoration is due for single-frame clips.
    step_case(17);rate::odd=true;rate::entities(cpu);rate::entities(cpu);
    assert(step==9);step=8;rate::restore_steps();assert(step==8);
    step_case(16);cell<uint16_t>(model+0xc)=16;rate::odd=true;rate::entities(cpu);
    assert(step==16);rate::restore_steps();
}
static void reload_steps(){
    uint32_t cpu[32]{};
    auto& frame=cell<uint32_t>(rate::field_frames);
    auto& step=cell<int16_t>(actor+0x208);
    auto begin=[&](int speed,uint32_t at=91){
        rate::swap_frames=at-1;rate::observe_field_tick(1,frame=at);
        step_case(speed);rate::odd=true;rate::entities(cpu);
        assert(observed==speed&&step==speed/2);
    };
    // A menu or movie can present repeatedly with a stopped field clock.
    // Leaving the room live must preserve both halves, even at tick wrap.
    for(int mode:{1,6,2,3})for(int speed:{16,17,-17,1,-1}){
        begin(speed,UINT32_MAX);
        rate::observe_field_tick(mode,frame);
        rate::observe_field_tick(mode,frame);
        assert(step==speed);
        rate::observe_field_tick(1,++frame);
        rate::entities(cpu);assert(step==speed-speed/2);
        rate::entities(cpu);assert(observed==speed);
        rate::restore_steps();assert(step==speed);
    }
    // Same field, script, model and slot. The freshly loaded rate is
    // indistinguishable from the outgoing half by value alone.
    for(bool enabled:{false,true})for(bool second:{false,true})for(int speed:{16,17,-17}){
        geo::display_settings.smooth_field_animations=enabled;
        for(bool gap:{false,true}){
            begin(speed);
            if(second){++frame;rate::entities(cpu);}
            const int fresh=step;
            if(gap)rate::observe_field_tick(0,frame);
            step_case(fresh);frame=1;
            // A direct return can run the new script before the first swap.
            if(gap)rate::observe_field_tick(1,frame);
            rate::entities(cpu);
            if(!gap)rate::observe_field_tick(1,frame);
            if(!second){assert(step==fresh);++frame;rate::entities(cpu);}
            assert(observed==fresh);
            rate::restore_steps();assert(step==fresh);
        }
    }
    geo::display_settings.smooth_field_animations=false;
    // Even a reload that keeps the counter cannot claim an old half.
    begin(16);rate::observe_field_tick(0,frame);
    step_case(8);rate::observe_field_tick(1,++frame);
    rate::entities(cpu);rate::entities(cpu);assert(observed==8);
    rate::restore_steps();
    // On a handoff to native pacing the first script sees the whole rate.
    begin(17);rate::observe_field_tick(6,frame);
    assert(rate::lend(true));rate::entities(cpu);
    assert(observed==17&&step==17);assert(rate::lend(false));
    // Context teardown may occur without a swap or clock reset.
    begin(16);rate::discard_field_steps();step_case(8);
    assert(!rate::steps_halved&&!rate::script_after[slot].model);
    rate::entities(cpu);rate::entities(cpu);assert(observed==8);
    rate::restore_steps();
}
// Exercise all model slots at the largest supported frame size. The first
// keyframe starts eight bytes from a page boundary.
static void pose_capacity(){
    constexpr uint32_t first=0x17ff8,frame=4+80*4,total=32*2*frame;
    for(uint32_t page=first>>12;page<=(first+total-1)>>12;++page)cell<BYTE>(page<<12)=0;
    for(unsigned i=0;i<32;++i){
        const uint32_t m=0x16000+i*0x80,at=first+i*2*frame;
        cell<uint32_t>(rate::models+4*i)=m;
        cell<uint32_t>(m+8)=at;cell<uint16_t>(m+0xc)=32;
        cell<uint16_t>(m+0xe)=80;cell<uint16_t>(m+0x52)=8;
        cell<int16_t>(at+frame)=100;cell<BYTE>(at+2*frame-4)=40;
    }
    std::vector<BYTE> before(total),after(total);
    assert(mem::fetch(first,before.data(),total));
    rate::PosePatches patches;
    rate::blend_keyframes(rate::models,patches);
    assert(patches.count==32);
    for(unsigned i=0;i<32;++i){
        const uint32_t at=first+i*2*frame;
        assert(cell<int16_t>(at)==50&&cell<BYTE>(at+frame-4)==20);
    }
    patches.restore();
    assert(!patches.count&&mem::fetch(first,after.data(),total)&&before==after);
    // Simulate the tail page becoming read-only. No partially modified
    // prefix can be left behind if the rest of the write is refused.
    auto& second=mem::guest_page_cache[((first+8)>>12)&1023];
    assert(second.writable);second.writable=false;
    rate::blend_keyframes(rate::models,patches);
    assert(patches.count<32&&cell<int16_t>(first)==0);
    second.writable=true;patches.restore();
    assert(mem::fetch(first,after.data(),total)&&before==after);
    // The second model starts on the first model's last joint. Its backup
    // now includes the first blend, which must also be undone.
    cell<uint32_t>(0x16000+0x80+8)=first+frame-4;
    rate::blend_keyframes(rate::models,patches);
    assert(patches.count==32&&patches.entries[1].bytes[0]==20);
    patches.restore();
    assert(mem::fetch(first,after.data(),total)&&before==after);
}
int main(){
    mem::guest_page_table=pages;
    cell<uint16_t>(engine_layout->field)=123;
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
    rate::select(60);
    for(const auto& layout:engine_layouts){
        engine_layout=&layout;
        cell<uint16_t>(layout.field)=123;
        cell<uint32_t>(rate::others)=actor;
        cell<uint8_t>(rate::other_count)=1;
        step_lifetime();
        reload_steps();
    }
    engine_layout=&engine_layouts[0];
    pose_capacity();
    mem::guest_page_table=nullptr;
    std::puts("Scripted holds, partial and full loops, clip switches, signed steps, frame modes and pose restoration OK");
}
