// Widens what the game projects and clips in battles and on the world map.
namespace native_pose {
static void (__cdecl *original)(void*);
static void (__cdecl *stage_original)(void*);
static thread_local bool stage_drawing=false;
#include "stage_clip.h"
static void (*stage_observer)(void*,bool)=nullptr;
static void __cdecl draw_stage(void*cpu){
    bool previous=stage_drawing;stage_drawing=true;
    if(stage_observer)stage_observer(cpu,false);
    stage_original(cpu);stage_drawing=previous;
    if(stage_observer)stage_observer(cpu,true);
}
static void (__cdecl *world_original)(void*);
// Guest memory is reached through the engine's page table. Asking Windows
// about a page costs a system call, so each page's answer is remembered
// until the next presented frame (guest_pages_begin_frame).
// The engine keeps part of the game's memory, its stack included, in its own data section. Windows
// reports a page of it as read-write once written; Wine (Steam Deck) goes on calling it write-copy.
// Both take a write. What was refused here used to be dropped without a word, and the engine then
// read an argument that had never arrived.
static bool takes_writes(const MEMORY_BASIC_INFORMATION& info){
    DWORD protect=info.Protect&0xff;
#ifdef GEO_QA_FULL
    // Test builds only: 1 reports the engine's pages as Wine does, 2 also refuses them as before.
    static const int as_wine=[]{int kind=0;if(FILE* f=fopen("FF8_geometry_writecopy_test.enabled","rb")){kind=1;if(fscanf(f,"%d",&kind)!=1)kind=1;fclose(f);}return kind;}();
    if(as_wine&&info.Type==MEM_IMAGE&&protect==PAGE_READWRITE)protect=PAGE_WRITECOPY;
    if(as_wine==2)return protect==PAGE_READWRITE;
#endif
    return protect==PAGE_READWRITE||protect==PAGE_WRITECOPY||protect==PAGE_EXECUTE_READWRITE||protect==PAGE_EXECUTE_WRITECOPY;
}
struct GuestPage {uint32_t page=~0u;uintptr_t host=0;bool writable=false;};
static thread_local GuestPage guest_page_cache[1024];
static thread_local unsigned guest_page_epoch=0;
static unsigned guest_page_frame=1;
static void guest_pages_begin_frame(){++guest_page_frame;}
static const uint32_t* guest_page_table=nullptr;
static BYTE* guest_page(uint32_t address,bool write){
    const uint32_t page=address>>12;
    const auto slot=(guest_page_table?guest_page_table:(const uint32_t*)((BYTE*)engine+engine_layout->guest_pages))+page;
    if(!guest_page_table&&!readable(slot,4))return nullptr;
    const uintptr_t host=*slot;
    if(!host)return nullptr;
    if(guest_page_epoch!=guest_page_frame){guest_page_epoch=guest_page_frame;for(auto& c:guest_page_cache)c.page=~0u;}
    GuestPage& c=guest_page_cache[page&1023];
    if(c.page!=page||c.host!=host){
        MEMORY_BASIC_INFORMATION info{};
        if(!memory_region(host,info)||info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||
           (uintptr_t)info.BaseAddress+info.RegionSize<host+4096)return nullptr;
        c.page=page;c.host=host;c.writable=takes_writes(info);
    }
    if(write&&!c.writable)return nullptr;
    return (BYTE*)host;
}
static void* writable_guest(uint32_t address,size_t size){
    if(!address||size>4096-(address&4095))return nullptr;
    BYTE* page=guest_page(address,true);
    return page?page+(address&4095):nullptr;
}
static bool fetch(uint32_t addr,void*out,size_t length){
    if(!addr||length>65536||uint64_t(addr)+length>0x100000000ULL)return false;
    auto dest=(BYTE*)out;
    while(length){
        const BYTE* page=guest_page(addr,false);
        if(!page)return false;
        size_t n=std::min(length,size_t(4096-(addr&4095)));
        memcpy(dest,page+(addr&4095),n);dest+=n;length-=n;addr+=(uint32_t)n;
    }
    return true;
}
static void __cdecl projected(void*cpu){
    if(!enabled||!wide_picture()){original(cpu);return;}
    uint32_t sp,args[3]{},source=0,buffer=0;uint16_t count=0;
    memcpy(&sp,(BYTE*)cpu+0x2c,4);
    bool valid=sp<=UINT32_MAX-16&&fetch(sp+4,args,12)&&fetch(args[1],&source,4)&&
        fetch(args[2],&buffer,4)&&fetch(source,&count,2)&&count&&count<=4096&&
        source<=UINT32_MAX-2u-6u*count&&buffer<=UINT32_MAX-8u*count;
    // The native projector bounds are in half-resolution pixels. Let its
    // normal clipping and near-plane handling run on a wider horizontal range.
    int16_t* clip=valid&&args[0]<=UINT32_MAX-28?(int16_t*)writable_guest(args[0]+20,8):nullptr;
    int16_t left=0,span=0;
    bool expanded=clip&&clip[2]>=300&&clip[2]<=1200&&clip[0]>=-640&&clip[0]<=32&&clip[3]>0&&clip[3]<=512;
    if(expanded){left=clip[0];span=clip[2];clip[0]=std::min<int>(left,-480);clip[2]=std::max<int>(left+span,800)-clip[0];}
    original(cpu);
    if(expanded){clip[0]=left;clip[2]=span;}
    if(!stage_drawing)return;
    struct Raw {int16_t x,y;uint16_t z,flags;};static_assert(sizeof(Raw)==8);
    thread_local std::array<Raw,4096> raw;
    uint32_t advanced=0;
    valid=valid&&fetch(args[2],&advanced,4)&&advanced==buffer+8u*count&&fetch(buffer,raw.data(),8u*count);
    // Only the verified battle-stage call uses this path. Preserve every
    // depth/near flag, winding test, material and the projected XY itself.
    if(valid&&height>0&&width>0){
        const int half=int(std::ceil(864.*width/height+4*turn_guard(width,height,432)))+8;
        for(uint32_t i=0;i<count;){
            const uint32_t addr=buffer+8*i;
            const uint32_t n=std::min(uint32_t(count)-i,(4096u-(addr&4095u))/8);
            Raw* dst=n?(Raw*)writable_guest(addr,n*8):nullptr;
            if(!dst)break;
            for(uint32_t j=0;j<n;j++){
                Raw& p=raw[i+j];
                p.flags=stage_outcode(p.x,p.y,1280-half,1280+half,-8,1736,p.flags);
                dst[j].flags=p.flags;
            }
            i+=n;
        }
    }
}
#include "world_projection.h"
#include "world_model_edges.h"
static int world_margin(){
    return height>0?std::clamp(int(std::ceil(896.*width/height))-1280+8,0,8192):512;
}
// On the supported engine all 2^20 guest-page slots lie inside the DLL's
// static .data. Remember the table's location, never the pages it points to.
static const uint32_t* terrain_page_table=nullptr;
static void identify_terrain_page_table(){
    const auto table=reinterpret_cast<const uint32_t*>((BYTE*)engine+engine_layout->guest_pages);
    const uintptr_t begin=reinterpret_cast<uintptr_t>(table),end=begin+4u*(1u<<20);
    terrain_page_table=nullptr;
    if(end<=begin)return;
    for(uintptr_t pos=begin;pos<end;){
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<const void*>(pos),&info,sizeof(info))||
           info.AllocationBase!=engine||info.Type!=MEM_IMAGE||info.State!=MEM_COMMIT||
           (info.Protect!=PAGE_READWRITE&&info.Protect!=PAGE_WRITECOPY))return;
        const uintptr_t next=reinterpret_cast<uintptr_t>(info.BaseAddress)+info.RegionSize;
        if(next<=pos)return;
        pos=next;
    }
    terrain_page_table=table;guest_page_table=table;
}
static bool terrain_count(uint32_t address,uint32_t& count){
    if(!terrain_page_table||(address&4095)>4092)return fetch(address,&count,4);
    const auto page=terrain_page_table[address>>12];
    if(!page)return false;
    const auto ptr=reinterpret_cast<const BYTE*>(uintptr_t(page))+(address&4095);
    if(!readable(ptr,4))return false;
    memcpy(&count,ptr,4);return true;
}
// Adjacent guest pages often share one writable host allocation. Reuse its
// bounds only while walking the result of a single projector invocation.
static int16_t* terrain_points(uint32_t address,size_t size,ReadableRegion& writable){
    if(!terrain_page_table)return static_cast<int16_t*>(writable_guest(address,size));
    const uintptr_t page=terrain_page_table[address>>12];
    const uintptr_t ptr=page+(address&4095),end=ptr+size;
    if(!page||ptr<page||end<=ptr)return nullptr;
    if(ptr<writable.begin||end>writable.end){
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<const void*>(ptr),&info,sizeof(info))||
           info.State!=MEM_COMMIT||!takes_writes(info))return nullptr;
        writable.begin=reinterpret_cast<uintptr_t>(info.BaseAddress);
        writable.end=writable.begin+info.RegionSize;
        if(end>writable.end)return nullptr;
    }
    return reinterpret_cast<int16_t*>(ptr);
}
// The engine ORs the three corners' X and Y bits before testing a triangle.
// A corner beyond the horizontal guard can still supply its only Y bit.
// These intervals are in quarter-pixels on both engine builds.
static int16_t terrain_visibility(int16_t flags,int x,int y,int margin,int vertical_guard){
    if((flags&0x104)!=4)return flags;
    if((x<0&&x>=-margin)||(x>=2560&&x<2560+margin))flags|=1;
    if((y<0&&y>=-vertical_guard)||(y>=1792&&y<1792+vertical_guard))flags|=2;
    return flags;
}
static void widen_terrain(int16_t* point,uint32_t count,int margin,int guard){
#if defined(__SSE2__)
    // Two packed (x,y,depth,flags) records. Each axis contributes a bit
    // only inside the extended interval but outside the original interval.
    const auto first=_mm_setr_epi16(-margin-1,-guard-1,0,0,-margin-1,-guard-1,0,0);
    const auto last=_mm_setr_epi16(2560+margin,1792+guard,0,0,2560+margin,1792+guard,0,0);
    const auto limit=_mm_setr_epi16(2559,1791,0,0,2559,1791,0,0);
    const auto weights=_mm_setr_epi16(-1,-2,0,0,-1,-2,0,0);
    for(;count>=2;count-=2,point+=8){
        const auto v=_mm_loadu_si128(reinterpret_cast<const __m128i*>(point));
        const auto valid=_mm_cmpeq_epi16(_mm_and_si128(v,_mm_set1_epi16(0x104)),_mm_set1_epi16(4));
        const auto inside=_mm_and_si128(_mm_cmpgt_epi16(v,first),_mm_cmpgt_epi16(last,v));
        const auto outside=_mm_or_si128(_mm_cmpgt_epi16(v,limit),_mm_cmpgt_epi16(_mm_setzero_si128(),v));
        // True lanes are -1. Multiply by the negative bit weights, add
        // each pair and move the sum into the flags word of its own record.
        const auto bits=_mm_slli_epi64(_mm_madd_epi16(_mm_and_si128(inside,outside),weights),48);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(point),_mm_or_si128(v,_mm_and_si128(bits,valid)));
    }
