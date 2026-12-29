#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace motion=rate::field_motion;
// Actor order and model slots deliberately differ from party order.
enum Actor : unsigned { first, stranger, leader, second, count };
static constexpr uint32_t list=0x10000,models=0x11000,clips=0x12000,bytes=12;
static constexpr unsigned slots[count]={11,4,7,2};
static constexpr int delay[count]={14,14,0,29};
static constexpr int keys[]={16,44,104,68};
static uint32_t actor(unsigned i){return list+i*motion::stride;}
static uint32_t model(unsigned i){return models+i*0x100;}
static uint32_t idle(unsigned i){return clips+i*0x100+0x20;}
static uint32_t run(unsigned i){return clips+i*0x100+0x40;}
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(24*4096);
static unsigned used=0;
template<class T>static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<24);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(address&4095));
}
static int joint(unsigned i,unsigned phase){
    const int a=keys[(phase>>4)&3],b=keys[((phase>>4)+1)&3];
    return 8*int(i)+a+(b-a)*int(phase&15)/16;
}
static int seen[count],root[count];
static void __cdecl draw(void*){
    for(unsigned i=0;i<count;++i){
        const auto data=cell<uint32_t>(model(i)+8);
        const auto cursor=cell<uint16_t>(model(i)+0x52);
        const auto frame=data+(cursor>>4)*bytes;
        seen[i]=cell<BYTE>(frame+8);
        root[i]=cell<int16_t>(frame);
        const bool moving=data==run(i);
        assert(cell<uint16_t>(frame+6)==(moving?0x1234:0x5678));
        assert(cell<BYTE>(frame+11)==(moving?0xc0:0x40));
    }
}
static void render(){
    // Observe the draw itself, then verify every actor, model, cursor,
    // joint and local translation was restored, including on redraws.
    BYTE saved[3][4096];
    for(unsigned i=0;i<3;++i)memcpy(saved[i],&cell<BYTE>(list+i*4096),4096);
    rate::pose(nullptr);
    for(unsigned i=0;i<3;++i)assert(!memcmp(saved[i],&cell<BYTE>(list+i*4096),4096));
}
enum class Path { trail, quantized, wrong_delay, last_only, ambiguous, diverged, script, release, shared, overlap, disabled };
static void scenario(Path path){
    rate::reset_field_animation();
    geo::display_settings.smooth_field_animations=path!=Path::disabled;
    // Cross tick rollover, and let step 40 fall on a search tick so a
    // single coincidence exercises the two-point confirmation guard.
    cell<uint32_t>(rate::field_frames)=UINT32_MAX-31;
    unsigned phase[count]={16,0,0,40};
    const bool following=path==Path::trail||path==Path::quantized;
    int step=0;
    auto tick=[&](bool moving,bool restart=false){
        auto& frame=cell<uint32_t>(rate::field_frames);
        ++frame;
        if(moving)++step;
        else rate::field_contact::hit={actor(leader),frame,27};
        cell<uint16_t>(motion::buttons)=(!moving&&path==Path::release)?0:0x1000;
        for(unsigned i=0;i<count;++i){
            const bool companion=i==first||i==second;
            const bool miss=companion&&(path==Path::wrong_delay||(path==Path::last_only&&step<40));
            const int t=step-delay[i]-(miss?1:0);
            // The nearby NPC follows the exact XY path on a different
            // elevation. The party follows every bend, including Z.
            cell<int32_t>(actor(i)+0x190)=4096*t;
            cell<int32_t>(actor(i)+0x194)=64*t*t;
            const bool off=(i==stranger&&path!=Path::ambiguous)||(companion&&!moving&&path==Path::diverged);
            cell<int32_t>(actor(i)+0x198)=128*t+(off?1:0);
            if(path==Path::quantized){
                // The recorded Balamb Hall trail loses the 12 fractional
                // bits towards zero on followers, including negative Y.
                auto point=[&](int n){return i==leader?n:n/4096*4096;};
                cell<int32_t>(actor(i)+0x190)=point(4096*(t-50)-224);
                cell<int32_t>(actor(i)+0x194)=point(-4096*8000+63432*t);
                cell<int32_t>(actor(i)+0x198)=point(4096*567)+(off?1:0);
            }
            cell<uint16_t>(actor(i)+motion::script)=uint16_t(companion&&!moving&&path==Path::script);
            if(moving)phase[i]=(phase[i]+8)&63;
            cell<uint16_t>(model(i)+0x7e)=moving?2:0;
            cell<uint32_t>(model(i)+8)=moving?run(i):idle(i);
            cell<uint16_t>(model(i)+0xc)=moving?64:16;
            cell<uint16_t>(model(i)+0x52)=uint16_t(moving?(restart?8:phase[i]):0);
        }
        // Alias the first follower's idle pose exactly, or put the second
        // follower's key at the end of a longer NPC clip.
        if(!moving&&path==Path::shared)cell<uint32_t>(model(stranger)+8)=idle(first);
        if(!moving&&path==Path::overlap){
            cell<uint32_t>(model(stranger)+8)=idle(second)-bytes;
            cell<uint16_t>(model(stranger)+0xc)=32;
            cell<uint16_t>(model(stranger)+0x52)=16;
        }
        render();
    };
    for(int i=0;i<40;++i)tick(true);
    auto check=[&](bool moving){
        for(unsigned i:{first,second,stranger}){
            const bool eligible=(following&&i!=stranger)||(path==Path::overlap&&i==first)||
                                ((path==Path::shared||path==Path::ambiguous)&&i==second);
            const int expected=eligible?joint(i,phase[i]):moving?joint(i,8):0;
            if(seen[i]!=expected)fprintf(stderr,"path %d step %d moving %d actor %u expected %d saw %d\n",
                                        int(path),step,moving,i,expected,seen[i]);
            assert(seen[i]==expected);
            assert(root[i]==(expected?-expected:17));
        }
    };
    for(int cycle=0;cycle<(following?48:1);++cycle){
        for(int blocked=0;blocked<=cycle%4;++blocked){
            tick(false);check(false);
            render();check(false); // no extra tick or trail entry
        }
        if(following){
            tick(true,true);check(true);
            render();check(true);
        }
    }
}
int main(){
    geo::native_pose::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);rate::pose_original=draw;
    cell<uint16_t>(engine_layout->field)=27;
    cell<uint32_t>(rate::others)=list;cell<uint8_t>(rate::other_count)=count;
    cell<uint16_t>(rate::player_index)=leader;
    cell<uint8_t>(motion::locked)=0;
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0;
    for(unsigned i=0;i<count;++i){
        cell<BYTE>(actor(i)+0x256)=BYTE(slots[i]);
        cell<BYTE>(actor(i)+0x250)=1;cell<BYTE>(actor(i)+0x251)=2;
        cell<int16_t>(actor(i)+0x208)=8;
        cell<uint32_t>(rate::models+slots[i]*4)=model(i);cell<uint16_t>(model(i)+0xe)=2;
        cell<int16_t>(idle(i))=17;cell<uint16_t>(idle(i)+6)=0x5678;cell<BYTE>(idle(i)+11)=0x40;
        for(unsigned k=0;k<4;++k){
            const auto frame=run(i)+k*bytes;
            cell<int16_t>(frame)=int16_t(-joint(i,k*16));cell<uint16_t>(frame+6)=0x1234;
            cell<BYTE>(frame+8)=BYTE(joint(i,k*16));cell<BYTE>(frame+11)=0xc0;
        }
    }
    for(auto path:{Path::trail,Path::quantized,Path::wrong_delay,Path::last_only,Path::ambiguous,Path::diverged,
                   Path::script,Path::release,Path::shared,Path::overlap,Path::disabled})
        scenario(path);
    puts("Party trails, interrupted steps, nearby NPC, clip sharing and native restoration passed.");
}
