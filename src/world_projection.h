#pragma once
// Included in native_pose. The world map projects a vertex with 32 bits, then stores its X and Y in
// 16 without a check. Close to the camera a corner can land thousands of pixels away: past the limit
// it wraps round to the opposite side, and its triangle flashes across the sky for a frame. Hold the
// value at the limit instead, so the corner stays on its own side. The fault is the game's own.
namespace world_projection {
extern "C" {uintptr_t ff8_reborn_terrain_resume=0;}
// The engine holds X in EDX and Y in EAX here. Everything else must reach it untouched, except the
// flags, which the next instruction sets again.
extern "C" __attribute__((naked)) void ff8_reborn_terrain_pack(){
    __asm__ volatile(
        "cmpl $32767,%%edx\n\tjle 1f\n\tmovl $32767,%%edx\n"
        "1:\tcmpl $-32768,%%edx\n\tjge 2f\n\tmovl $-32768,%%edx\n"
        "2:\tcmpl $32767,%%eax\n\tjle 3f\n\tmovl $32767,%%eax\n"
        "3:\tcmpl $-32768,%%eax\n\tjge 4f\n\tmovl $-32768,%%eax\n"
        "4:\tmovl -0x18(%%ebp),%%edi\n\tmovl %%eax,%%ecx\n\tjmp *%0\n"
        ::"m"(ff8_reborn_terrain_resume));
}
// mov edi,[ebp-18] / mov ecx,eax / add [ebp-0c],8 / shl ecx,10: the start of the packing, in both editions.
static constexpr BYTE pattern[]={0x8b,0x7d,0xe8,0x8b,0xc8,0x83,0x45,0xf4,0x08,0xc1,0xe1,0x10};
static BYTE* call_target(BYTE* call){int32_t rel;memcpy(&rel,call+1,4);return call+5+rel;}
// The guest routine only fetches its argument and hands it to the native projector.
static BYTE* find(BYTE* routine){
    if(!readable(routine,0x1a)||routine[0x14]!=0xe8)return nullptr;
    BYTE* body=call_target(routine+0x14);
    if(!readable(body,0x400))return nullptr;
    BYTE* found=std::search(body,body+0x400,pattern,pattern+sizeof(pattern));
    return found==body+0x400?nullptr:found;
}
static bool install(BYTE* routine){
    BYTE* site=find(routine);DWORD protect,ignored;
    if(!site||!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protect))return false;
    ff8_reborn_terrain_resume=reinterpret_cast<uintptr_t>(site+5);
    const uint32_t delta=uint32_t(uintptr_t(&ff8_reborn_terrain_pack)-uintptr_t(site+5));
    site[0]=0xe9;memcpy(site+1,&delta,4);
    FlushInstructionCache(GetCurrentProcess(),site,5);VirtualProtect(site,5,protect,&ignored);
    return true;
}
}