#endif
    for(;count;--count,point+=4)
        point[3]=terrain_visibility(point[3],point[0],point[1],margin,guard);
}
static void __cdecl world_projected(void*cpu){
    uint32_t sp=0,count=0;memcpy(&sp,(BYTE*)cpu+0x2c,4);
    bool valid=enabled&&wide_picture()&&sp<=UINT32_MAX-8&&
        (deck_renderer?terrain_count(sp+4,count):fetch(sp+4,&count,4))&&count>0&&count<=4096;
    world_original(cpu);
    // Models are drawn before the ground, so they take the sides of the frame before.
    const bool wide=enabled&&wide_picture()&&height>0;
    const int guard=wide?int(std::ceil(4*turn_guard(width,height,448))):0;
    const int margin=wide?world_margin()+guard:0;
    world_models::widen(margin);
    if(!valid)return;
    ReadableRegion writable;
    for(uint32_t i=0;i<count;){
        const uint32_t addr=engine_layout->terrain_points+8*i;
        const uint32_t n=std::min(count-i,(4096u-(addr&4095u))/8u);
        auto point=deck_renderer?terrain_points(addr,8*n,writable):(int16_t*)writable_guest(addr,8*n);
        if(!point||!n)break;
        widen_terrain(point,n,margin,guard);
        i+=n;
    }
}
static void (__cdecl *sky_original)(void*);
static void __cdecl wide_sky(void*cpu){
    uint32_t sp,packet=0;memcpy(&sp,(BYTE*)cpu+0x2c,4);
    if(enabled&&wide_picture()&&sp<=UINT32_MAX-12&&fetch(sp+8,&packet,4)&&
        (packet==engine_layout->sky_packets[0]||packet==engine_layout->sky_packets[1])){
        auto q=(int16_t*)writable_guest(packet+8,28);
        if(q&&q[0]==0&&q[4]==2560&&q[8]==0&&q[12]==2560){
            const int margin=world_margin();
            q[0]=q[8]=-margin;q[4]=q[12]=2560+margin;
        }
    }
    sky_original(cpu);
}
static bool install_world(){
    // 53BB90 submits terrain; 53C750 projects the second block pass into
    // the same guest buffer. Both have two traversal paths.
    BYTE* base=(BYTE*)engine;
    BYTE* target=base+engine_layout->terrain_target;
    for(auto rva:engine_layout->terrain_calls){
        BYTE* s=base+rva;int32_t rel;memcpy(&rel,s+1,4);
        if(s[0]!=0xe8||s+5+rel!=target||s[-1]!=0xfc||s[5]!=0x8b||s[6]!=0x4e)return false;}
    world_original=(void(__cdecl*)(void*))target;
    BYTE* sky=base+engine_layout->sky_target;
    for(auto rva:engine_layout->sky_calls){
        BYTE* s=base+rva;int32_t rel;memcpy(&rel,s+1,4);
        if(s[0]!=0xe8||s+5+rel!=sky)return false;
    }
    sky_original=(void(__cdecl*)(void*))sky;
    // Disassembly of guest 53d3c0+3a2/+3a8 and 5513a0+1d9:
    // skip the old horizontal rejection only. Vertical/depth branches follow.
    const auto& legacy=engine_layout->terrain_branches;
    for(auto&b:legacy)if(memcmp((BYTE*)engine+b.rva,b.bytes,6))return false;
    identify_terrain_page_table();if(!deck_renderer)terrain_page_table=nullptr;
    for(auto&b:legacy){auto p=(BYTE*)engine+b.rva;DWORD old,tmp;
        if(!VirtualProtect(p,6,PAGE_EXECUTE_READWRITE,&old))return false;
        memset(p,0x90,6);FlushInstructionCache(GetCurrentProcess(),p,6);VirtualProtect(p,6,old,&tmp);}
    for(auto rva:engine_layout->sky_calls){BYTE* s=base+rva;DWORD old,tmp;if(!VirtualProtect(s,5,PAGE_EXECUTE_READWRITE,&old))return false;
        uint32_t rel=(uint32_t)(uintptr_t)&wide_sky-(uint32_t)(uintptr_t)(s+5);
        memcpy(s+1,&rel,4);FlushInstructionCache(GetCurrentProcess(),s,5);VirtualProtect(s,5,old,&tmp);}
    for(auto rva:engine_layout->terrain_calls){BYTE* s=base+rva;DWORD prot;if(!VirtualProtect(s,5,PAGE_EXECUTE_READWRITE,&prot))return false;
        uint32_t rel=(uint32_t)(uintptr_t)&world_projected-(uint32_t)(uintptr_t)(s+5);
        memcpy(s+1,&rel,4);FlushInstructionCache(GetCurrentProcess(),s,5);DWORD ignored;VirtualProtect(s,5,prot,&ignored);}
    return true;
}
static bool install(){
    BYTE*site=(BYTE*)engine+engine_layout->battle_call;BYTE*target=(BYTE*)engine+engine_layout->battle_target;
    // Fail closed if either the original direct call or its surrounding
    // translated instructions differ. No executable on disk is changed.
    const BYTE suffix[]={0x6a,0xff,0xe8};int32_t old=0;
    memcpy(&old,site+1,4);
    if(site[-1]!=0x56||site[0]!=0xe8||site+5+old!=target||memcmp(site+5,suffix,sizeof(suffix)))return false;
    original=(void(__cdecl*)(void*))target;
    DWORD prot;
    if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&prot))return false;
    uint32_t delta=(uint32_t)(uintptr_t)&projected-(uint32_t)(uintptr_t)(site+5);
    memcpy(site+1,&delta,4);FlushInstructionCache(GetCurrentProcess(),site,5);
    DWORD ignored;VirtualProtect(site,5,prot,&ignored);return true;
}
static bool install_stage(){
    BYTE* site=(BYTE*)engine+engine_layout->stage_call;
    BYTE* target=(BYTE*)engine+engine_layout->stage_target;
    int32_t displacement;memcpy(&displacement,site+1,4);
    const BYTE suffix[]={0x83,0x46,0x2c,0x14};
    if(site[-1]!=0xfc||site[0]!=0xe8||site+5+displacement!=target||
       memcmp(site+5,suffix,sizeof(suffix)))return false;
    DWORD protect;
    if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protect))return false;
    stage_original=(void(__cdecl*)(void*))target;
    uint32_t delta=(uint32_t)(uintptr_t)&draw_stage-(uint32_t)(uintptr_t)(site+5);
    memcpy(site+1,&delta,4);FlushInstructionCache(GetCurrentProcess(),site,5);
    DWORD ignored;VirtualProtect(site,5,protect,&ignored);return true;
}
}
