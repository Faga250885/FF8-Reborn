#pragma once
// Included in engine_rate. On foot, the right stick moves the world map's camera. The engine keeps
// the camera as a turn and a tilt that it reads on every update, both to build the view and to work
// out where the left stick points: they are moved here before that update, so everything in the tick
// agrees on them. The buttons that turn the camera keep working, and a vehicle keeps its own camera.
namespace world_camera {
using Axes=retro_panel::field_stick::Axes;
static constexpr uint32_t turn_at=0x203ed02,tilt_at=0x203ed00,distance_at=0x204007c,vehicle_at=0x20409e0;
// The engine sets this while it draws the terrain, when a piece nearer than the walker covers them.
static constexpr uint32_t covered_at=0x203fdc4;
static constexpr double rest=.24,turn_speed=1250,tilt_speed=520; // engine units a second; 4096 are a full turn
// From almost overhead to just short of level, where the ground starts to hide the walker.
static constexpr double lowest=-620,highest=-40;
static constexpr double lean=180,recover=120;   // the engine's own speeds, up and away from a hill and back
static bool on_foot=false;      // set by the engine's own walking code, on every tick it runs
static bool holding=false;      // the tilt is the player's
static double turn_left=0;
static double wanted=0,tilt=0,ceiling=highest,wait=0; // chosen, shown, and the most a hill allows
static int32_t distance=0;
// From rest to the edge, slow at first: fine aiming near the centre and full speed at the end.
static double response(double x,double y,double& along_x,double& along_y){
    const double length=std::min(1.,std::sqrt(x*x+y*y)/32767.);
    if(length<=rest){along_x=along_y=0;return 0;}
    const double pushed=(length-rest)/(1-rest),speed=pushed*(.35+.65*pushed),size=std::sqrt(x*x+y*y);
    along_x=x/size*speed;along_y=y/size*speed;
    return speed;
}
static bool enabled(){return display_settings.world_camera_stick&&efigs()&&!retro_panel::is_open();}
static void release(){holding=false;turn_left=0;ceiling=highest;wait=0;}
static void move(Axes stick,double ticks_a_second){
    int32_t vehicle=0,now_distance=0,covered=0;int16_t value=0;
    if(!native_pose::fetch(vehicle_at,&vehicle,4)||vehicle<0||vehicle>8||!native_pose::fetch(distance_at,&now_distance,4)||
       !native_pose::fetch(covered_at,&covered,4)||!native_pose::fetch(tilt_at,&value,2)){release();return;}
    double x=0,y=0;
    response(stick.x,stick.y,x,y);
    if(x){
        turn_left+=x*turn_speed/ticks_a_second;
        const int whole=int(turn_left);turn_left-=whole;
        int16_t turn=0;
        if(whole&&native_pose::fetch(turn_at,&turn,2))
            if(auto to=(int16_t*)native_pose::writable_guest(turn_at,2))*to=int16_t((turn+whole)&4095);
    }else turn_left=0;
    // The button that brings the camera near or far away moves the tilt too: that one is the game's.
    const bool changing=now_distance!=distance;distance=now_distance;
    if(changing){release();return;}
    // So is a tilt that is no longer the one left here (a battle, a message, a vehicle).
    if(holding&&std::abs(value-tilt)>24)release();
    if(!holding){
        if(!y)return;
        wanted=tilt=value;holding=true;
    }
    const double tick=1/ticks_a_second;
    if(covered&&tilt>-512){tilt=std::max(-512.,tilt-lean*tick);ceiling=tilt;wait=1;}
    else if(ceiling<highest&&(wait-=tick)<=0)ceiling=std::min(highest,ceiling+recover*tick);
    // Pushing against the ground does not pile up.
    wanted=std::clamp(wanted+y*tilt_speed*tick,lowest,y>0?std::max(lowest,std::min(highest,ceiling+30)):std::max(highest,wanted));
    const double goal=std::min(wanted,ceiling);
    // Down to the goal at once; back up no faster than the stick or the engine would.
    tilt=goal<tilt?goal:std::min(goal,tilt+std::max(recover,y*tilt_speed)*tick);
    if(auto to=(int16_t*)native_pose::writable_guest(tilt_at,2))*to=int16_t(std::lround(tilt));
}
static void step(double ticks_a_second){
    const bool walking=on_foot;on_foot=false;
    if(!enabled()){release();return;}
    // A message, a menu or another window: the camera waits where it is.
    if(!walking||!retro_panel::attached||!retro_panel::focused(retro_panel::attached)){turn_left=0;return;}
    move(retro_panel::field_stick::current_right(GetTickCount()),ticks_a_second);
}
}
