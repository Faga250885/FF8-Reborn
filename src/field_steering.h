#pragma once
// Included in engine_rate. Only the fallback eight-way branch reaches this
// final read. The native analog branch, speed choice, room rotation, collision
// probes, facing locks and all writes remain in the original engine.
namespace field_steering {
using Axes=retro_panel::field_stick::Axes;
using ReadByte=uint8_t(__cdecl*)(uint32_t);
static ReadByte original=nullptr;
static bool installed=false;
static unsigned reads=0,aligned=0,intermediate=0;
// A remapped stick may leave no direction bits in the shared button
// word at pose time. A validated movement request lasts only its own tick.
static uint32_t input_actor=0,input_tick=0;
static uint8_t input_heading=0;
static bool requested(uint32_t actor,uint32_t tick){return input_actor==actor&&input_tick==tick;}
static void reset(){input_actor=0;}
static bool angle(Axes stick,uint8_t native,uint8_t& out){
    // Match the per-axis thresholds of the game's XInput digital poll.
    // No movement is created when the game itself sees a neutral stick.
    const int x=(stick.x>16383)-(stick.x< -16383);
    const int y=(stick.y>16383)-(stick.y< -16383);
    if(!x&&!y)return false;
    const int sector=y>0?-32*x:y<0?128+32*x:-64*x;
    if(uint8_t(sector)!=native)return false; // keyboard, remap or conflicting input
    constexpr double scale=128./3.14159265358979323846;
    out=uint8_t(std::lround(std::atan2(-double(stick.x),double(stick.y))*scale));
    return true;
}
static uint8_t resolve(uint32_t address,uint8_t native,Axes stick){
    if(!field_motion::animations_enabled())return native;
    ++reads;
    uint8_t result;
    if(!angle(stick,native,result))return native;
    uint32_t list=0;
    uint16_t player;
    uint8_t lock,fixed_facing;
    using field_motion::read;
    if(!read(player_index,player)||player>=entity_count(list)||
       address!=list+uint32_t(player)*field_motion::stride+0x23f||
       !read(field_motion::locked,lock)||lock||!read(address+1,fixed_facing)||fixed_facing||
       !field_dialogue::no_open_windows())return native;
    input_heading=result;
    input_actor=read(field_frames,input_tick)?address-0x23f:0;
    ++aligned;
    if(result!=native)++intermediate;
    return result;
}
static uint8_t __cdecl heading(uint32_t address){
    const auto native=original(address);
    if(!display_settings.smooth_field_animations||!active()||stage!=3||
       !retro_panel::attached||!retro_panel::focused(retro_panel::attached))return native;
    return resolve(address,native,retro_panel::field_stick::current(GetTickCount()));
}
static constexpr CallSite<ReadByte> site={0x291d82,0x4ec70,heading,&original};
} // namespace field_steering
