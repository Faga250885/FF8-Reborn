#pragma once
// Included in engine_rate. On foot, the world map can walk at any angle: it keeps the stick as a
// vector 127 long and works out the heading from it. On PC that path never runs, because the stick
// also arrives as directional buttons and those are asked first. The three reads that choose the
// path are answered here for that one decision. The shared button word stays as it is, so
// menus, messages, the full map and vehicles still see the eight directions.
namespace world_steering {
using Axes=retro_panel::field_stick::Axes;
using ReadWord=uint32_t(__cdecl*)(uint32_t);
static ReadWord original[3]{};
static bool installed=false,steering=false;
static unsigned aligned=0;
static uint32_t across=128,down=128; // the console pad's axes: 0 to 255, 128 at rest
static constexpr uint32_t up=0x1000,right=0x2000,below=0x4000,left=0x8000,directions=0xf000;
// The speed follows the length of the vector. A full one walks as fast as the buttons do.
static bool resolve(uint32_t buttons,Axes stick){
    // Same per-axis thresholds as the game's own reading of the stick. A keyboard, a remapped
    // stick or the D-pad gives another combination and keeps the original directions.
    const uint32_t held=(stick.x>16383?right:0)|(stick.x< -16383?left:0)|
                        (stick.y>16383?up:0)|(stick.y< -16383?below:0);
    if(!held||(buttons&directions)!=held)return false;
    const double x=stick.x,y=stick.y,scale=127/std::sqrt(x*x+y*y);
    across=uint32_t(128+std::lround(x*scale));
    down=uint32_t(127-std::lround(y*scale)); // the engine measures this axis from 127
    return true;
}
static bool enabled(){return display_settings.smooth_field_animations&&efigs()&&!retro_panel::is_open();}
static uint32_t __cdecl buttons(uint32_t address){
    const uint32_t word=original[0](address);
    world_camera::on_foot=true;
    steering=enabled()&&retro_panel::attached&&retro_panel::focused(retro_panel::attached)&&
        resolve(word,retro_panel::field_stick::current(GetTickCount()));
    if(!steering)return word;
    ++aligned;
    return word&~directions;
}
static uint32_t __cdecl read_across(uint32_t address){return steering?across:original[1](address);}
static uint32_t __cdecl read_down(uint32_t address){return steering?down:original[2](address);}
static constexpr CallSite<ReadWord> sites[]={
    {0x920036,0x4ec30,buttons,&original[0]},
    {0x920058,0x4ec30,read_across,&original[1]},
    {0x9200fd,0x4ec30,read_down,&original[2]},
};
}
