#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

using namespace geo;

int main(){
    assert(QueryPerformanceFrequency(&frequency));
    wchar_t folder[MAX_PATH],path[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,folder)>0);
    assert(GetTempFileNameW(folder,L"fps",0,path));
    assert(WritePrivateProfileStringW(L"Display",L"Wide",L"0",path));
    assert(WritePrivateProfileStringW(L"Retro",L"Selected",L"7",path));
    auto stored_fps=[&](){return int(GetPrivateProfileIntW(L"Display",L"FPS",-1,path));};

    // Not stored, the two choices, and what earlier versions stored (30, 90, 120, follow the
    // display, anything else): all but 0 asked for more than the game's own frame rate.
    for(const int saved:{-7,0,30,60,90,120,-1,-2,47}){
        if(saved!=-7)assert(retro_panel::number(path,L"Display",L"FPS",saved));
        display_settings.load(path);
        const int setting=saved?60:0;
        assert(display_settings.fps_setting==setting);
        // This test has no game: without the engine route the in-between frames stand in.
        assert(!display_settings.engine&&display_settings.fps==setting);
        assert(stored_fps()==(saved==-7?-1:setting));
    }

    assert(retro_panel::number(path,L"Display",L"FPS",0));
    display_settings.load(path);
    retro_panel::handle_key(VK_F8,path,display_settings.retro);
    retro_panel::row=retro_panel::FPS;
    static int selected=-1;
    display_settings.engine_select=[](bool on){selected=on;};
    auto step=[&](UINT key,int setting){
        can_present=true;selected=-1;
        retro_panel::handle_key(key,path,display_settings.retro);
        assert(!retro_panel::save_failed()&&!can_present);
        assert(display_settings.fps_setting==setting&&stored_fps()==setting);
        if(display_settings.engine_ready){
            // The engine runs at 60 itself: nothing is generated in between.
            assert(display_settings.engine==(setting==60)&&display_settings.fps==0&&selected==(setting==60));
        }else{
            assert(!display_settings.engine&&display_settings.fps==setting&&selected==0);
            if(setting)assert(output_period()==1./60);
        }
    };
    for(const bool ready:{false,true}){
        display_settings.engine_ready=ready;
        step(VK_RIGHT,60);step(VK_RIGHT,0);step(VK_LEFT,60);step(VK_LEFT,0);
    }
    step(VK_RIGHT,60);
    // The display's refresh rate no longer changes the choice.
    for(const unsigned hz:{0u,50u,60u,90u,144u}){
        display_settings.monitor_refresh(hz);
        assert(display_settings.fps_setting==60&&display_settings.engine&&display_settings.fps==0);
    }
    display_settings.load(path);
    assert(display_settings.fps_setting==60&&display_settings.engine);
    assert(!display_settings.wide&&GetPrivateProfileIntW(L"Retro",L"Selected",-1,path)==7);
    assert(DeleteFileW(path));
    std::puts("Original/60 settings and migration OK");
}
