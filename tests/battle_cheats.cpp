#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

// Supply synthetic guest registers, a Draw stack and the battle results
// page. Run the same two callbacks that the engine's Site list installs.
#ifndef _WIN32
#define __cdecl
#endif
using BYTE=unsigned char;
using Callback=void(__cdecl*)(void*);
struct Site {uint32_t call,target;Callback hook;Callback* original;};
static bool enabled=true,mapped=true;
static struct {bool engine_ready,draw_100;int ap_multiplier;} display_settings;
using Cpu=std::array<uint32_t,20>;
using Page=std::array<uint16_t,2048>;
static Page rewards,observed;
static uint32_t arguments[3];
static constexpr unsigned ap_offset=0x5c0/2;
namespace battle {
static uint32_t& reg(void* data,unsigned offset){return static_cast<uint32_t*>(data)[offset/4];}
}
namespace native_pose {
static bool fetch(uint32_t address,void* out,size_t size){
    if(!mapped||address!=0x10004||size!=sizeof(arguments))return false;
    memcpy(out,arguments,size);return true;
}
static void* writable_guest(uint32_t address,size_t size){
    assert(address==0x1cff5c0&&size==16*2);
    return mapped?rewards.data()+ap_offset:nullptr;
}
}
#include "../src/battle_cheats.h"

static unsigned calls,roll;
static unsigned consumed;
static bool unmap;
static void __cdecl original_draw(void* cpu){
    ++calls;
    battle::reg(cpu,0)=0x789abc00|roll;
    battle::reg(cpu,0x2c)+=4;
}
static void __cdecl original_results(void*){
    ++calls;
    observed=rewards;
    for(unsigned i=0;i<16;++i)if(consumed&(1u<<i))rewards[ap_offset+i]=uint16_t(i);
    if(unmap)mapped=false;
}
static void draw(unsigned actor,unsigned spell,unsigned quantity,bool fill){
    Cpu cpu;
    cpu.fill(0x12345678);
    cpu[0x2c/4]=0x10000;
    Cpu expected=cpu;
    expected[0x2c/4]+=4;
    expected[0]=0x789abc00|(fill?100:quantity);
    arguments[0]=actor;arguments[1]=3;arguments[2]=spell;
    roll=quantity;calls=0;
    battle_cheats::draw_site.hook(cpu.data());
    assert(calls==1&&cpu==expected);
}
static void results(int setting,int factor){
    // Compare the entire page so any change to character or GF EXP fails.
    rewards.fill(0x4321);
    const uint16_t ap[16]={1,0,2,5,10,32,63,64,90,100,127,128,254,255,256,65535};
    std::copy_n(ap,16,rewards.begin()+ap_offset);
    const Page before=rewards;
    Page expected=rewards;
    for(unsigned i=0;i<16;++i)if(ap[i]<=255)
        expected[ap_offset+i]=uint16_t(std::min(255,ap[i]*factor));
    display_settings.ap_multiplier=setting;
    calls=0;
    battle_cheats::ap_site.hook(nullptr);
    assert(calls==1&&observed==expected&&rewards==before);
}
int main(){
    *battle_cheats::draw_site.original=original_draw;
    *battle_cheats::ap_site.original=original_results;
    for(unsigned flags=0;flags<16;++flags){
        enabled=flags&1;
        display_settings.engine_ready=flags&2;
        mapped=flags&4;
        display_settings.draw_100=flags&8;
        draw(0,1,8,flags==15);
        for(int setting:{-1,0,1,2,3,4,8})
            results(setting,(flags&7)==7&&(setting==2||setting==4)?setting:1);
    }
    for(unsigned actor=0;actor<3;++actor)for(unsigned spell:{1u,63u})
        for(unsigned n=0;n<=255;++n)draw(actor,spell,n,n>=1&&n<=9);
    draw(3,1,9,false);
    for(unsigned spell:{0u,64u,79u,255u})draw(0,spell,9,false);
    for(int multiplier:{2,4})for(unsigned mask:{1u,0xaaaau,0x5555u,0xffffu}){
        results(multiplier,multiplier);
        Page expected=rewards;
        consumed=mask;
        for(unsigned i=0;i<16;++i)if(mask&(1u<<i))expected[ap_offset+i]=uint16_t(i);
        battle_cheats::ap_site.hook(nullptr);
        assert(rewards==expected); // Keep engine edits, restore every other award.
        consumed=0;
        battle_cheats::ap_site.hook(nullptr);
        assert(rewards==expected);
        for(unsigned i=0;i<16;++i){
            const int ap=expected[ap_offset+i];
            assert(observed[ap_offset+i]==(ap>255?ap:std::min(255,ap*multiplier)));
        }
    }
    results(4,4);
    unmap=true;
    battle_cheats::ap_site.hook(nullptr);
    assert(!mapped&&rewards==observed); // Never write through a stale pointer.
    std::puts("Battle Draw and GF AP passed.");
}
