#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// The battle's draw list over a made-up memory: an ordering table, its nodes and their primitives.
using BYTE=unsigned char;
static std::vector<BYTE> memory(0x400000);
static constexpr uint32_t start=0x1b00000;
static bool inside(uint32_t address,size_t size){return address>=start&&address-start+size<=memory.size();}
namespace native_pose {
static bool fetch(uint32_t address,void* out,size_t size){if(!inside(address,size))return false;memcpy(out,&memory[address-start],size);return true;}
}
static bool store(uint32_t address,const BYTE* data,size_t size){if(!inside(address,size))return false;memcpy(&memory[address-start],data,size);return true;}
static std::string said;
static void log(const char* text){said+=text;}
static constexpr uint32_t pool_base=0x1c48828,pool_at=0x1ca8828,pool_size=0x60000;
static uint32_t rd32(uint32_t address){uint32_t v=0;native_pose::fetch(address,&v,4);return v;}
static void wr32(uint32_t address,uint32_t v){store(address,(const BYTE*)&v,4);}
#include "../src/battle_nodes.h"

static constexpr uint32_t table=0x1b00100,prims=0x1cb0000;
static constexpr unsigned depths=64;
static uint32_t next_prim;
static void begin(){
    memset(memory.data(),0,memory.size());wr32(pool_at,pool_base);next_prim=prims;
    // As the engine clears it: each depth leads to the one before, the first ends the list.
    for(unsigned i=0;i<depths;++i)wr32(table+4*i,i?table+4*(i-1):0xffffffu);
}
// As the engine adds a piece: a node from the pool, put at the head of its depth.
static uint32_t add(unsigned depth,BYTE length=5){
    const uint32_t node=rd32(pool_at),prim=next_prim;
    if(node-pool_base>=pool_size)return 0;
    const uint32_t old=rd32(table+4*depth);
    wr32(node,prim);const BYTE high=BYTE(old>>24);store(node+0x16,&high,1);
    const BYTE mark=BYTE(prim>>4);store(node+0x14,&mark,1);
    wr32(prim,uint32_t(length)<<24|(old&0xffffff));wr32(table+4*depth,node);
    wr32(pool_at,node+node_size);next_prim+=0x20;return prim;
}
// The pieces in the order the engine would draw them.
static std::vector<uint32_t> walk(){
    std::vector<uint32_t> out;uint32_t at=table+4*(depths-1);
    for(unsigned n=0;n<200000;++n){
        if(at>=pool_base&&at<pool_base+pool_size){
            const uint32_t prim=rd32(at),tag=rd32(prim);BYTE high=0,mark=0;
            native_pose::fetch(at+0x16,&high,1);native_pose::fetch(at+0x14,&mark,1);
            assert(mark==BYTE(prim>>4)&&tag>>24==5);
            out.push_back(prim);if((tag&0xffffff)==0xffffff)return out;
            at=uint32_t(high)<<24|(tag&0xffffff);
        }else{const uint32_t next=rd32(at);if((next&0xffffff)==0xffffff)return out;at=next;}
    }
    assert(!"the list does not end");return out;
}
static constexpr uint32_t list=table+4*(depths-1);

static void a_heavy_scene_fits_again(){
    begin();
    // Effects and the floor stay; the models in the middle are drawn again.
    for(unsigned i=0;i<1500;++i)assert(add(i*7%depths));
    const uint32_t from=next_prim;
    for(unsigned i=0;i<9000;++i)assert(add(i*5%depths));
    const uint32_t to=next_prim;
    for(unsigned i=0;i<700;++i)assert(add(i*11%depths));
    std::vector<uint32_t> kept;for(uint32_t p:walk())if(p<from||p>=to)kept.push_back(p);
    assert(kept.size()==2200&&nodes_used()==11200);
    assert(unlink(list,{{from,to}})==9000);
    assert(walk()==kept);
    const uint32_t top=compact(list);
    assert(top==pool_base+2200*node_size);
    assert(walk()==kept);                       // the same pieces, in the same order
    for(int frame=0;frame<4;++frame){
        wr32(pool_at,top);const uint32_t again=next_prim;
        for(unsigned i=0;i<9000;++i)assert(add(i*5%depths));
        assert(nodes_used()==11200&&walk().size()==11200);
        keep_drawable();assert(nodes_used()==11200);
        assert(unlink(list,{{again,next_prim}})==9000&&walk()==kept);
    }
    assert(said.empty());
}
static void a_list_without_pieces(){
    begin();assert(walk().empty());
    assert(compact(list)==pool_base);assert(walk().empty());
}
static void a_damaged_list_is_left_alone(){
    begin();for(unsigned i=0;i<50;++i)add(i%depths);
    wr32(table+4*20,0x10);                      // leads nowhere
    const std::vector<BYTE> before=memory;
    assert(!compact(list)&&memory==before);
    begin();add(3);wr32(table+4*3,pool_base+4);  // not the start of a node
    const std::vector<BYTE> other=memory;
    assert(!compact(list)&&memory==other);
}
// One node short of the whole pool is the most the engine draws.
static void a_full_pool_is_still_drawn(){
    begin();while(add(nodes_used()%depths)){}
    assert(nodes_used()==pool_nodes);
    keep_drawable();assert(nodes_used()<pool_nodes);
    assert(walk().size()==pool_nodes&&said.find("more pieces")!=std::string::npos);
}
int main(){
    static_assert(pool_nodes==0x4000,"the engine's own count");
    a_heavy_scene_fits_again();a_list_without_pieces();a_damaged_list_is_left_alone();a_full_pool_is_still_drawn();
    puts("battle nodes ok");
}
