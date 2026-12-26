#include <cassert>
#include <initializer_list>
#include "../src/native_pace_guard.h"

using Event=NativePaceGuard::Event;
using State=NativePaceGuard::State;

// Feed ticks of one interval until an event or the time limit.
static Event run(NativePaceGuard& guard,double& time,int mode,double interval,double seconds,bool active,bool eligible=true){
    const double end=time+seconds;
    while(time<end){
        time+=interval;
        const auto event=guard.observe(mode,interval,time,active,eligible);
        if(event!=Event::none)return event;
    }
    return Event::none;
}

int main(){
    {
        // Late ticks on the world map, then the change to a battle (mode 3003) before the window ends:
        // the guard must not act during the change.
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,2,1./15.,1.7,true)==Event::none);
        assert(run(guard,time,3003,1./15.,5,true)==Event::none&&guard.state==State::watching);
    }
    // Punctual 30 Hz fields never trigger the guard.
    {
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,1,1./30.,20,true)==Event::none);
        assert(guard.state==State::watching);
        // Normal jitter and occasional loading hitches are not a slowdown.
        for(int i=0;i<600;++i){
            time+=i%20?1./30.+.003:.09;
            assert(guard.observe(1,i%20?1./30.+.003:.09,time,true,true)==Event::none);
        }
    }
    // The reported case: every field tick doubles while the mod works, and
    // the engine is punctual with the original presentation.
    {
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,1,1./15.,5,true)==Event::probe);
        assert(guard.state==State::probing);
        assert(run(guard,time,1,1./30.,5,false)==Event::suspend);
        assert(guard.state==State::suspended&&guard.trips==1);
        // Suspended for this scene kind until the user chooses again.
        assert(run(guard,time,1,1./30.,60,false)==Event::none);
        guard.restart(time);
        assert(guard.state==State::watching);
        assert(run(guard,time,1,1./15.,5,true)==Event::probe);
    }
    // A field slowed to about 4.5 Hz is recognized within a few seconds.
    {
        NativePaceGuard guard;double time=1;
        const double start=time;
        assert(run(guard,time,1,1./4.5,10,true)==Event::probe);
        assert(time-start<4.);
    }
    // Battles run at 15 Hz natively. Only 7.5 Hz is late.
    {
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,3,1./15.,20,true)==Event::none);
        assert(run(guard,time,3,2./15.,5,true)==Event::probe);
    }
    // A scene that is slow on its own resumes the selected settings and
    // waits progressively longer before probing again.
    {
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,1,1./15.,5,true)==Event::probe);
        assert(run(guard,time,1,1./15.,5,false)==Event::resume);
        assert(guard.state==State::watching);
        const double resumed=time;
        assert(run(guard,time,1,1./15.,29,true)==Event::none);
        assert(run(guard,time,1,1./15.,5,true)==Event::probe);
        assert(time-resumed>=30);
        assert(run(guard,time,1,1./15.,5,false)==Event::resume);
        const double second=time;
        assert(run(guard,time,1,1./15.,59,true)==Event::none);
        assert(run(guard,time,1,1./15.,5,true)==Event::probe&&time-second>=60);
    }
    // Menus, movies and inactive settings are not measured.
    {
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,6,1./15.,10,true)==Event::none);
        assert(run(guard,time,1,1./15.,10,true,false)==Event::none);
        assert(run(guard,time,1,1./15.,10,false)==Event::none);
    }
    // A heavy world map keeps the original presentation only there: fields
    // and battles get the selected settings back, the world map does not.
    {
        NativePaceGuard guard;double time=1;
        assert(guard.scene(2,time)==Event::none);
        assert(run(guard,time,2,1./15.,5,true)==Event::probe);
        assert(run(guard,time,2,1./30.,5,false)==Event::suspend);
        assert(guard.suspended_modes==(1u<<2));
        assert(guard.scene(2,time)==Event::none);
        assert(guard.scene(6,time)==Event::none);   // menus change nothing
        assert(guard.scene(1,time)==Event::leave);  // field: settings back
        assert(guard.state==State::watching);
        assert(run(guard,time,1,1./30.,20,true)==Event::none);
        assert(guard.scene(3,time)==Event::none);   // battle: still selected
        assert(guard.scene(2,time)==Event::enter);  // world map: original again
        assert(guard.state==State::suspended);
        assert(run(guard,time,2,1./30.,20,false)==Event::none);
        // A field that is too heavy as well joins the world map.
        assert(guard.scene(1,time)==Event::leave);
        assert(run(guard,time,1,1./15.,5,true)==Event::probe);
        assert(run(guard,time,1,1./30.,5,false)==Event::suspend);
        assert(guard.suspended_modes==((1u<<2)|(1u<<1)));
        assert(guard.scene(3,time)==Event::leave);
        assert(guard.scene(1,time)==Event::enter);
        // Choosing settings again in F8 forgets every heavy scene kind.
        guard.restart(time);
        assert(guard.suspended_modes==0&&guard.scene(2,time)==Event::none);
    }
    // A probe that sees no gameplay returns the settings without suspending.
    {
        NativePaceGuard guard;double time=1;
        assert(run(guard,time,1,1./15.,5,true)==Event::probe);
        assert(run(guard,time,6,1./60.,7,false)==Event::resume);
        assert(guard.state==State::watching&&guard.trips==0);
    }
    // The engine itself at 60: a display held at 40 or 50 Hz would slow the game, and the
    // game's own frame rate is on time there.
    for(const double hz:{40.,50.}){
        NativePaceGuard guard;double time=1;guard.fast=true;
        assert(run(guard,time,1,1./hz,5,true)==Event::probe);
        guard.fast=false;
        assert(run(guard,time,1,1./30.,5,false)==Event::suspend);
    }
    // 60 Hz with the usual jitter and a missed refresh now and then is on time.
    {
        NativePaceGuard guard;double time=1;guard.fast=true;
        for(int i=0;i<3600;++i){
            const double interval=i%12?1./60.+(i%3)*.0008:1./30.;
            time+=interval;
            assert(guard.observe(3,interval,time,true,true)==Event::none);
        }
    }
    // Still late at the game's own frame rate: the second probe measures the rest of the mod.
    {
        NativePaceGuard guard;double time=1;guard.fast=true;
        assert(run(guard,time,2,1./25.,5,true)==Event::probe);
        guard.fast=false;
        assert(run(guard,time,2,1./14.,5,false)==Event::resume);
        guard.probe_again(time);
        assert(guard.state==State::probing);
        assert(run(guard,time,2,1./30.,5,false)==Event::suspend);
    }
}
