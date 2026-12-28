#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

using namespace geo;

int main(){
    std::vector<BYTE> module(0x1897000);
    BYTE mode_page[4096]{},object_page[4096]{},loop_page[4096]{};
    engine=reinterpret_cast<HMODULE>(module.data());
    auto guest_page=[&](unsigned address,BYTE* page){
        auto table=reinterpret_cast<DWORD*>(module.data()+0x188edd0);
        table[address>>12]=DWORD(uintptr_t(page));
        return page+(address&4095);
    };
    const unsigned object=0x10000;
    auto mode_location=guest_page(0x1cd8fc6,mode_page);
    memcpy(guest_page(0x1a79d88,object_page),&object,sizeof(object));
    auto callback=guest_page(object+0xb40,loop_page);
    display_settings.wide=false;
    for(const short scene:{1,2,3,6}){
        memcpy(mode_location,&scene,sizeof(scene));
        // Only a battle the engine draws several times per tick is captured in 4:3.
        for(const bool capture:{false,true}){
            engine_battle_capture=capture;assert(game_mode()==scene&&native_deck_frame()==!capture);
        }
        engine_battle_capture=false;
    }
#ifdef GEO_NATIVE_CAPTURE
    for(int y:{-80,1792,1871}){
        assert(native_pose::terrain_visibility(5,100,y,250,80)==7);
        assert(native_pose::terrain_visibility(4,-10,y,250,80)==7);
        assert(native_pose::terrain_visibility(0x105,100,y,250,80)==0x105);
        assert(native_pose::terrain_visibility(1,100,y,250,80)==1);
        for(int x:{-251,2810})assert(native_pose::terrain_visibility(4,x,y,250,80)==6);
        for(int x:{-250,2809}){
            assert(native_pose::terrain_visibility(4,x,y,250,80)==7);
            for(int flags:{0,0x100,0x104})assert(native_pose::terrain_visibility(flags,x,y,250,80)==flags);
        }
    }
    for(int y:{-81,1872})assert(native_pose::terrain_visibility(5,100,y,250,80)==5);
    // A visible triangle crossing the left or right guard at 1920x1080.
    // Only the outer corner carries Y. Moving by a quarter-pixel must not
    // make the native triangle test reject it for one frame.
    for(bool right:{false,true}){
        auto vertex=[right](int x,int y){
            if(right)x=2559-x;
            const int flags=4|(x>=0&&x<2560?1:0)|(y>=0&&y<1792?2:0);
            return native_pose::terrain_visibility(flags,x,y,720,399);
        };
        const int other=vertex(500,-450)|vertex(1000,2250);
        assert(other==5);
        for(int x:{-719,-720,-721})assert(((vertex(x,1850)|other)&3)==3);
        assert(((vertex(-721,2191)|vertex(500,2300)|vertex(1000,2250))&3)!=3);
        assert(((vertex(-721,1850)|vertex(-730,-450)|vertex(-780,2250))&3)!=3);
    }
    const short battle=3;
    const unsigned encounter=0x559890;
    memcpy(mode_location,&battle,sizeof(battle));
    memcpy(callback,&encounter,sizeof(encounter));
    display_settings.engine=true;
    assert(game_mode()==encounter_transition&&native_deck_frame());
    memset(callback,0,sizeof(encounter));
#endif
    display_settings.wide=true;assert(!native_deck_frame());
    std::puts("Native gameplay routing OK");
}
