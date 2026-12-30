#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>
namespace walk=geo::engine_rate::world_steering;
namespace panel=geo::retro_panel;
static uint32_t word=0,stick_x=UINT32_MAX,stick_y=UINT32_MAX;
static uint32_t __cdecl read_word(uint32_t){return word;}
static uint32_t __cdecl read_x(uint32_t){return stick_x;}
static uint32_t __cdecl read_y(uint32_t){return stick_y;}
static uint32_t pressed(int x,int y){
    return (x>16383?walk::right:0)|(x<-16383?walk::left:0)|(y>16383?walk::up:0)|(y<-16383?walk::below:0);
}
int main(){
    unsigned between=0;
    for(int size:{24000,32767})for(int i=0;i<720;++i){
        const double angle=i*3.14159265358979323846/360;
        const int x=int(std::lround(size*std::sin(angle))),y=int(std::lround(size*std::cos(angle)));
        const uint32_t held=pressed(x,y);
        assert(held&&walk::resolve(held|0x0c40,{x,y}));
        // The engine keeps across-128 and 127-down.
        const int right=int(walk::across)-128,forward=127-int(walk::down);
        const double got=std::atan2(double(right),double(forward)),want=std::atan2(double(x),double(y));
        assert(std::abs(std::remainder(got-want,2*3.14159265358979323846))<.0085); // half a degree
        const double length=std::sqrt(double(right*right+forward*forward));
        assert(length>126&&length<128);            // the buttons' own speed
        assert(std::abs(right)>=45||std::abs(forward)>=45); // past the engine's rest zone
        assert(walk::across<=255&&walk::down<=255);
        between+=i%90!=0;
        // Another source of directions keeps the original eight.
        assert(!walk::resolve(held^walk::up,{x,y})||pressed(x,y)==(held^walk::up));
        assert(!walk::resolve(0,{x,y}));
    }
    assert(between);
    assert(!walk::resolve(0,{0,0})&&!walk::resolve(walk::up,{0,0})&&!walk::resolve(walk::up,{0,16383}));
    // The hooks: off, everything is the game's own answer.
    walk::original[0]=read_word;walk::original[1]=read_x;walk::original[2]=read_y;
    word=walk::up|0x40;
    assert(!geo::display_settings.smooth_field_animations);
    assert(walk::buttons(0x203fde8)==word&&walk::read_across(0)==UINT32_MAX&&walk::read_down(0)==UINT32_MAX);
    // On, only the directions are hidden, and only for this decision.
    geo::display_settings.smooth_field_animations=true;
    walk::steering=true;walk::across=200;walk::down=30;
    assert(walk::read_across(0)==200&&walk::read_down(0)==30);
    assert(walk::buttons(0x203fde8)==word&&!walk::steering&&walk::read_across(0)==UINT32_MAX); // no fresh stick
    assert(walk::enabled());
    panel::open=true;assert(!walk::enabled());panel::open=false;
    engine_layout=&engine_layouts[1];assert(!walk::enabled());engine_layout=&engine_layouts[0];
    puts("World map steering: 360 degrees at the buttons' speed, original directions otherwise");
}
