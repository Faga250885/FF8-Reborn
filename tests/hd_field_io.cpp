// Synthetic tile pack and nested field archives. No game files or GL context.
#define GEO_TEST
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
static HANDLE counted;
static unsigned reads;
static BOOL WINAPI count_read(HANDLE h,LPVOID p,DWORD n,LPDWORD got,LPOVERLAPPED event){
    if(h==counted)++reads;
    return ReadFile(h,p,n,got,event);
}
#define ReadFile count_read
#include "../src/geometry.cpp"
#undef ReadFile

namespace td=geo::texture_dump;
namespace bg=td::bg;
using Bytes=std::vector<BYTE>;
static HANDLE scratch(const char* name){
    counted=CreateFileA(name,GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,
                        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    assert(counted!=INVALID_HANDLE_VALUE);
    return counted;
}
static void append(const void* data,DWORD n){
    DWORD written;
    assert(WriteFile(counted,data,n,&written,nullptr)&&written==n);
}
static void tiles(){
    bg::dat=scratch("field-tiles.tmp");
    Bytes packed(td::HTILE*256),detail,small;
    unsigned seed=11;
    for(auto& b:packed){seed=seed*1664525u+1013904223u;b=BYTE(seed>>24);}
    append(packed.data(),DWORD(packed.size()));
    bg::groups.resize(1);bg::groups.front().members={0,1};
    const bg::Known page{0,0,0,1};
    bg::slots.assign(512,UINT32_MAX);
    const auto check=[&](unsigned expected){
        reads=0;
        assert(bg::tiles_of(page,detail,small)&&reads==expected);
        Bytes ref(detail.size()),base(small.size());
        for(unsigned i=0;i<256;++i){
            const auto tile=bg::slots[i+256]==UINT32_MAX?bg::slots[i]:bg::slots[i+256];
            if(tile==UINT32_MAX)continue;
            for(int y=0;y<16;++y)for(int x=0;x<16;++x){
                const auto block=packed.data()+tile*td::HTILE+(16*y+x)*10;
                const int u=(i%16)*16+x,v=(i/16)*16+y;
                unsigned sums[3]{};
                for(int j=0;j<4;++j)for(int k=0;k<4;++k){
                    const int code=(block[6+j]>>(2*k))&3;
                    BYTE* p=ref.data()+((v*4+j)*td::HD+u*4+k)*4;
                    for(int c=0;c<3;++c){
                        const int a=block[2-c],b=block[5-c];
                        p[c]=BYTE(code==0?a:code==1?b:code==2?(2*a+b+1)/3:(a+2*b+1)/3);
                        sums[c]+=p[c];
                    }
                    p[3]=255;
                }
                BYTE* m=base.data()+(256*v+u)*4;
                for(int c=0;c<3;++c)m[c]=BYTE((sums[c]+8)/16);
                m[3]=255;
            }
        }
        assert(ref==detail&&base==small);
    };
    check(0);
    // Palette fallback across holes, repeated offsets and reversed order.
    bg::slots[0]=73;bg::slots[256]=4;bg::slots[45]=5;
    bg::slots[64]=5;bg::slots[511]=2;
    check(3);
    for(unsigned i=0;i<256;++i)bg::slots[256+i]=i;
    check(1);
    bg::slots[511]=256;
    assert(!bg::tiles_of(page,detail,small)); // Short final read.
    CloseHandle(bg::dat);bg::dat=INVALID_HANDLE_VALUE;
}
static void maps(){
    bg::zzz=scratch("field-maps.tmp");
    unsigned offset=0;
    const auto put=[&](std::string name,const void* data,DWORD size){
        bg::outer.names.push_back(name);bg::outer.files.push_back({size,offset,0});
        append(data,size);offset+=size;
    };
    const std::string prefix="fields\\mapdata\\ab\\";
    put("fields\\mapdata\\earlier\\room0.fs","!",1);
    for(int i=0;i<5;++i){
        const std::string name="room"+std::to_string(i),file=name+".mim\n";
        const Bytes pixels(438272,BYTE(i+1));const bg::Inside entry{DWORD(pixels.size()),0,0};
        put(prefix+name+".fs",pixels.data(),entry.size);
        put(prefix+name+".fi",&entry,sizeof(entry));
        put(prefix+name+".fl",file.data(),DWORD(file.size()));
    }
    put("unrelated\\room0.fs","!",1);
    bg::index_maps();
    const auto visit=[](int i,unsigned expected){
        reads=0;
        assert(bg::select_mim("room"+std::to_string(i))&&reads==expected);
        assert(bg::mim==Bytes(438272,BYTE(i+1)));
    };
    for(int i=0;i<4;++i)visit(i,3);
    visit(0,0);visit(4,3);visit(0,0);visit(1,3);
    assert(!bg::select_mim("absent")&&!bg::select_mim(""));
    FILETIME modified=bg::archive_time;modified.dwHighDateTime-=1;
    assert(SetFileTime(counted,nullptr,nullptr,&modified));
    visit(1,3);
    bg::field_now=1;bg::active=true;
    bg::context_lost();
    assert(bg::field_now==-2&&!bg::field&&!bg::active&&bg::groups.empty());
    visit(1,3);
    bg::release();visit(1,3);
    CloseHandle(bg::zzz);bg::zzz=INVALID_HANDLE_VALUE;
}
int main(){
    tiles();maps();
    puts("Field tile reads, palette parity, archive lookup, eviction and invalidation passed.");
}
