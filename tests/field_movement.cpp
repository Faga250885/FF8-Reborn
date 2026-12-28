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
        assert(site.target==0x4ec50&&site.original==&move_rate::original);
        assert(site.hook(actor)==distance);
    }
    return distance;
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
    geo::native_pose::guest_page_table=nullptr;
}
