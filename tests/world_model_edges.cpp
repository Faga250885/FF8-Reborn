#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>
namespace edges=geo::native_pose::world_models;
// Calls the patched test the way the engine does: the corner's X in AX, the answer in AL.
static BYTE* at_test=nullptr;
static uint32_t ecx,edx,edi;
static bool inside(int x){
    uint32_t answer=uint16_t(int16_t(x))|0xabcd0000u;ecx=0x1234567;edx=0x7654321;edi=0xa00;
    __asm__ volatile("call *%4":"+a"(answer),"+c"(ecx),"+d"(edx),"+D"(edi):"m"(at_test):"cc","memory");
    assert(ecx==0x1234567&&edx==0x7654321&&edi==0xa00);
    return uint8_t(answer)!=0;
}
static void build(BYTE* code,const int (&tests)[3]){
    memset(code,0x90,0x300);memcpy(code,edges::limit,sizeof(edges::limit));
    for(int offset:tests){memcpy(code+offset,edges::test,sizeof(edges::test));code[offset+6]=0xc3;}
}
int main(){
    auto code=static_cast<BYTE*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    for(const auto* tests:{&edges::tests,&edges::tests_japanese}){
        build(code,*tests);
        code[(*tests)[2]]^=1;                       // not the code expected: nothing is touched
        static BYTE before[0x300];memcpy(before,code,sizeof(before));
        assert(!edges::install(code,*tests)&&!memcmp(before,code,sizeof(before)));
        code[(*tests)[2]]^=1;
        // The engine's own answer, to compare a 4:3 picture with.
        bool native[65536];
        at_test=code+(*tests)[0];for(int x=-32768;x<32768;++x)native[x+32768]=inside(x);
        assert(native[32768]&&native[32768+2559]&&!native[32768+2560]&&!native[32767]);
        assert(edges::install(code,*tests)&&!edges::install(code,*tests));
        for(int offset:*tests){
            at_test=code+offset;
            edges::widen(0);
            for(int x=-32768;x<32768;++x)assert(inside(x)==native[x+32768]);
            for(int margin:{1,330,860,1910,8192}){
                edges::widen(margin);
                for(int x=-32768;x<32768;++x)assert(inside(x)==(x>=-margin&&x<2560+margin));
            }
        }
    }
    puts("World map models reach the sides of a wide picture; 4:3 is the game's own");
}
