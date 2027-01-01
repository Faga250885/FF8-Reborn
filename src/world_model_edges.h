#pragma once
// Included in native_pose. Trains, cars and the other small models of the world map drop a triangle once its
// three corners are past the sides of a 4:3 picture (guest 547B20: X below 2560 quarter-pixels, unsigned), so in
// widescreen they vanished before the edge. Widen that one test by what the picture shows at each side. Height,
// depth and facing keep the game's own tests, and so does a 4:3 picture.
namespace world_models {
extern "C" {uint16_t ff8_reborn_model_margin=0,ff8_reborn_model_span=2560;}
// The corner's X comes in AX and the answer goes back in AL. ECX, EDX and EDI must survive.
extern "C" __attribute__((naked)) void ff8_reborn_model_inside(){
    __asm__ volatile("addw %0,%%ax\n\tcmpw %1,%%ax\n\tsetb %%al\n\tret\n"
        ::"m"(ff8_reborn_model_margin),"m"(ff8_reborn_model_span));
}
static void widen(int margin){
    margin=std::clamp(margin,0,16384);
    ff8_reborn_model_margin=uint16_t(margin);ff8_reborn_model_span=uint16_t(2560+2*margin);
}
static constexpr BYTE limit[]={0xbf,0x00,0x0a,0x00,0x00};          // mov edi,2560
static constexpr BYTE test[]={0x66,0x3b,0xc7,0x0f,0x92,0xc0};      // cmp ax,di / setb al
static constexpr int tests[]={0x122,0x19a,0x214};                  // one for each corner, from the limit
static constexpr int tests_japanese[]={0x123,0x19b,0x216};
static bool install(BYTE* site,const int (&at)[3]){
    if(!readable(site,at[2]+sizeof(test))||memcmp(site,limit,sizeof(limit)))return false;
    for(int offset:at)if(memcmp(site+offset,test,sizeof(test)))return false;
    DWORD protect,ignored;const size_t size=at[2]+sizeof(test);
    if(!VirtualProtect(site,size,PAGE_EXECUTE_READWRITE,&protect))return false;
    for(int offset:at){
        BYTE* p=site+offset;
        const uint32_t delta=uint32_t(uintptr_t(&ff8_reborn_model_inside)-uintptr_t(p+5));
        p[0]=0xe8;memcpy(p+1,&delta,4);p[5]=0x90;
    }
    FlushInstructionCache(GetCurrentProcess(),site,size);VirtualProtect(site,size,protect,&ignored);
    return true;
}
}
