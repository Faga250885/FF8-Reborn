#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>
namespace fix=geo::native_pose::world_projection;
// A stand-in for the projector: X arrives in EDX, Y in EAX, the output record hangs from [ebp-18]
// and the input cursor from [ebp-0c]. It packs exactly as the engine does.
extern "C" __attribute__((naked)) uint32_t __cdecl project(int,int,void*,uint32_t*){
    __asm__ volatile(
        "pushl %ebp\n\tmovl %esp,%ebp\n\tsubl $0x20,%esp\n\tpushl %esi\n\tpushl %edi\n\tpushl %ebx\n\t"
        "movl $0x1234567,%esi\n\tmovl $0x7654321,%ebx\n\t"
        "movl 16(%ebp),%ecx\n\tmovl %ecx,-0x18(%ebp)\n\tmovl $40,-0xc(%ebp)\n\t"
        "movl 8(%ebp),%edx\n\tmovl 12(%ebp),%eax\n\t"
        ".byte 0x8b,0x7d,0xe8,0x8b,0xc8,0x83,0x45,0xf4,0x08,0xc1,0xe1,0x10\n\t"
        "movzwl %dx,%eax\n\torl %eax,%ecx\n\tmovl %ecx,4(%edi)\n\t"
        "movl 20(%ebp),%edi\n\tmovl %esi,(%edi)\n\tmovl %ebx,4(%edi)\n\tmovl -0xc(%ebp),%eax\n\tmovl %eax,8(%edi)\n\t"
        "movl %ecx,%eax\n\tpopl %ebx\n\tpopl %edi\n\tpopl %esi\n\tmovl %ebp,%esp\n\tpopl %ebp\n\tret");
}
static int16_t record[4];static uint32_t kept[3];
static void check(int x,int y,int want_x,int want_y){
    const uint32_t packed=project(x,y,record,kept);
    assert(int16_t(packed)==int16_t(want_x)&&int16_t(packed>>16)==int16_t(want_y));
    assert(record[2]==int16_t(want_x)&&record[3]==int16_t(want_y));
    assert(kept[0]==0x1234567&&kept[1]==0x7654321&&kept[2]==48); // nothing else moved
}
int main(){
    check(100,40000,100,40000-65536);          // the game: far below comes back above the screen
    // The guest routine as both editions have it, calling the stand-in.
    static BYTE routine[0x20]={0x55,0x8b,0xec,0x56,0x8b,0x75,0x08,0x8b,0x46,0x2c,0x83,0xc0,0x04,0x50,0xe8,0,0,0,0,0x50,0xe8};
    static BYTE body[0x500]{};
    int32_t delta=int32_t(body-(routine+0x19));memcpy(routine+0x15,&delta,4);
    assert(!fix::find(routine)&&!fix::install(routine)); // not the code expected: left alone
    delta=int32_t(reinterpret_cast<BYTE*>(&project)-(routine+0x19));memcpy(routine+0x15,&delta,4);
    assert(fix::install(routine)&&!fix::install(routine));
    check(100,40000,100,32767);
    for(int x:{-2000000000,-32769,-32768,-5000,0,2560,32767,32768,70000,2000000000})
        for(int y:{-2000000000,-32769,-32768,-1,0,1791,32767,32768,98304,2000000000})
            check(x,y,std::clamp(x,-32768,32767),std::clamp(y,-32768,32767));
    puts("Close world-map corners stay on their own side of the screen");
}
