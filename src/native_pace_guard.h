#pragma once
// The mod must never slow the game's own simulation. FFVIII waits for a fixed
// engine tick; when capture, validation or extra presents push a tick past its
// deadline, the engine waits for the following tick and the whole game runs at
// half speed. This guard watches the native tick interval. If most ticks arrive
// late, it switches to the original presentation for a short probe. When the
// game is punctual without the mod's work, the original presentation is kept
// for that kind of scene (field, world map or battle) only: the selected
// settings return in the others and come back off whenever the game enters a
// scene kind that was too heavy. Otherwise the selected settings return.
struct NativePaceGuard {
    enum class State { watching, probing, suspended };
    enum class Event { none, probe, suspend, resume, enter, leave };
    State state=State::watching;
    double window_start=0, quiet_until=0;
    unsigned ticks=0, late=0, trips=0, own_delays=0, suspended_modes=0;
    int probe_mode=0;
    double late_share=0, interval_sum=0, measured_average=0;
    unsigned measured_ticks=0;

    // The engine itself runs at 60 (engine_rate.h): every gameplay frame is a tick of 1/60 s,
    // and a frame that takes longer slows the game by as much. A display held under 60 Hz
    // (50 Hz, a 40 Hz cap) counts as late there.
    bool fast=false;
    double nominal(int mode) const {
        if(fast&&gameplay(mode))return 1./60.;
        return mode==1||mode==2?1./30.:mode==3?1./15.:0.;
    }
    bool is_late(int mode,double interval) const {
        return interval>nominal(mode)*(fast?1.15:1.45);
    }
    // The probe that only gave up the engine's 60 found the game still late: measure once more.
    void probe_again(double time){state=State::probing;quiet_until=0;reset_window(time);}
    void reset_window(double time){window_start=time;ticks=late=0;interval_sum=0;}

    // The user selected new settings. Watch them again without delay.
    void restart(double time){state=State::watching;quiet_until=0;suspended_modes=0;reset_window(time);}

    static bool gameplay(int mode){return mode==1||mode==2||mode==3;}
    // Call on every tick before observe. enter: this scene kind was too heavy,
    // use the original presentation. leave: the selected settings return.
    Event scene(int mode,double time){
        if(!gameplay(mode))return Event::none;
        const unsigned bit=1u<<mode;
        if(state==State::suspended&&!(suspended_modes&bit)){
            state=State::watching;quiet_until=0;reset_window(time);
            return Event::leave;
        }
        if(state==State::watching&&(suspended_modes&bit)){
            state=State::suspended;
            return Event::enter;
        }
        return Event::none;
    }

    // active: the mod captures this tick. eligible: a gameplay tick of a
    // 2D/3D scene with a known engine rate (no movie, menu or loading gap).
    Event observe(int mode,double interval,double time,bool active,bool eligible){
        if(!window_start)window_start=time;
        if(state==State::suspended)return Event::none;
        if(state==State::watching&&(!active||time<quiet_until)){reset_window(time);return Event::none;}
        // A menu or a loading screen starts the count again: the few slow frames of the way back
        // to the scene are not enough to judge it by.
        if(state==State::watching&&!gameplay(mode)){reset_window(time);return Event::none;}
        const double tick=nominal(mode);
        if(eligible&&tick>0&&interval>0&&interval<.25){
            ++ticks;late+=is_late(mode,interval);interval_sum+=interval;
        }
        const double span=time-window_start;
        if(state==State::watching){
            // A heavily delayed engine delivers few ticks. Extend the window
            // instead of discarding it so a 5 Hz scene is still recognized.
            if(span<2.||(ticks<10&&span<6.))return Event::none;
            // Between scenes (the change to a battle, a menu, a loading screen) nothing is judged
            // and no setting is changed: what was counted belongs to the scene that just ended.
            if(!gameplay(mode)){reset_window(time);return Event::none;}
            const bool slow=ticks>=10&&late*10>=ticks*6;
            late_share=ticks?double(late)/ticks:0;
            measured_ticks=ticks;measured_average=ticks?interval_sum/ticks:0;
            reset_window(time);
            if(!slow)return Event::none;
            state=State::probing;probe_mode=mode;
            return Event::probe;
        }
        // Probing with the original presentation.
        if(span<1.5||(ticks<8&&span<6.))return Event::none;
        late_share=ticks?double(late)/ticks:0;
        measured_ticks=ticks;measured_average=ticks?interval_sum/ticks:0;
        const bool measured=ticks>=8,punctual=measured&&late*4<ticks,own=measured&&late*2>=ticks;
        reset_window(time);
        if(punctual){
            state=State::suspended;++trips;
            if(gameplay(probe_mode))suspended_modes|=1u<<probe_mode;
            return Event::suspend;
        }
        // The game is late on its own (or no gameplay was measured). A scene
        // with a slower engine rate must not flicker to 4:3 repeatedly.
        state=State::watching;
        const unsigned doubling=own_delays<4?own_delays:4;
        quiet_until=time+(own?30.*double(1u<<doubling):10.);
        own_delays+=own;
        return Event::resume;
    }
};
