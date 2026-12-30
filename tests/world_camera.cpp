#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>
namespace mem=geo::native_pose;
namespace cam=geo::engine_rate::world_camera;
namespace ter=geo::engine_rate::world_terrain;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(48*4096);
static size_t used=0;
static BYTE* place_page(uint32_t address){
    auto& p=pages[address/4096];
    if(!p){assert(used+4096<=storage.size());p=uint32_t(uintptr_t(storage.data()+used));used+=4096;}
    return reinterpret_cast<BYTE*>(uintptr_t(p))+(address&4095);
}
template<class T> static T& cell(uint32_t address){return *reinterpret_cast<T*>(place_page(address));}
static int16_t& turn(){return cell<int16_t>(cam::turn_at);}
static int16_t& tilt(){return cell<int16_t>(cam::tilt_at);}
static int16_t& offset(int i){return cell<int16_t>(cam::offset_at+2*i);}
static int32_t& walker(int i){return cell<int32_t>(cam::walker_at+4*i);}
// One segment of four by four blocks, repeated all around: flat ground at 0, a hill 1500 high in the
// block (1,1) and a forest, a second layer 319 over the ground, in the block (3,3).
static constexpr uint32_t base=0x100000,nodes=0x200000;
static void put_block(uint32_t at,const std::vector<std::array<BYTE,3>>& triangles,const std::vector<std::array<int16_t,3>>& corners){
    cell<BYTE>(at)=BYTE(triangles.size());cell<BYTE>(at+1)=BYTE(corners.size());at+=4;
    for(const auto& t:triangles){for(int i=0;i<3;++i)cell<BYTE>(at+i)=t[i];at+=16;}
    for(const auto& c:corners){for(int i=0;i<3;++i)cell<int16_t>(at+2*i)=c[i];at+=8;}
}
static void make_ground(){
    for(uint32_t p=0;p<9;++p)place_page(base+p*4096);
    cell<uint32_t>(ter::slots)=base;
    for(int part=0;part<16;++part){
        const uint32_t at=0x100+part*0x200;cell<uint32_t>(base+4+4*part)=at;
        std::vector<std::array<int16_t,3>> corners{{0,0,0},{2048,0,0},{2048,0,-2048},{0,0,-2048}};
        std::vector<std::array<BYTE,3>> triangles{{0,1,2},{0,2,3}};
        if(part==5){corners.push_back({1024,-1500,-1024});triangles={{0,1,4},{1,2,4},{2,3,4},{3,0,4}};}
        if(part==15){for(int i=0;i<4;++i)corners.push_back({corners[i][0],-319,corners[i][2]});triangles.push_back({4,5,6});triangles.push_back({4,6,7});}
        put_block(base+at,triangles,corners);
    }
    // The walker's place, (0,0), is the corner of the segment 16 of the line 12.
    uint32_t node=nodes;cell<uint32_t>(ter::segments)=node;
    for(int line=10;line<15;++line)for(int column=14;column<19;++column){
        const bool last=line==14&&column==18;
        cell<uint32_t>(node)=last?0:node+16;cell<int16_t>(node+4)=int16_t(line*32+column);cell<BYTE>(node+10)=0;node+=16;
    }
}
struct Seen {double x,y,h,pitch;};
static Seen seen{};
static void __cdecl engine_view(void*){
    const auto p=cam::eye({0,0,0},turn()*cam::unit,-tilt()*cam::unit,-offset(1),-offset(2));
    seen={p.x,p.y,p.h,-tilt()*cam::unit};
}
static void fresh(double x,double y,double h=0,int start=-112){
    cam::release();cam::zoom=1;cam::share=0;for(auto s:{&cam::reach,&cam::shown,&cam::lift,&cam::higher})s->set(0);turn()=0;tilt()=int16_t(start);
    walker(0)=int(x);walker(1)=int(y);walker(2)=int(h);
    offset(0)=0;offset(1)=-341;offset(2)=-7168;
    cell<int32_t>(cam::vehicle_at)=0;cell<int32_t>(cam::distance_at)=cam::distance=1024;
}
// A tick of the engine: the camera's move, then the view.
static void tick(cam::Axes stick,cam::Axes triggers,int rate){cam::move(stick,triggers,rate);cam::on_foot=true;cam::view(nullptr);}
static void hold(cam::Axes stick,double time,int rate,cam::Axes triggers={0,0}){for(int i=0;i<int(time*rate);++i)tick(stick,triggers,rate);}
static double above(){
    double g=0;ter::begin();
    return ter::height(walker(0)+seen.x,walker(1)+seen.y,g)?g+cam::sunk-(walker(2)+seen.h):1e9;
}
static double distance(){return std::sqrt(seen.x*seen.x+seen.y*seen.y+seen.h*seen.h);}
// How far under the centre of the picture the walker's head is.
static double head_under(){return std::atan2(cam::sunk-seen.h-cam::head,std::sqrt(seen.x*seen.x+seen.y*seen.y))-seen.pitch;}
int main(){
    mem::guest_page_table=pages;mem::guest_pages_begin_frame();
    make_ground();cam::installed=true;cam::view_original=engine_view;geo::display_settings.world_camera_stick=true;
    double h=1;ter::begin();
    assert(ter::height(100,100,h)&&std::abs(h)<1);
    assert(ter::height(3072,3072,h)&&std::abs(h+1500)<2);
    assert(ter::height(2560,3072,h)&&std::abs(h+750)<2);
    assert(ter::height(7000,7000,h)&&std::abs(h+319)<1);
    assert(!ter::height(60000,60000,h)); // not in memory
    double turned[2]{},tilted[2]{},near_by[2]{};
    for(int n=0;n<2;++n){
        const int rate=n?60:30;
        // On the plain and untouched, it is the game's own view, and the engine's numbers are left alone.
        fresh(1000,-3000);hold({0,0},2,rate);
        assert(turn()==0&&std::abs(tilt()+112)<=1&&offset(1)==-341&&offset(2)==-7168);
        assert(std::abs(distance()-std::hypot(7168.,341.))<30&&std::abs(seen.pitch-112*cam::unit)<.004);
        hold({4000,-4000},1,rate);assert(turn()==0);
        // Right turns one way, left the other, as fast at either rate; it wraps.
        hold({32767,0},1,rate);hold({0,0},.5,rate);turned[n]=turn();
        hold({-32768,0},1,rate);hold({0,0},.5,rate);assert(std::min(int(turn()),4096-turn())<=3);
        hold({32767,0},4,rate);assert(turn()>=0&&turn()<4096);
        // Less stick, less speed.
        fresh(1000,-3000);hold({16000,0},1,rate);assert(turn()>50&&turn()<turned[n]/2);
        // From overhead to looking up, always over the ground and with the walker in the picture.
        fresh(1000,-3000);hold({0,-32768},.5,rate);tilted[n]=tilt();
        for(int i=0;i<4*rate;++i){tick({0,-32768},{0,0},rate);assert(above()>30);}
        assert(tilt()<-960);
        for(int i=0;i<5*rate;++i){tick({0,32767},{0,0},rate);assert(above()>30&&head_under()<.085);}
        assert(tilt()>60);const int up=tilt();hold({0,0},2,rate);assert(std::abs(tilt()-up)<=2);
        // The triggers: left nearer, right farther, each up to its limit.
        fresh(1000,-3000);hold({0,0},1,rate);const double before=distance();
        hold({0,0},.5,rate,{255,0});near_by[n]=cam::zoom;assert(distance()<before);
        hold({0,0},4,rate,{255,0});assert(cam::zoom==cam::closest&&distance()<1500&&head_under()<.085);
        hold({0,0},6,rate,{0,255});assert(cam::zoom==cam::farthest&&distance()>before*1.4&&tilt()<-220);
        // A hill between the walker and the camera: around it and past it without touching it or jumping.
        for(int pass=0;pass<3;++pass){
            fresh(pass==1?3072:2700,pass==1?1700:1000,0,pass==2?-30:-112);hold({0,0},2,rate);
            Seen last=seen;double pace=0,worst=0;
            for(int i=0;i<12*rate;++i){
                if(pass==1)walker(0)=int(3072+600*std::sin(i*2./rate));
                tick(pass==0?cam::Axes{20000,0}:pass==2?cam::Axes{26000,i%(4*rate)<2*rate?9000:-9000}:cam::Axes{0,0},{0,0},rate);
                assert(above()>30);
                const double now=std::hypot(std::hypot(seen.x,seen.y),seen.h),was=std::hypot(std::hypot(last.x,last.y),last.h);
                worst=std::max(worst,std::abs((now-was)-pace)/was*rate/60);pace=now-was;last=seen;
            }
            assert(worst<.09); // no jerks in the distance
        }
        // Standing still behind a hill, it comes to rest.
        fresh(3072,1700);hold({0,0},4,rate);const Seen still=seen;hold({0,0},1,rate);
        assert(std::abs(seen.x-still.x)<8&&std::abs(seen.y-still.y)<8&&std::abs(seen.h-still.h)<8);
        // In a forest the tree tops cover the walker from everywhere: they do not press the camera down on them.
        fresh(7168,7168);hold({0,0},4,rate);assert(distance()>6500&&above()>30);
        // The game moved the tilt itself: it is the game's again.
        fresh(1000,-3000);hold({0,20000},1,rate);hold({0,0},.6,rate);tilt()=-300;hold({0,0},2,rate);assert(std::abs(tilt()+300)<=2);
        // So it is while the near and far views change over.
        cell<int32_t>(cam::distance_at)=640;tilt()=-128;cam::move({0,32767},{0,0},rate);assert(tilt()==-128&&!cam::holding);
        // Something else has the walker: it returns to the game's view.
        fresh(1000,-3000);hold({0,0},1,rate);hold({0,0},3,rate,{255,0});
        for(int i=0;i<2*rate;++i){cam::on_foot=false;cam::view(nullptr);}
        assert(cam::share==0&&std::abs(distance()-std::hypot(7168.,341.))<5);
        // Vehicles keep their own camera.
        fresh(1000,-3000);cell<int32_t>(cam::vehicle_at)=50;hold({32767,32767},1,rate,{255,0});
        assert(turn()==0&&tilt()==-112&&std::abs(distance()-std::hypot(7168.,341.))<5);
    }
    assert(std::abs(turned[0]-turned[1])<=40&&std::abs(turned[0]-cam::turn_speed)<=40&&std::abs(tilted[0]-tilted[1])<=20);
    assert(std::abs(near_by[0]-near_by[1])<.02);
    // Off, or without the engine's walking code, nothing moves.
    fresh(1000,-3000);cam::on_foot=true;cam::step(60);assert(!cam::on_foot&&turn()==0);
    geo::display_settings.world_camera_stick=false;assert(!cam::enabled());
    cam::on_foot=true;cam::view(nullptr);assert(std::abs(distance()-std::hypot(7168.,341.))<5&&offset(2)==-7168);
    geo::display_settings.world_camera_stick=true;assert(cam::enabled());
    geo::retro_panel::open=true;assert(!cam::enabled());geo::retro_panel::open=false;
    engine_layout=&engine_layouts[1];assert(!cam::enabled());engine_layout=&engine_layouts[0];
    puts("World map camera: speeds, zoom, over the ground, around hills, forests, vehicles");
}
