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
    static int selected=-1,world=-1,battle=-1;
    display_settings.engine_select=[](int in_field,int in_world,int in_battle){selected=in_field;world=in_world;battle=in_battle;};
    auto step=[&](UINT key,int setting){
        selected=-1;
        retro_panel::handle_key(key,path,display_settings.retro);
        assert(!retro_panel::save_failed());
        assert(display_settings.fps_setting==setting&&stored_fps()==setting);
        // The engine runs at that rate itself; on one the mod does not know, the choice waits.
        assert(display_settings.engine==(display_settings.engine_ready&&setting));
        assert(selected==(display_settings.engine_ready?setting:0)&&world==selected&&battle==selected);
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
    // A rate of its own for each kind of scene: absent it follows the general one, and nothing
    // but its own row changes it.
    {
        using D=DisplaySettings;
        assert(display_settings.fps_setting==60);
        for(int zone=0;zone<D::zone_count;++zone)assert(display_settings.zone_fps[zone]==D::same_fps&&stored(retro_panel::zone_keys[zone])==-1);
        const int* reached[]={&selected,&world,&battle};
        for(int zone=0;zone<D::zone_count;++zone){
            retro_panel::row=retro_panel::FieldFPS+zone;
            auto press=[&](UINT key,int own){
                retro_panel::handle_key(key,path,display_settings.retro);
                assert(display_settings.zone_fps[zone]==own&&stored(retro_panel::zone_keys[zone])==own&&display_settings.fps_setting==60);
                for(int z=0;z<D::zone_count;++z)assert(*reached[z]==(z==zone&&own!=D::same_fps?own:60));
                assert(display_settings.engine==(battle!=0));
            };
            // The original fields and world map already run at 30: Original is offered for battles only.
            if(zone==D::battle_zone){press(VK_RIGHT,0);press(VK_RIGHT,30);press(VK_RIGHT,60);press(VK_RIGHT,-1);press(VK_LEFT,60);press(VK_LEFT,30);press(VK_LEFT,0);press(VK_LEFT,-1);}
            else{press(VK_RIGHT,30);press(VK_RIGHT,60);press(VK_RIGHT,-1);press(VK_LEFT,60);press(VK_LEFT,30);press(VK_LEFT,-1);}
        }
        assert(retro_panel::number(path,L"Display",L"FieldFPS",60)&&retro_panel::number(path,L"Display",L"WorldFPS",30)&&
               retro_panel::number(path,L"Display",L"BattleFPS",0)&&retro_panel::number(path,L"Display",L"FPS",30));
        display_settings.load(path);
        assert(selected==60&&world==30&&battle==0&&!display_settings.engine);
        display_settings.select_fps(0);assert(selected==60&&world==30&&battle==0);
        display_settings.engine_ready=false;display_settings.select_fps(60);assert(!selected&&!world&&!battle);
        display_settings.engine_ready=true;
        for(int odd:{0,45,90,-2}){assert(retro_panel::number(path,L"Display",L"WorldFPS",odd));display_settings.load(path);assert(display_settings.zone_fps[D::world_zone]==D::same_fps);}
        // The engine side: every loop looks at its own stage, with the game's speed-up on or off.
        engine_rate::test=true;
        for(int f:{0,30,60})for(int w:{0,30,60})for(int b:{0,30,60}){
            engine_rate::select(f,w,b);
            assert(engine_rate::stage==(f==60?3:0)&&engine_rate::world_stage==(w==60?2:0)&&engine_rate::battle_stage==(b?2:0));
            assert(engine_rate::battle::most_frames()==(b==30?2:4)&&engine_rate::battle::frames_per_tick==engine_rate::battle::most_frames());
            assert(engine_rate::lend(true)==(f==60||w==60));
            assert(!engine_rate::stage&&!engine_rate::world_stage&&engine_rate::battle_stage==(b?2:0));
            engine_rate::lend(false);
            assert(engine_rate::stage==(f==60?3:0)&&engine_rate::world_stage==(w==60?2:0));
        }
        engine_rate::test=false;
    }
    assert(DeleteFileW(path));
    std::puts("Original/30/60, a rate for each kind of scene, menu widths and migration OK");
}
