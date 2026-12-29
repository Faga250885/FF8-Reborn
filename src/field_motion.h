#pragma once
// Included inside engine_rate. Only the normal-speed EFIGS 60 Hz field
// path supports locomotion sampling and direction changes.
namespace field_motion {
static constexpr uint32_t buttons=0x1ce48b0,locked=0x1ce4775;
static constexpr uint32_t stride=0x264,script=0x178;
static constexpr uint16_t directions=0xf000;
template<class T> static bool read(uint32_t address,T& value){
    return native_pose::fetch(address,&value,sizeof(value));
}
static bool animations_enabled(){
    // A fixed diagnostic stage bypasses the normal 3x limiter handoff.
    return display_settings.smooth_field_animations&&!fixed&&active()&&stage==3&&efigs()&&!retro_panel::is_open();
}
// EFIGS 28E6D0..28E74F initializes the player's three clip selectors,
// normally 0, 1 and 2. Some fields or characters use different IDs.
enum class Clip : uint8_t { unknown, idle, walk, run, other };
static Clip classify(uint32_t actor,const BYTE* header){
    if(!efigs()||!actor||actor>UINT32_MAX-0x251||!header)return Clip::unknown;
    // 28F14C compares the 16-bit current clip ID with the requested byte.
    // 885205..885217 stores that ID at model+0x7E.
    uint16_t id;
    memcpy(&id,header+0x7e,sizeof(id));
    BYTE ids[3];
    if(id>255||!read(actor+0x24f,ids)||
       ids[0]==ids[1]||ids[0]==ids[2]||ids[1]==ids[2])return Clip::unknown;
    // Both neutral input and a rejected move request idle (2916AD,
    // 291F34). A successful move selects walk (292214) or run (292168).
    if(id==ids[0])return Clip::idle;
    if(id==ids[1])return Clip::walk;
    if(id==ids[2])return Clip::run;
    return Clip::other;
}
}
