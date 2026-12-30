#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>
namespace mem=geo::native_pose;
namespace cam=geo::engine_rate::world_camera;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(16*4096);
static size_t used=0;
template<class T> static T& cell(uint32_t address){
    auto& p=pages[address/4096];
    if(!p){assert(used+4096<=storage.size());p=uint32_t(uintptr_t(storage.data()+used));used+=4096;}
    return *reinterpret_cast<T*>(p+(address&4095));
}
static int16_t& turn(){return cell<int16_t>(cam::turn_at);}
static int16_t& tilt(){return cell<int16_t>(cam::tilt_at);}
static int32_t& covered(){return cell<int32_t>(cam::covered_at);}
static void fresh(int start=-112){
    cam::release();turn()=100;tilt()=int16_t(start);covered()=0;
    cell<int32_t>(cam::vehicle_at)=0;cell<int32_t>(cam::distance_at)=cam::distance=1024;
}
static void hold(int x,int y,double seconds,int rate){for(int i=0;i<int(seconds*rate);++i)cam::move({x,y},rate);}
int main(){
    mem::guest_page_table=pages;mem::guest_pages_begin_frame();
    int turned[2]{},tilted[2]{};
    for(int n=0;n<2;++n){
        const int rate=n?60:30;
        // At rest, or inside the rest zone, nothing is written.
        fresh();hold(0,0,1,rate);hold(5000,-5000,1,rate);assert(turn()==100&&tilt()==-112&&!cam::holding);
        // Right turns one way, left the other, and a second turns as far at either rate.
        hold(32767,0,1,rate);turned[n]=turn()-100;assert(tilt()==-112&&!cam::holding);
        hold(-32768,0,1,rate);assert(std::abs(turn()-100)<=1);
        // A full turn wraps.
        hold(32767,0,4,rate);assert(turn()>=0&&turn()<4096);
        // Less stick, less speed.
        fresh();hold(16000,0,1,rate);assert(turn()>100&&turn()-100<turned[n]/2);
        // Up towards the horizon, down towards overhead, each up to its limit.
        fresh();hold(0,-32768,.5,rate);tilted[n]=tilt();hold(0,-32768,5,rate);assert(tilt()==int(cam::lowest));
        hold(0,32767,5,rate);assert(tilt()==int(cam::highest));
        hold(0,0,1,rate);assert(tilt()==int(cam::highest)); // it stays there
        // A hill lifts the camera at once; it comes back a while after it is out of the way.
        covered()=1;hold(0,0,1,rate);const int lifted=tilt();assert(lifted<-200&&lifted>=-512);
        covered()=0;hold(0,0,.5,rate);assert(tilt()==lifted);
        hold(0,0,4,rate);assert(tilt()==int(cam::highest));
        covered()=1;hold(0,32767,5,rate);assert(tilt()==-512);
        // Looking from above already, a hill changes nothing.
        fresh();hold(0,-32768,3,rate);covered()=1;hold(0,0,1,rate);assert(tilt()==int(cam::lowest));
        // The game moved the tilt itself: it is the game's again.
        fresh();hold(0,32767,1,rate);tilt()=-300;hold(0,0,1,rate);assert(tilt()==-300&&!cam::holding);
        // So it is while the near and far views change over.
        fresh();hold(0,32767,1,rate);cell<int32_t>(cam::distance_at)=1000;tilt()=-128;cam::move({0,32767},rate);assert(tilt()==-128&&!cam::holding);
        // Vehicles keep their own camera.
        fresh();cell<int32_t>(cam::vehicle_at)=50;hold(32767,32767,1,rate);assert(turn()==100&&tilt()==-112);
    }
    assert(std::abs(turned[0]-turned[1])<=2&&std::abs(turned[0]-int(cam::turn_speed))<=2&&std::abs(tilted[0]-tilted[1])<=2);
    // Off, or without the engine's walking code, nothing moves.
    fresh();cam::on_foot=true;cam::step(60);assert(!cam::on_foot&&turn()==100);
    assert(!cam::enabled());geo::display_settings.world_camera_stick=true;assert(cam::enabled());
    geo::retro_panel::open=true;assert(!cam::enabled());geo::retro_panel::open=false;
    engine_layout=&engine_layouts[1];assert(!cam::enabled());engine_layout=&engine_layouts[0];
    puts("World map camera: same speed at 30 and 60, limits, hills and vehicles");
}
