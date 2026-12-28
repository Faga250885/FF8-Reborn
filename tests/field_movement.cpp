#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace move_rate=rate::field_movement;

// Supply the native guest speed reader and the two speed words MSPEED sets.
// Keep one actor moving while a second receives a delayed script command.
static constexpr uint32_t runner=0x101fe,other=runner+0x264;
static int16_t current=0,saved=0,second=7929;
static int scripts=0;
static int16_t __cdecl read_speed(uint32_t address){
    assert(address==runner||address==other);
    return address==runner?current:second;
}
static void __cdecl script(void*){
    ++scripts;
    if(scripts==61||scripts==91)current=saved=6500;
}
static void tick(){
    uint32_t cpu[16]{};
    geo::native_pose::guest_pages_begin_frame();
    rate::entities(cpu);
}
static int step(uint32_t actor){
    int distance=move_rate::step(actor);
    for(const auto& site:move_rate::sites){
        assert(site.call!=0x29fd24); // 47CA90 already runs at 30 Hz.
        assert(site.target==0x4ec50&&site.original==&move_rate::original);
        assert(site.hook(actor)==distance);
    }
    return distance;
}
static unsigned draws=0;
static int16_t* player_speed=nullptr;
static void __cdecl draw(void* cpu){
    ++draws;
    assert(*player_speed==(rate::efigs()?7929:6500));
    rate::guest_return(cpu);
}
static void encounters(){
    // Player 1, with native speed on EFIGS and a scaled speed on JP.
    static uint32_t pages[0x3000]{};
    static std::vector<BYTE> storage(3*4096);
    geo::native_pose::guest_page_table=pages;
    rate::field_encounter_original=draw;
    for(const auto& layout:engine_layouts){
        engine_layout=&layout;
        geo::native_pose::guest_pages_begin_frame();
        pages[rate::others>>12]=uint32_t(uintptr_t(storage.data()));
        pages[rate::player_index>>12]=uint32_t(uintptr_t(storage.data()+4096));
        pages[other>>12]=uint32_t(uintptr_t(storage.data()+8192));
        auto list=static_cast<uint32_t*>(geo::native_pose::writable_guest(rate::others,4));
        auto index=static_cast<int16_t*>(geo::native_pose::writable_guest(rate::player_index,2));
        player_speed=static_cast<int16_t*>(geo::native_pose::writable_guest(other,2));
        assert(list&&index&&player_speed);
        *list=runner-0x1fe;*index=1;
        const int16_t stored=rate::efigs()?7929:3250;
        *player_speed=stored;
        rate::player_halved=!rate::efigs();
        draws=0;
        for(int i=0;i<60;++i){
            rate::odd=i%2;
            uint32_t cpu[16]{};
            rate::field_encounter(cpu);
            assert(cpu[0x2c/4]==4&&draws==unsigned(i/2+1)&&*player_speed==stored);
        }
        assert(draws==30);
        // The 3x limiter owns both ticks and supplies native speed.
        assert(rate::lend(true));
        *player_speed=rate::efigs()?7929:6500;
        uint32_t cpu[16]{};
        rate::field_encounter(cpu);
        assert(draws==31&&cpu[0x2c/4]==4);
        assert(rate::lend(false));
    }
}
int main(){
    // Empty guest table for animation queries in the real script scheduler.
    std::vector<uint32_t> pages(0x2000);
    geo::native_pose::guest_page_table=pages.data();
    move_rate::original=read_speed;
    rate::entities_original=script;
    rate::test=true;
    rate::field=true;
    rate::select(60);
    for(int i=0;i<120;++i)tick();
    assert(scripts==60&&step(runner)==0);
    tick();tick();
    assert(scripts==61&&step(runner)==3250);
    int travelled=0,player=0;
    for(int i=0;i<60;++i){
        tick();
        travelled+=step(runner);
        player+=step(other);
        assert(current==6500&&saved==6500&&second==7929);
    }
    assert(scripts==91&&travelled==30*6500&&player==30*7929);

    // A speed change during a run takes effect immediately. Toggling 3x
    // lends pacing back to the game while retaining the native speed.
    current=9000;
    assert(step(runner)==4500&&saved==6500);
    current=saved;
    for(int i=0;i<5;++i){
        assert(rate::lend(true));
        tick();
        assert(step(runner)==6500&&step(other)==7929);
        assert(rate::lend(false));
        tick();
        assert(step(runner)==3250&&saved==6500);
        rate::select(30);
        tick();
        assert(step(runner)==6500&&current==saved);
        rate::select(0);
        tick();
        assert(step(runner)==6500&&current==saved);
        rate::select(60);
    }
    rate::field=false;
    assert(step(runner)==6500);
    rate::field=true;
    // Every signed step, including +/-1 and -32768, survives two ticks.
    for(int value=-32768;value<=32767;++value){
        current=int16_t(value);
        rate::odd=false;
        const int first=step(runner);
        rate::odd=true;
        const int next=step(runner);
        assert(first+next==value&&std::abs(first-next)<=1);
        assert(current==value);
    }
    encounters();
    geo::native_pose::guest_page_table=nullptr;
}
