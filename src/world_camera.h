#pragma once
// Included in engine_rate. On foot, the right stick moves the world map's camera and the triggers
// bring it nearer or farther. The engine keeps a turn, a tilt and an offset (how far back and how
// high the eye is from the walker). Turn and tilt are moved before its update, so the view and the
// direction the left stick walks in agree; the offset is lent only while the view is built.
//
// The camera has a body: it never goes into the ground. Over a slope it first looks from a little
// higher, as the game does; behind a real wall it moves in front of it. It feels for them to each side
// and ahead of its own turn, to be on its way before touching them. Every change is sprung: quick when
// something is in the way and slow when going back, so uneven ground does not shake it. Looking up, it
// comes down to the floor and close to the walker, who stays in the picture.
namespace world_camera {
using Axes=retro_panel::field_stick::Axes;
static constexpr uint32_t turn_at=0x203ed02,tilt_at=0x203ed00,distance_at=0x204007c,vehicle_at=0x20409e0;
static constexpr uint32_t walker_at=0x203ee80,offset_at=0x203ecf8;
static constexpr double unit=2*3.14159265358979323846/4096;
static constexpr double rest=.2,turn_speed=1350,tilt_speed=700;  // engine units a second; 4096 are a full turn
static constexpr double lowest=-985,highest=112;    // straight down, but for a hair, and up while the walker is in the picture
static constexpr double nearest=1250,closest=.175,farthest=1.6;   // the shortest distance; the zoom, of the game's own
static constexpr double level=.02,over=.24;          // the lowest line of sight tried; how much higher a slope makes it look from
static constexpr double shoulder=150,clearance=80,body=130;     // over the walker's feet; over the ground; radius
static constexpr double head=205,waist=110,frame=.066;  // up the walker's body, and how far under the centre the head may be
// The engine draws the world this much lower than its coordinates, walker and ground alike (measured on screen).
static constexpr double sunk=235;
static bool installed=false;
static bool on_foot=false;      // set by the engine's own walking code, on every tick it runs
static bool holding=false;      // the tilt is the player's
static double turn_pace=0,tilt_pace=0,zoom_pace=0;  // what the stick and the triggers do, eased
static double turn_left=0,tilt=0,zoom=1;
// Distance, rise over the ground and extra height of the look, sprung; and how much of them is used
// (0: the game's own).
struct Spring {
    double value=0,pace=0;
    void set(double at){value=at;pace=0;}
    // Critically damped: it arrives without going past.
    void follow(double goal,double time,double step){
        const double w=2/time,x=w*step,decay=1/(1+x+.48*x*x+.235*x*x*x),gap=value-goal,part=(pace+w*gap)*step;
        pace=(pace-w*part)*decay;value=goal+(gap+part)*decay;
    }
};
static Spring reach,shown,lift,higher;
static double share=0,written=0;
static double seconds=1./60;
static int32_t distance=0;
static double ease(double value,double goal,double time){return goal+(value-goal)*std::exp(-seconds/time);}
// From rest to the edge, slow at first: fine aiming near the centre and full speed at the end.
static double response(double x,double y,double& along_x,double& along_y){
    const double size=std::sqrt(x*x+y*y),length=std::min(1.,size/32767.);
    if(length<=rest){along_x=along_y=0;return 0;}
    const double pushed=(length-rest)/(1-rest),speed=pushed*(.35+.65*pushed);
    along_x=x/size*speed;along_y=y/size*speed;
    return speed;
}
static bool enabled(){return installed&&display_settings.world_camera_stick&&efigs()&&!retro_panel::is_open();}
static void release(){holding=false;turn_left=turn_pace=tilt_pace=zoom_pace=0;}
static void move(Axes stick,Axes triggers,double ticks_a_second){
    seconds=1/ticks_a_second;
    int32_t vehicle=0,now_distance=0;int16_t value=0;
    if(!native_pose::fetch(vehicle_at,&vehicle,4)||vehicle<0||vehicle>8||!native_pose::fetch(distance_at,&now_distance,4)||
       !native_pose::fetch(tilt_at,&value,2)){release();return;}
    double x=0,y=0;
    response(stick.x,stick.y,x,y);
    // A short run-up and a short stop, as if the camera had weight.
    turn_pace=ease(turn_pace,x,.07);tilt_pace=ease(tilt_pace,y,.07);
    if(!x&&std::abs(turn_pace)<.004)turn_pace=0;
    if(!y&&std::abs(tilt_pace)<.004)tilt_pace=0;
    if(turn_pace){
        turn_left+=turn_pace*turn_speed*seconds;
        const int whole=int(turn_left);turn_left-=whole;
        int16_t turn=0;
        if(whole&&native_pose::fetch(turn_at,&turn,2))
            if(auto to=(int16_t*)native_pose::writable_guest(turn_at,2))*to=int16_t((turn+whole)&4095);
    }else turn_left=0;
    const auto pull=[](int trigger){return std::max(0,trigger-30)/225.;};
    zoom_pace=ease(zoom_pace,pull(triggers.y)-pull(triggers.x),.08);
    if(std::abs(zoom_pace)>.004)zoom=std::clamp(zoom*std::exp(zoom_pace*1.3*seconds),closest,farthest);
    // The button that changes between the near and the far view moves the tilt too: that one is the game's.
    const bool changing=now_distance!=distance;distance=now_distance;
    if(changing){holding=false;tilt_pace=0;return;}
    // So is a tilt that is no longer the one left here (a battle, a vehicle).
    if(!holding||std::abs(value-written)>40){tilt=written=value;holding=true;higher.set(0);}
    // The lens is long: near level, where the horizon fills the picture, the same turn looks faster.
    const double calm=1-.74*std::clamp((tilt+320)/260,0.,1.);
    // Going farther than the game does, it rises too: from low down there is nothing more to see (under_horizon).
    if(zoom_pace>.004&&zoom>1&&!y){
        const double risen=-112-128*std::min(1.,(zoom-1)/.5);
        if(tilt>risen)tilt=ease(tilt,risen,.25);
    }
    tilt=std::clamp(tilt+tilt_pace*tilt_speed*calm*seconds,std::min(lowest,tilt),std::max(highest,tilt));
}
static void step(double ticks_a_second){
    const bool walking=on_foot;on_foot=false;
    if(!enabled()){release();return;}
    if(!walking){turn_left=turn_pace=tilt_pace=zoom_pace=0;return;}
    // A message, a menu or another window: the camera waits where it is.
    const bool here=retro_panel::attached&&retro_panel::focused(retro_panel::attached);
    const DWORD now=GetTickCount();
    using namespace retro_panel::field_stick;
    move(here?current_right(now):Axes{},here?current_triggers(now):Axes{},ticks_a_second);
}
// ---- where the eye goes ----
struct Point {double x,y,h;};   // the walker's axes; h grows downwards
static Point toward(const Point& a,const Point& b,double t){return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.h+(b.h-a.h)*t};}
// The ground under the camera's body: the highest within its radius.
static double ground(double x,double y,double radius,double otherwise){
    double best=otherwise,h=0;bool found=false;
    for(int i=0;i<(radius?9:1);++i){
        const double angle=i*3.14159265358979323846/4,r=i?radius:0;
        if(world_terrain::height(x+r*std::cos(angle),y+r*std::sin(angle),h)&&(!found||h<best)){best=h;found=true;}
    }
    return best;
}
// From behind the walker's waist, at a turn and a tilt; full is the distance the game or the zoom asks for.
static Point eye(const Point& walker,double turn,double pitch,double rise,double full){
    const double s=std::sin(turn),c=std::cos(turn),sp=std::sin(pitch),cp=std::cos(pitch);
    // The engine's offset is along the view (back) and across it (up), with its z against y.
    return {walker.x-full*cp*s+rise*sp*s,walker.y+full*cp*c-rise*sp*c,walker.h-full*sp-rise*cp};
}
// How far the eye can be along that line before the ground is in the way; walker is the waist.
static double clear_distance(const Point& walker,double turn,double pitch,double slope,double full){
    const Point from{walker.x,walker.y,walker.h-shoulder+waist},to=eye(walker,turn,pitch,slope*full,full);
    const auto blocked=[&](double t){
        const Point p=toward(from,to,t);
        double h=0;
        return world_terrain::height(p.x,p.y,h)&&p.h>h+sunk-clearance*std::min(1.,t*full/700);
    };
    const int steps=std::clamp(int(full/260),8,40);
    // Inside a forest the tree tops cover the walker from everywhere: they only count once the line is out of them.
    bool covered=blocked(0);
    for(int i=1;i<=steps;++i){
        if(!blocked(double(i)/steps)){covered=false;continue;}
        if(covered)continue;
        double low=double(i-1)/steps,high=double(i)/steps;
        for(int n=0;n<6;++n){const double mid=(low+high)/2;(blocked(mid)?high:low)=mid;}
        return low*full;
    }
    return full;
}
// The distance looking up: from the whole of it, a little under level, to the nearest at the end.
static double looking_up(double pitch,double full){
    const double from=.13,to=-highest*unit,part=std::clamp((from-pitch)/(from-to),0.,1.),smooth=part*part*(3-2*part);
    return full<=nearest?full:full*std::pow(nearest/full,smooth);
}
// With the horizon in the picture, from high up there is nothing beyond the last piece of the map
// the engine draws: a black strip under the clouds. The eye stays below that height, unless it looks down.
// The game's own distance is always allowed.
static double under_horizon(double pitch,double slope,double altitude,double back,double full){
    const double hidden=std::clamp((pitch-.25)/.1,0.,1.);
    if(hidden>=1||full<=back)return full;
    const double room=std::max(1400-altitude,600.),steep=std::max(std::sin(pitch)+slope,.02);
    return std::min(full,std::max(back,room/steep/(1-hidden)));
}
// Returns the tilt the view is to be built with, and the offset in the engine's terms.
static double place(const Point& feet,double turn,double pitch,double rise,double back,double& new_rise,double& new_back){
    const Point walker{feet.x,feet.y,feet.h+sunk-waist};
    const double slope=(rise+sunk-waist)/back,asked=looking_up(pitch,under_horizon(pitch,slope,-feet.h,back,back*zoom));
    // What the player asks for changes calmly; what the ground asks for, further down, does not wait.
    if(reach.value<=0)reach.set(shown.value>0?shown.value:asked);
    reach.follow(asked,.4,seconds);
    const double full=reach.value,close=std::min(nearest,full);
    // Where the view is, to each side of it, and where the stick is taking it.
    struct Feel {double turn,weight;} feel[]={{0,1},{-.1,.6},{.1,.6},{-.22,.3},{.22,.3},
        {turn_pace*turn_speed*unit*.12,.9},{turn_pace*turn_speed*unit*.25,.6}};
    double extra=0,free=full;
    for(const auto& f:feel){
        // The least extra height from which the walker is seen whole, or the most there is.
        const double base=std::max(pitch,level);
        double low=0,high=over;
        if(clear_distance(walker,turn+f.turn,base,slope,full)>=full)high=0;
        else for(int n=0;n<5;++n){
            const double mid=(low+high)/2;
            (clear_distance(walker,turn+f.turn,base+mid,slope,full)>=full?high:low)=mid;
        }
        // So close to a hill that even the shortest distance does not fit: from as high as it takes.
        if(high>=over&&clear_distance(walker,turn+f.turn,base+over,slope,close)<close){
            low=over;high=1.45-base;
            for(int n=0;n<6;++n){
                const double mid=(low+high)/2;
                (clear_distance(walker,turn+f.turn,base+mid,slope,close)>=close?high:low)=mid;
            }
        }
        extra=std::max(extra,high*f.weight);
    }
    higher.follow(extra,extra>higher.value?.3:.9,seconds);
    const double look=pitch+higher.value;
    for(const auto& f:feel){
        const double beside=clear_distance(walker,turn+f.turn,std::max(look,level),slope,full);
        free=std::min(free,full-(full-beside)*f.weight);
    }
    const double goal=std::max(close,free);
    if(shown.value<=0)shown.set(goal);
    // The more of the way is taken, the sooner it moves out of it.
    const double taken=std::clamp((shown.value-goal)/shown.value,0.,.5);
    shown.follow(goal,goal<shown.value?.24-.16*taken:.8,seconds);
    // At that distance, high enough over the ground for the body to fit.
    const Point at=eye(walker,turn,look,slope*shown.value,shown.value);
    const double needed=std::max(0.,at.h-(ground(at.x,at.y,std::max(body,shown.value*.06),feet.h)+sunk-clearance));
    lift.follow(needed,needed>lift.value?.12:.4,seconds);
    // Whatever the springs say, never under it.
    const double least=at.h-(ground(at.x,at.y,0,feet.h)+sunk-45);
    if(lift.value<least){lift.pace=std::max(lift.pace,0.);lift.value=least;}
    // Back to the engine's terms: along the view and across it.
    // The same place, looked from at the angle that keeps the walker's head in the picture.
    const double dx=at.x-walker.x,dy=at.y-walker.y,dh=at.h-lift.value-feet.h,flat=std::sqrt(dx*dx+dy*dy);
    const double seen=std::min(1.55,std::max(look,std::atan2(sunk-dh-head,std::max(flat,1.))-frame));
    new_back=flat*std::cos(seen)-dh*std::sin(seen);new_rise=-flat*std::sin(seen)-dh*std::cos(seen);
    return seen;
}
static void (__cdecl *view_original)(void*)=nullptr;
// The engine builds the view here, after its own update of the turn, the tilt and the walker.
static void __cdecl view(void* cpu){
    int16_t offset[3]{},turn=0;int32_t walker[3]{},vehicle=0;
    const bool active=enabled()&&native_pose::fetch(vehicle_at,&vehicle,4)&&vehicle>=0&&vehicle<=8&&
        native_pose::fetch(offset_at,offset,6)&&native_pose::fetch(turn_at,&turn,2)&&native_pose::fetch(walker_at,walker,12)&&offset[2]<-500;
    if(!active){reach.set(0);shown.set(0);lift.set(0);higher.set(0);share=0;view_original(cpu);return;}
    if(on_foot)retro_panel::field_stick::triggers_lent=GetTickCount()|1;
    int16_t now_tilt=0;native_pose::fetch(tilt_at,&now_tilt,2);
    const bool own=on_foot&&holding;
    const bool first=share<=0;
    // Something else has the walker (a message, a scene): the camera returns to the game, and comes back after it.
    share=on_foot?ease(share,1,.12):ease(share,0,.12);
    if(first&&on_foot)shown.set(-offset[2]);
    if(share<.002&&!on_foot){reach.set(0);shown.set(0);lift.set(0);higher.set(0);share=0;view_original(cpu);return;}
    world_terrain::begin();
    double rise=0,back=0;
    const double look=place({double(walker[0]),double(walker[1]),double(walker[2])},turn*unit,-(own?tilt:double(now_tilt))*unit,-offset[1],-offset[2],rise,back);
    if(own){
        written=std::lround(-look/unit);
        if(auto at=(int16_t*)native_pose::writable_guest(tilt_at,2))*at=int16_t(written);
    }
    const int16_t lent[2]={int16_t(std::lround(offset[1]+(-rise-offset[1])*share)),int16_t(std::lround(offset[2]+(-back-offset[2])*share))};
    auto to=(int16_t*)native_pose::writable_guest(offset_at+2,4);
    if(!to){view_original(cpu);return;}
    memcpy(to,lent,4);
    view_original(cpu);
    if(!memcmp(to,lent,4))memcpy(to,offset+1,4);
}
static constexpr Site site={0x8bd08c,0x90cc70,view,&view_original};
}
