#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace motion=geo::engine_rate::field_motion;
using Clip=motion::Clip;
static uint32_t pages[0x3000]{};
int main(){
    // Place the three actor selectors across two guest pages in reverse
    // host order. The active model header is already local to Sample.
    std::vector<BYTE> memory(2*4096);
    pages[0x10]=uint32_t(uintptr_t(memory.data()+4096));
    pages[0x11]=uint32_t(uintptr_t(memory.data()));
    geo::native_pose::guest_page_table=pages;
    constexpr uint32_t actor=0x11000-0x250;
    BYTE header[0x80]{};
    auto selectors=[&](BYTE idle,BYTE walk,BYTE run){
        memory[8191]=idle;memory[0]=walk;memory[1]=run;
    };
    auto classify=[&](uint16_t id){
        memcpy(header+0x7e,&id,2);
        return motion::classify(actor,header);
    };
    assert(classify(0)==Clip::unknown);
    selectors(0,1,2);
    assert(classify(0)==Clip::idle&&classify(1)==Clip::walk&&classify(2)==Clip::run);
    assert(classify(3)==Clip::other);
    // A field can replace the three defaults. High byte IDs must not
    // alias a valid clip simply because the low byte happens to match.
    selectors(5,198,0);
    assert(classify(5)==Clip::idle&&classify(198)==Clip::walk&&classify(0)==Clip::run);
    assert(classify(1)==Clip::other&&classify(0x105)==Clip::unknown);
    selectors(1,1,2);assert(classify(1)==Clip::unknown);
    selectors(1,2,2);assert(classify(2)==Clip::unknown);
    selectors(1,2,1);assert(classify(1)==Clip::unknown);
    selectors(0,1,2);
    engine_layout=&engine_layouts[1];assert(classify(1)==Clip::unknown);
    engine_layout=&engine_layouts[0];assert(classify(1)==Clip::walk);
    assert(motion::classify(actor,nullptr)==Clip::unknown);
    assert(motion::classify(0,header)==Clip::unknown);
    assert(motion::classify(UINT32_MAX-0x250,header)==Clip::unknown);
    pages[0x11]=0;assert(classify(0)==Clip::unknown);
    puts("Field idle/walk/run IDs, remapping, split pages and invalid selectors passed.");
}
