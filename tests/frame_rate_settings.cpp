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

    // Not stored, the three choices, and what earlier versions stored (90, 120, follow the
    // display, anything else): all but 0 and 30 asked for 60.
    for(const int saved:{-7,0,30,60,90,120,-1,-2,47}){
        if(saved!=-7)assert(retro_panel::number(path,L"Display",L"FPS",saved));
        display_settings.load(path);
        const int setting=saved==-7?DisplaySettings::default_fps:!saved||saved==30?saved:60;
        assert(display_settings.fps_setting==setting);
        assert(!display_settings.engine); // This test has no game.
        assert(stored_fps()==(saved==-7?-1:setting));
    }

    assert(retro_panel::number(path,L"Display",L"FPS",0));
    display_settings.load(path);
    retro_panel::handle_key(VK_F8,path,display_settings.retro);
    retro_panel::row=retro_panel::FPS;
    static int selected=-1;
    display_settings.engine_select=[](int rate){selected=rate;};
    auto step=[&](UINT key,int setting){
        selected=-1;
        retro_panel::handle_key(key,path,display_settings.retro);
        assert(!retro_panel::save_failed());
        assert(display_settings.fps_setting==setting&&stored_fps()==setting);
        // The engine runs at that rate itself; on one the mod does not know, the choice waits.
        assert(display_settings.engine==(display_settings.engine_ready&&setting));
        assert(selected==(display_settings.engine_ready?setting:0));
    };
    for(const bool ready:{false,true}){
        display_settings.engine_ready=ready;
        step(VK_RIGHT,30);step(VK_RIGHT,60);step(VK_RIGHT,0);step(VK_LEFT,60);step(VK_LEFT,30);step(VK_LEFT,0);
    }
    step(VK_LEFT,60);
    display_settings.load(path);
    assert(display_settings.fps_setting==60&&display_settings.engine);
    assert(!display_settings.wide&&GetPrivateProfileIntW(L"Retro",L"Selected",-1,path)==7);
    // The two menu switches: on unless stored, each on its own, and out of reach in 4:3.
    assert(display_settings.wide_battle_menus&&display_settings.wide_menus);
    auto stored=[&](const wchar_t* key){return int(GetPrivateProfileIntW(L"Display",key,-1,path));};
    retro_panel::row=retro_panel::BattleMenus;
    retro_panel::handle_key(VK_RIGHT,path,display_settings.retro);
    assert(display_settings.wide_battle_menus&&stored(L"WideBattleMenus")==-1);
    display_settings.wide=true;
    retro_panel::handle_key(VK_RIGHT,path,display_settings.retro);
    assert(!display_settings.wide_battle_menus&&display_settings.wide_menus&&stored(L"WideBattleMenus")==0&&stored(L"WideMenus")==-1);
    retro_panel::row=retro_panel::GeneralMenus;
    retro_panel::handle_key(VK_LEFT,path,display_settings.retro);
    assert(!display_settings.wide_battle_menus&&!display_settings.wide_menus&&stored(L"WideMenus")==0);
    retro_panel::row=retro_panel::BattleMenus;
    retro_panel::handle_key(VK_RETURN,path,display_settings.retro);
    display_settings.load(path);
    assert(display_settings.wide_battle_menus&&!display_settings.wide_menus);
    assert(DeleteFileW(path));
    std::puts("Original/30/60, menu widths and migration OK");
}
