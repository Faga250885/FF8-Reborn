#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace locomotion=rate::field_locomotion;
namespace contact=rate::field_contact;
namespace motion=rate::field_motion;
static constexpr uint32_t list=0x10000,actor=list+motion::stride,model=0x11000,npc=0x11100;
static constexpr uint32_t idle=0x12000,run=0x13000,bytes=12;
static constexpr int poses[]={16,48,80,48};
static uint16_t run_length=64;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(24*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t address){
    assert(address/4096<std::size(pages)&&(address&4095)+sizeof(T)<=4096);
    auto& p=pages[address/4096];
    if(!p){assert(used<24);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(address&4095));
}

static int seen,root[3];
static void __cdecl draw(void*){
    uint32_t data=cell<uint32_t>(model+8);
    uint16_t cursor=cell<uint16_t>(model+0x52);
    uint32_t frame=data+(cursor>>4)*bytes;
    for(unsigned i=0;i<3;++i)root[i]=cell<int16_t>(frame+2*i);
    assert(cell<uint16_t>(frame+6)==(data==run?0x1234:0x5678));
    assert(cell<BYTE>(frame+11)==(data==run?0xc0:0x40));
    seen=cell<BYTE>(frame+8);
}
enum class Tick { advance,redraw,stationary };
static int tick(bool moving,int cursor=0,bool held=true,bool hit=false,Tick kind=Tick::advance){
    auto& frame=cell<uint32_t>(rate::field_frames);
    if(kind!=Tick::redraw){
        ++frame;
        if(moving&&kind==Tick::advance)cell<int32_t>(actor+0x190)+=4096;
        if(hit)contact::hit={actor,frame,27};
    }
    cell<uint16_t>(motion::buttons)=held?0x1000:0;
    cell<uint32_t>(model+8)=moving?run:idle;
    cell<uint16_t>(model+0x7e)=moving?2:0;
    cell<uint16_t>(model+0xc)=moving?run_length:16;
    cell<uint16_t>(model+0x52)=uint16_t(cursor);
    const auto x=cell<int32_t>(actor+0x190);
    seen=-1;
    rate::pose(nullptr);
    assert(cell<int32_t>(actor+0x190)==x);
    assert(seen>=0&&cell<uint16_t>(model+0x52)==cursor);
    for(unsigned i=0;i<run_length/16;++i){
        const uint32_t key=run+i*bytes;
        assert(cell<BYTE>(key+8)==poses[i&3]&&cell<int16_t>(key)==43);
        assert(cell<int16_t>(key+2)==-poses[i&3]&&cell<int16_t>(key+4)==100+poses[i&3]);
    }
    assert(cell<int16_t>(idle)==17&&cell<BYTE>(idle+8)==0&&cell<uint16_t>(npc+0x52)==13);
    return seen;
}
static int stride(int phase){
    int i=(phase>>4)&3;
    return poses[i]+(poses[(i+1)&3]-poses[i])*(phase&15)/16;
}
static void check_pose(int phase){
    assert(seen==stride(phase));
    assert(root[0]==43&&root[1]==-stride(phase)&&root[2]==100+stride(phase));
}
static void start(){
    locomotion::reset();contact::reset();tick(false,0,false);
    for(int t=0;t<=8;++t)tick(true,(8*t)&63);
    assert(seen==poses[0]);
}
static void intermittent(){
    // Only the first idle tick gets a probe. A later retry can include
    // several native movement requests before the next successful step.
    start();
    unsigned transitions=locomotion::transitions;
    int phase=0;
    for(int i=0;i<40;++i){
        for(int j=0;j<=i%8;++j){
            tick(false,0,true,j==0);check_pose(phase);
            tick(false,0,true,false,Tick::redraw);check_pose(phase);
        }
        phase=(phase+8)&63;
        tick(true,(i&1)*8);check_pose(phase);
    }
    // Fresh probes while repeatedly following a slow NPC. The hold is
    // longer after the first resumed step, and still has a hard timeout.
    for(int i=0;i<20;++i){
        for(unsigned j=0;j<locomotion::Stride::following_pause;++j){
            tick(false,0,true,true);check_pose(phase);
        }
        phase=(phase+8)&63;
        tick(true,0);check_pose(phase);
    }
    assert(locomotion::transitions==transitions);
    for(unsigned j=0;j<locomotion::Stride::following_pause;++j){
        tick(false,0,true,true);check_pose(phase);
    }
    for(unsigned i=0;i<60;++i)tick(false,0,true,true);
    assert(seen==0&&root[0]==17&&!locomotion::history.stride.blocked&&locomotion::transitions==transitions+1);

    // A confirmed resume cannot extend a later stop without fresh hits.
    start();tick(false,0,true,true);tick(true,8);
    for(unsigned j=0;j<locomotion::Stride::max_pause;++j){
        tick(false,0,true,j==0);check_pose(8);
    }
    assert(tick(false)<stride(8)&&!locomotion::history.stride.blocked);

    // A rejected retry can report run between two idle requests. Only
    // a successful step should resume the stride and count a recovery.
    start();tick(true,8);tick(true,16);
    const auto resumes=locomotion::resumes;
    for(int i=0;i<3;++i){
        tick(false,0,true,true);check_pose(16);
        tick(true,8,true,true,Tick::stationary);check_pose(16);
    }
    assert(locomotion::resumes==resumes&&locomotion::history.stride.blocked==6);
    tick(true,8);check_pose(24);
    assert(locomotion::resumes==resumes+1&&!locomotion::history.stride.blocked);

    // Native slide retries can land on the same run cursor, or return
    // to its first key without ever selecting idle.
    start();tick(true,8);tick(true,16);
    phase=16;
    for(int i=0;i<64;++i){
        const int cursor=(i&2)?8:0;
        tick(true,cursor,true,true,Tick::stationary);check_pose(phase);
        phase=(phase+8)&63;
        tick(true,cursor,true,true);check_pose(phase);
    }
    // No contact or input left. Subsequent seeks receive normal handling.
    assert(tick(true,0,false)==poses[0]);
}
static void garden_contact(){
    // Balamb Garden, field 165. Each row describes the number of moving
    // ticks between rejected steps and the second cursor after a restart.
    // Nine of the nineteen restarts retained the full 30 Hz step twice.
    static constexpr struct {int moving,second;} runs[]={
        {5,32},{4,32},{5,24},{4,24},{5,32},{4,32},{5,24},{4,24},{5,32},{4,32},
        {5,24},{5,24},{4,24},{5,32},{4,32},{5,24},{4,24},{4,32},{6,24}
    };
    run_length=320;
    rate::reset_field_animation();
    auto& step=cell<int16_t>(actor+0x208);
    step=16;tick(false,0,false);tick(true,16);
    step=8;
    for(int i=1;i<=83;++i)tick(true,(16+8*i)%320);
    int phase=40;
    check_pose(phase);
    const auto pauses=locomotion::pauses,resumes=locomotion::resumes,transitions=locomotion::transitions;
    for(auto run:runs){
        tick(false,8,true,true);check_pose(phase);
        for(int i=0;i<run.moving;++i){
            const int cursor=i?run.second+8*(i-1):16;
            step=i==0||(i==1&&run.second==32)?16:8;
            tick(true,cursor,true,i==0);
            phase=(phase+8)%320;
            check_pose(phase);
            tick(true,cursor,true,false,Tick::redraw);check_pose(phase);
            assert(locomotion::history.stride.phase==unsigned(phase)&&locomotion::history.stride.step==8);
        }
    }
    assert(locomotion::pauses==pauses+19&&locomotion::resumes==resumes+19&&locomotion::transitions==transitions);
    run_length=64;

    // Contact after just one moving frame. Take cadence from the rejected
    // tick and protect only the first cursor delta after the restart.
    for(int rate:{4,8}){
        locomotion::reset();contact::reset();
        step=2*rate;tick(true,2*rate);
        step=rate;tick(false,rate,true,true);
        step=2*rate;tick(true,2*rate);check_pose(3*rate);
        tick(true,4*rate);check_pose(4*rate);
        tick(true,6*rate);check_pose(6*rate);
    }
    // A genuinely faster rate, already halved from 32, advances by 16.
    step=8;start();tick(false,8,true,true);
    step=16;tick(true,16);check_pose(8);
    rate::script_positions(false);step=32;rate::script_positions(true);
    assert(step==16);tick(true,32);check_pose(24);
    rate::restore_steps();assert(step==32);step=8;

    // Followers carry their own cadence but cannot consume the player's
    // contact signal or increment the player's report counters.
    locomotion::Sample follower{};
    follower.actor=list;follower.model=npc;follower.field_id=27;
    follower.data=run;follower.length=320;follower.clip=locomotion::Clip::run;
    follower.cursor=40;follower.tick=72;
    locomotion::Stride trail{};
    trail.begin(follower);trail.step=8;trail.blocked=1;
    const auto before=locomotion::resumes;
    contact::hit={actor,72,27};
    cell<int16_t>(list+0x208)=16;
    auto prior=follower;
    follower.cursor=16;follower.xyz[0]+=4096;++follower.tick;
    assert(trail.advance(follower,prior,false)&&trail.phase==48);
    prior=follower;
    follower.cursor=32;follower.xyz[0]+=4096;++follower.tick;
    assert(!trail.advance(follower,prior,false)&&trail.phase==56);
    assert(locomotion::resumes==before&&contact::recent(actor,27,74));
}
static void script_takeover(){
    for(unsigned flags:{0x1000u,0x8000u,0x2000u}){
        // Hold the very same model, clip, player and script ID. The visual
        // stride has reached 24/64 but the actor has restarted at 8/64.
        start();tick(true,8);tick(true,16);tick(false,0,true,true);
        tick(true,8);check_pose(24);
        cell<uint16_t>(motion::buttons)=0;
        cell<uint32_t>(actor+0x160)=flags;
        cell<uint16_t>(actor+0x20a)=0;cell<uint16_t>(actor+0x20c)=32;
        cell<int16_t>(actor+0x208)=0;
        cell<uint16_t>(actor+0x206)=cell<uint16_t>(model+0x52)=16;
        rate::script_positions(false);rate::script_positions(true);
        for(unsigned i=0;i<10;++i){
            rate::odd=(i&1)!=0;
            tick(true,16,false,false,Tick::stationary);check_pose(16);
            assert(!locomotion::history.prior.model&&cell<uint16_t>(actor+0x206)==16);
        }
        rate::odd=false;
        cell<uint32_t>(actor+0x160)=0;
        cell<int16_t>(actor+0x208)=8;
        cell<uint16_t>(actor+0x20c)=64;
    }
    // A model advancing independently of the actor's stale script range
    // must retain the recovered stride, even with a matching script slot.
    start();tick(true,8);tick(true,16);tick(false,0,true,true);
    tick(true,8);check_pose(24);
    cell<uint16_t>(actor+0x206)=0;
    cell<uint32_t>(actor+0x160)=0x1000;
    cell<uint16_t>(model+0x52)=16;
    rate::script_positions(false);rate::script_positions(true);
    tick(true,16);check_pose(32);
    cell<uint32_t>(actor+0x160)=0;
    rate::restore_steps();
}
int main(){
    geo::native_pose::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);
    geo::display_settings.smooth_field_animations=true;rate::pose_original=draw;
    cell<uint16_t>(engine_layout->field)=27;
    cell<uint32_t>(rate::others)=list;cell<uint8_t>(rate::other_count)=2;
    cell<uint16_t>(rate::player_index)=1;cell<uint8_t>(actor+0x256)=7;
    cell<uint8_t>(motion::locked)=0;
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0;
    cell<BYTE>(actor+0x250)=1;cell<BYTE>(actor+0x251)=2;
    cell<int16_t>(actor+0x208)=8;
    cell<uint32_t>(rate::models+7*4)=model;cell<uint16_t>(model+0xe)=2;
    cell<uint32_t>(rate::models)=npc;cell<uint16_t>(npc+0x52)=13;
    cell<uint16_t>(idle)=17;cell<uint16_t>(idle+6)=0x5678;cell<BYTE>(idle+11)=0x40;
    for(unsigned i=0;i<20;++i){
        uint32_t frame=run+i*bytes;
        cell<uint16_t>(frame)=43;cell<int16_t>(frame+2)=int16_t(-poses[i&3]);
        cell<int16_t>(frame+4)=int16_t(100+poses[i&3]);cell<uint16_t>(frame+6)=0x1234;
        cell<BYTE>(frame+8)=BYTE(poses[i&3]);cell<BYTE>(frame+11)=0xc0;
    }
    start();
    const unsigned transitions=locomotion::transitions,pauses=locomotion::pauses,resumes=locomotion::resumes;
    // Held against the back of a walking NPC. The native run clip is
    // repeatedly reset. Advance only on successful steps, including wrap.
    int phase=0;
    for(int i=0;i<100;++i){
        for(int j=0;j<3;++j){
            tick(false,0,true,true);check_pose(phase);
            tick(false,0,true,true,Tick::redraw);check_pose(phase);
        }
        phase=(phase+8)&63;
        tick(true,8);check_pose(phase);
        tick(true,8,true,false,Tick::redraw);check_pose(phase);
    }
    assert(locomotion::pauses==pauses+300&&locomotion::resumes==resumes+100&&locomotion::transitions==transitions);
    // Walking free again keeps the native cadence, without a reset.
    for(int t=1;t<=20;++t){
        phase=(phase+8)&63;
        assert(tick(true,(8+8*t)&63)==stride(phase));
    }
    assert(tick(false,0,true,true)==stride(phase));
    assert(tick(false,0,false,true)<stride(phase));
    for(unsigned i=0;i<locomotion::duration;++i)tick(false,0,false);
    assert(seen==0&&locomotion::transitions==transitions+1);
    // Persistent obstruction settles once. Wall and non-contact stops
    // get ordinary stop blends without the NPC hold.
    start();
    for(unsigned i=0;i<locomotion::Stride::max_pause;++i)assert(tick(false,0,true,true)==poses[0]);
    for(unsigned i=0;i<locomotion::duration;++i)tick(false,0,true,true);
    assert(seen==0&&locomotion::history.stride.blocked==0);
    start();assert(tick(false)<poses[0]&&!locomotion::history.stride.blocked);
    start();assert(tick(false,0,true,true)==poses[0]);
    cell<uint16_t>(engine_layout->field)=28;
    assert(tick(false)==0);cell<uint16_t>(engine_layout->field)=27;
    // A validated analog request can precede the pose without leaving
    // D-pad bits. It cannot turn an actual release into a held direction.
    start();
    ++cell<uint32_t>(rate::field_frames);
    assert(rate::field_steering::resolve(actor+0x23f,0,{10000,30000})==243);
    --cell<uint32_t>(rate::field_frames);
    assert(tick(false,0,false,true)==poses[0]&&locomotion::history.stride.blocked==1);
    assert(tick(false,0,false,true)<poses[0]&&!locomotion::history.stride.blocked);
    intermittent();
    garden_contact();
    script_takeover();
    // A shared clip must never receive the held pose.
    start();cell<uint32_t>(npc+8)=idle;
    cell<uint16_t>(npc+0xc)=16;cell<uint16_t>(npc+0xe)=2;
    assert(tick(false,0,true,true)==0);
    puts("NPC following, local pose offsets, blocked retries, release, scripted holds and shared clips passed.");
}
