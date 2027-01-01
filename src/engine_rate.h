#pragma once
// The 60 FPS option: the game's own loops run at 60 ticks per second.
// Nothing here creates or presents extra frames: the engine itself simulates and draws
// every tick. The menu selects it (engine_rate::select); the stages below are what it sets,
// and a marker file can fix them for testing (see load()).
//
// Field. Stage 1: limiter only (everything runs at double speed; a control run).
// Stage 2: field scripts, animation counters and step counters keep their
//          30 Hz cadence (they run on alternate ticks); the player's own
//          movement runs every tick at half speed; the 1/60 s game clock and
//          fades advance once per tick instead of twice.
// Stage 3 (shipped): stage 2, plus the walk animation advances half a keyframe per
//          tick and the engine's own pose builder receives the keyframe
//          blended between its two neighbours.
// World map (stage 2) and battles (stage 2, engine_battle.h) are described where they start.
namespace engine_rate {
static bool test=false,field=false,fixed=false;
static int stage=0,world_stage=0,battle_stage=0,world_test=0;
// The menu's choice for each kind of scene: 0 (the game's own cadence), 30 or 60.
static int field_rate=0,world_rate=0,battle_rate=0;
// Which loop ran the last tick, and the tick's place inside one original
// tick: 0 is the tick the original game would have run.
enum Loop {no_loop,field_loop,world_loop,battle_loop};
static Loop loop=no_loop;static unsigned phase=0,sub=0;
static double base=0,written=0,last_log=0;
static uint32_t last_frames=0,swap_frames=0;
static unsigned logged=0,skipped=0,ran=0;
static bool odd=false;
static double travelled=0;static int32_t last_pos[3]{};static bool have_pos=false;
// Host RVAs, in the EFIGS and the Japanese build. Guest addresses are the original executable's.
static constexpr Edition state_rva={0x18957b0,0x18a8798};
static constexpr Edition field_frames={0x1d9cdcc,0x22a0eac},speed_scale={0x1ce476a,0x21ea702},others={0x1d9cf88,0x22a1068},player_index={0x1cd8fd0,0x21def68};
template<class Function,class Address=uint32_t> struct CallSite {Address call,target;Function hook;Function* original;};
using Site=CallSite<void(__cdecl*)(void*)>;
using EditionSite=CallSite<void(__cdecl*)(void*),Edition>;
static bool efigs(){return engine_layout==&engine_layouts[0];}
static void (__cdecl *entities_original)(void*);
static void (__cdecl *player_original)(void*);
static void (__cdecl *clock_original)(void*);
static void (__cdecl *fade_original)(void*);
static void (__cdecl *pose_original)(void*);
static constexpr Edition other_count={0x1d9d019,0x22a10f9},models={0x1dcb340,0x22cf420};
#include "field_dialogue.h"
static unsigned blended=0,blend_skips=0;
static bool active(){return field&&stage>=2;}
// A translated guest function returns by popping its return slot.
static void guest_return(void* cpu){*(uint32_t*)((BYTE*)cpu+0x2c)+=4;}
#include "field_motion.h"
static unsigned entity_count(uint32_t& list){
    uint8_t count=0;list=0;
    if(!native_pose::fetch(others,&list,4)||!list||!native_pose::fetch(other_count,&count,1))return 0;
    if(list>UINT32_MAX-field_motion::stride*std::min<unsigned>(count,32))return 0;
    return std::min<unsigned>(count,32);
}
// The animation step belongs to the actor. Walk, run and idle can replace
// the clip on the same model without writing a new step.
struct FieldActor {
    uint32_t actor,model;
    uint16_t field_id,script_id;
    uint8_t slot;
    bool read_actor(uint32_t address,uint16_t id){
        actor=address;field_id=id;script_id=0;
        return native_pose::fetch(actor+0x256,&slot,1)&&slot<32&&
            native_pose::fetch(models+4u*slot,&model,4)&&model&&model<=UINT32_MAX-0x54&&
            (!efigs()||native_pose::fetch(actor+field_motion::script,&script_id,2));
    }
    bool same_actor(const FieldActor& c)const{
        return actor==c.actor&&field_id==c.field_id&&script_id==c.script_id&&slot==c.slot&&model==c.model;
    }
};
struct ActorClip : FieldActor {
    uint32_t data;
    uint16_t length;
    bool read_clip(){
        struct {uint32_t data;uint16_t length,bones;} clip;
        if(!native_pose::fetch(model+8,&clip,sizeof(clip))||!clip.data)return false;
        data=clip.data;length=clip.length;
        return true;
    }
    bool operator==(const ActorClip& c)const{
        return same_actor(c)&&data==c.data&&length==c.length;
    }
};
struct HalfStep {FieldActor owner;int16_t full,written;};
static HalfStep steps[32];static bool steps_halved=false;
enum class StepPass { insert, pause, restore };
// On the inserted tick a step of 5 takes its remaining 3. On the next
// native tick, restore 5 only if the game still holds our exact last write.
static void finish_steps(StepPass pass){
    if(!steps_halved)return;
    uint32_t list=0;const unsigned count=entity_count(list);
    uint16_t id;
    if(!count||!native_pose::fetch(engine_layout->field,&id,2)){steps_halved=false;return;}
    for(unsigned i=0;i<count;++i){
        auto& s=steps[i];
        if(!s.full)continue;
        ActorClip clip;
        if(!clip.read_actor(list+i*field_motion::stride,id)||!clip.same_actor(s.owner)){s.full=0;continue;}
        auto step=(int16_t*)native_pose::writable_guest(clip.actor+0x208,2);
        if(!step||*step!=s.written){s.full=0;continue;}
        // Never leave a temporary half as the next script's starting rate.
        // A one-frame pose needs the whole step immediately.
        if(pass==StepPass::restore||!clip.read_clip()||clip.length<=16){*step=s.full;s.full=0;}
        else{
            // Give the full rate back before the loader can recycle this
            // actor. A paused room can still finish the same signed pair.
            const auto next=pass==StepPass::pause?s.full:int16_t(s.full-s.full/2);
            if(next!=s.written)*step=s.written=next;
        }
    }
    steps_halved=pass!=StepPass::restore;
    if(steps_halved)for(unsigned i=count;i<32;++i)steps[i].full=0;
}
static void restore_steps(){finish_steps(StepPass::restore);}
// Keep the original scale-based correction on JP, whose field routines differ.
static int16_t scale_full=0,scale_seen=0;static bool scale_halved=false;
static void restore_scale(){
    if(!scale_halved)return;scale_halved=false;
    auto scale=(int16_t*)native_pose::writable_guest(speed_scale,2);
    if(!scale||*scale!=scale_full/2)return;
    *scale=scale_full;
    uint32_t list=0;const unsigned count=entity_count(list);
    for(unsigned i=0;i<count;++i)if(auto speed=(uint16_t*)native_pose::writable_guest(list+i*0x264+0x1fe,4)){speed[0]*=2;speed[1]*=2;}
}
static void halve_scale(bool entering){
    auto scale=(int16_t*)native_pose::writable_guest(speed_scale,2);if(!scale)return;
    scale_full=*scale;scale_halved=*scale>0&&!(*scale&1);
    if(!scale_halved)return;
    *scale/=2;
    // Speeds a scene's start-up already derived from the whole scale.
    if(entering){
        uint32_t list=0;const unsigned count=entity_count(list);
        // Each entity keeps its speed and the copy its scripts return to.
        for(unsigned i=0;i<count;++i)if(auto speed=(uint16_t*)native_pose::writable_guest(list+i*0x264+0x1fe,4)){speed[0]/=2;speed[1]/=2;}
    }
}
static void keep_scale_halved(bool entering){
    if(!scale_halved||!native_pose::fetch(speed_scale,&scale_seen,2)||scale_seen!=scale_full/2)halve_scale(entering);
}
// MSPEED writes both actor speeds directly, even long after the field loaded.
// Keep them and the global scale in native units for scripts, animation
// and the 30 Hz field encounter check.
// Only reads that consume distance on every field tick need a half step.
namespace field_movement {
using ReadSpeed=int16_t(__cdecl*)(uint32_t);
static ReadSpeed original=nullptr;
static int16_t __cdecl step(uint32_t address){
    const int speed=original(address);
    if(!active())return int16_t(speed);
    // All consumers on a tick must agree. Complementary halves preserve odd
    // signed values over two ticks, including a speed of just one.
    return int16_t(odd ? speed-speed/2 : speed/2);
}
static constexpr CallSite<ReadSpeed> sites[]={
    {0x294a6b,0x4ec50,step,&original}, // NPC distance-to-target check
    {0x2963e7,0x4ec50,step,&original}, // X displacement, player and NPCs
    {0x29641f,0x4ec50,step,&original}, // Y displacement
};
}
// Index by model slot. A new clip or actor can reuse a slot with a cursor
// exactly one frame past the previous one. That is not a continuous step.
struct ScriptPose : ActorClip {
    uint16_t position;
};
static ScriptPose script_before[32],script_after[32];
// An in-process reload can reuse even the field ID and actor addresses.
// At that point the guest belongs to the new session. Do not write to it.
static void discard_field_steps(){
    steps_halved=scale_halved=false;
    std::fill_n(script_after,32,ScriptPose{});
}
static uint32_t entity_frame=0;
static bool clock_restarted(uint32_t before,uint32_t now){
    return now-before>INT32_MAX; // unsigned subtraction allows normal wrap
}
static void script_positions(bool after){
    ScriptPose* into=after?script_after:script_before;
    std::fill_n(into,32,ScriptPose{});
    uint32_t list=0;const unsigned count=entity_count(list);
    uint16_t id;
    if(after){steps_halved=false;std::fill_n(steps,32,HalfStep{});}
    if(!count||!native_pose::fetch(engine_layout->field,&id,2))return;
    for(unsigned i=0;i<count;++i){
        ScriptPose p{};
        if(!p.read_actor(list+i*field_motion::stride,id)||!p.read_clip()||!native_pose::fetch(p.model+0x52,&p.position,2))continue;
        if(after&&p.length>16){
            // Single-frame poses require a whole position. Reuse the clip
            // lookup above for all other actors, including followers.
            auto step=(int16_t*)native_pose::writable_guest(p.actor+0x208,2);
            if(step&&*step){
                steps[i]={p,*step,int16_t(*step/2)};
                *step=steps[i].written;steps_halved=true;
            }
        }
        into[p.slot]=p;
    }
}
static void jp_script_pass(void* cpu){
    uint32_t list=0;unsigned count=entity_count(list);uint16_t speeds[32][2]{};
    for(unsigned i=0;i<count&&i<32;++i)native_pose::fetch(list+i*0x264+0x1fe,speeds[i],4);
    entities_original(cpu);
    // A script that set the scale again derived its speeds from the whole value.
    if(scale_halved&&native_pose::fetch(speed_scale,&scale_seen,2)&&scale_seen!=scale_full/2&&scale_seen>0&&!(scale_seen&1)){
        count=std::min(count,entity_count(list));
        for(unsigned i=0;i<count&&i<32;++i)if(auto speed=(uint16_t*)native_pose::writable_guest(list+i*0x264+0x1fe,4))
            for(int k=0;k<2;++k)if(speed[k]!=speeds[i][k])speed[k]/=2;
    }
}
static void __cdecl entities(void* cpu){
    // The new field can reach scripts before its first presentation.
    uint32_t frame;
    if((stage>=3||steps_halved||scale_halved)&&native_pose::fetch(field_frames,&frame,4)){
        if((steps_halved||scale_halved)&&clock_restarted(entity_frame,frame))discard_field_steps();
        entity_frame=frame;
    }
    if(efigs()&&(!active()||retro_panel::is_open()))field_dialogue::clear();
    if(active()){
        odd=!odd;
        if(odd){
            ++skipped;
            if(stage>=3){
                if(efigs())field_dialogue::skipped_tick();
                finish_steps(StepPass::insert);
            }
            guest_return(cpu);return;
        }
        ++ran;
        if(stage>=3){
            restore_steps();
            if(!efigs())keep_scale_halved(true);
            script_positions(false);
            if(efigs())field_dialogue::run(cpu);
            else jp_script_pass(cpu);
            script_positions(true);
            if(!efigs())keep_scale_halved(false);return;
        }
    } else {restore_steps();if(!efigs())restore_scale();}
    entities_original(cpu);
}
// The engine's pose builder (guest 533CD0) only reads whole keyframes. While
// it runs, the keyframe under a fractional position holds the blend of
// itself and the next one; the original bytes return afterwards.
static bool store(uint32_t address,const BYTE* data,size_t length){
    while(length){
        size_t n=std::min(length,size_t(4096-(address&4095)));
        void* to=native_pose::writable_guest(address,n);if(!to)return false;
        memcpy(to,data,n);data+=n;length-=n;address+=(uint32_t)n;
    }
    return true;
}
// The packed keyframe size is bounded by the 80-bone limit below. Keep
// scratch space and backups off the allocator on both 60 Hz pose paths.
static constexpr unsigned max_bones=80,keyframe_bytes=4+4*max_bones;
struct Patch {uint32_t address;unsigned size;BYTE bytes[keyframe_bytes];};
struct PosePatches {
    Patch entries[32];
    unsigned count=0;
    void restore(){
        // A later backup can contain an earlier edit if two clips overlap.
        while(count){
            const auto& p=entries[--count];
            store(p.address,p.bytes,p.size);
        }
    }
};
static unsigned script_halves=0;
// The script ticker compares its cursor with an exclusive end in sixteenths.
// KEEP holds the last pose. Only a loop returns to its own starting frame,
// which can be partway through the clip (e.g. the handstand in Timber).
static bool field_sample(unsigned slot,uint32_t model,uint32_t data,unsigned position,unsigned length,
                         unsigned& fraction,unsigned& next){
    const auto& p=script_after[slot];
    if(model!=p.model||data!=p.data||length!=p.length||position!=p.position)return fraction!=0;
    const bool mid=!fraction;
    if(mid){
        const auto& last=script_before[slot];
        if(!odd||!(last==p)||position!=last.position+16u)return false;
    }
    if(efigs()){
        uint32_t flags=0;
        struct Range {uint16_t cursor;int16_t step;uint16_t first,end;} range{};
        if(!native_pose::fetch(p.actor+0x160,&flags,4)||(flags&4)||
           !native_pose::fetch(p.actor+0x206,&range,sizeof(range))||range.cursor!=position)return !mid;
        if((flags&0x1000)||(mid&&range.step<=0))return false;
        if(range.end<=position||range.end>length)return !mid&&position+16<length;
        if(next*16>=range.end){
            if(!(flags&0x2000)||range.first>=range.end||(range.first&15))return false;
            next=range.first>>4;
        }
    } else if(mid&&next*16>=length)return false;
    if(mid){fraction=8;++script_halves;}
    return true;
}
static void blend_limb_angles(BYTE* mix,const BYTE* a,const BYTE* b,unsigned bones,unsigned fraction){
    for(unsigned bone=2;bone<=bones;++bone){
        const BYTE* x=&a[4*bone];const BYTE* y=&b[4*bone];BYTE* out=&mix[4*bone];
        BYTE high=x[3]&0xc0;
        for(int k=0;k<3;++k){
            const int shift=2*k,u=x[k]|(((x[3]>>shift)&3)<<8),v=y[k]|(((y[3]>>shift)&3)<<8);
            const int delta=((v-u+512)&1023)-512;
            const int r=std::abs(delta)>128?(fraction<8?u:v):(u+delta*(int)fraction/16)&1023;
            out[k]=(BYTE)r;high|=(BYTE)(((r>>8)&3)<<shift);
        }
        out[3]=high;
    }
}
#include "field_rotation.h"
#include "field_contact.h"
#include "field_steering.h"
#include "world_terrain.h"
#include "world_camera.h"
#include "world_steering.h"
#include "field_locomotion.h"
#include "field_turn_pose.h"
static void blend_keyframes(uint32_t table,PosePatches& patches,const field_locomotion::Sample* player=nullptr){
    for(unsigned i=0;i<32&&patches.count<std::size(patches.entries);++i){
        uint32_t model=0;BYTE m[0x80];
        if(!native_pose::fetch(table+4*i,&model,4)||!model||!native_pose::fetch(model,m,sizeof(m)))continue;
        const uint16_t position=*(uint16_t*)(m+0x52),length=*(uint16_t*)(m+0xc),bones=*(uint16_t*)(m+0xe);
        const unsigned frame=position>>4,size=4+4*bones;
        const uint32_t data=*(uint32_t*)(m+8);
        if(*(int32_t*)m==-1||(m[0x60]&1)||(m[0x72]&4)||!bones||bones>max_bones||!data||
           length<=16||position>=length||uint64_t(data)+((length+15u)>>4)*size>0x100000000ULL)continue;
        unsigned fraction=position&15,next=frame+1;
        if(table==models&&!field_sample(i,model,data,position,length,fraction,next))continue;
        if(!fraction)continue;
        if(next*16>=length)next=0;
        if(next==frame)continue;
        const uint32_t at=data+frame*size;
        bool taken=false;for(unsigned j=0;j<patches.count;++j)taken|=patches.entries[j].address==at;
        auto& patch=patches.entries[patches.count];
        BYTE* a=patch.bytes;
        BYTE b[keyframe_bytes],mix[keyframe_bytes];
        if(taken||!native_pose::fetch(at,a,size)||!native_pose::fetch(data+next*size,b,size)){++blend_skips;continue;}
        memcpy(mix,a,size);
        for(int k=0;k<3;++k){int16_t u,v;memcpy(&u,&a[2*k],2);memcpy(&v,&b[2*k],2);
            int16_t r=(int16_t)(u+((v-u)*(int)fraction)/16);memcpy(&mix[2*k],&r,2);}
        // Only the controlled player's exclusive field clip opts into
        // rotation-space interpolation. Shared data keeps its usual path.
        if(player&&player->slot==i&&player->model==model&&player->data==data&&player->exclusive())
            field_rotation::subframe(mix,a,b,bones,fraction);
        else blend_limb_angles(mix,a,b,bones,fraction);
        // A keyframe crossing a page boundary must be writable on both pages
        // before touching the first. Otherwise it cannot be restored intact.
        const unsigned first=4096-(at&4095);
        if((size<=first||native_pose::writable_guest(at+first,size-first))&&store(at,mix,size)){
            patch.address=at;patch.size=size;++patches.count;++blended;
        }else ++blend_skips;
    }
}
static void reset_field_animation(){
    field_locomotion::reset();field_turn_pose::reset();field_contact::reset();field_steering::reset();
}
static constexpr Edition world_models={0x25030d8,0x2a071a8};
static void __cdecl pose(void* cpu){
    static PosePatches patches;
    if(patches.count){pose_original(cpu);return;}
    // The native builder discards the low four bits. Apply the fraction
    // directly to the temporary keyframe and leave the game's cursor alone.
    // Read the player once so limb blending and turning use the same tick.
    field_locomotion::Sample sample{};
    const auto* player=field_locomotion::identify(sample)?&sample:nullptr;
    if(active()&&stage>=3)blend_keyframes(models,patches,player);
    if(player)field_locomotion::prepare(patches,*player);
    else reset_field_animation();
    {field_turn_pose::Guard turn(player);pose_original(cpu);}
    patches.restore();
}
static void (__cdecl *world_pose_original)(void*);
static int world_stage_now();
static void __cdecl world_pose(void* cpu){
    static PosePatches patches;
    if(patches.count){world_pose_original(cpu);return;}
    world_people::step();
    if(world_stage_now()>=2&&!(world_test&16))blend_keyframes(world_models,patches);
    world_pose_original(cpu);
    patches.restore();
}
// Animation positions of a model table, advanced by the engine one keyframe
// (16 units) per original tick: keep 1/divisor of each advance.
struct ModelClock {uint32_t model=0,data=0;uint16_t position=0,length=0;int remainder=0;};
static void remember_models(uint32_t table,ModelClock* clocks){
    for(unsigned i=0;i<32;++i){
        ModelClock& c=clocks[i];uint32_t model=0;BYTE m[0x54];
        if(!native_pose::fetch(table+4*i,&model,4)||!model||!native_pose::fetch(model,m,sizeof(m))||*(int32_t*)m==-1){c.model=0;continue;}
        const uint32_t data=*(uint32_t*)(m+8);
        if(c.model!=model||c.data!=data)c.remainder=0;
        c.model=model;c.data=data;c.position=*(uint16_t*)(m+0x52);c.length=*(uint16_t*)(m+0xc);
    }
}
static void scale_models(uint32_t table,ModelClock* clocks,int divisor){
    for(unsigned i=0;i<32;++i){
        ModelClock& c=clocks[i];uint32_t model=0;BYTE m[0x54];
        if(!c.model||!native_pose::fetch(table+4*i,&model,4)||model!=c.model||!native_pose::fetch(model,m,sizeof(m)))continue;
        const uint16_t position=*(uint16_t*)(m+0x52),length=*(uint16_t*)(m+0xc);
        if(*(uint32_t*)(m+8)!=c.data||length!=c.length||length<=16){c.remainder=0;continue;}
        int delta=(int)position-(int)c.position;
        if(delta>length/2)delta-=length;else if(delta<-(length/2))delta+=length;
        if(!delta)continue;
        if(std::abs(delta)>32){c.remainder=0;continue;}
        const int total=delta+c.remainder;int part=total/divisor;if(total%divisor<0)--part;
        c.remainder=total-part*divisor;
        int result=((int)c.position+part)%length;if(result<0)result+=length;
        if(auto to=(uint16_t*)native_pose::writable_guest(model+0x52,2))*to=(uint16_t)result;
    }
}
static bool player_halved=false;
static void __cdecl player(void* cpu){
    int16_t* scale=active()?(int16_t*)native_pose::writable_guest(speed_scale,2):nullptr;
    if(scale&&*scale==20){player_halved=true;*scale=10;player_original(cpu);*scale=20;return;}
    player_halved=scale&&scale_halved&&*scale==scale_full/2;
    player_original(cpu);
}
// The random-battle draw of the field (guest 47CA90) counts ticks spent walking, not distance:
// it runs on the original ticks only, and reads the speed the game itself would have there.
static void (__cdecl *field_encounter_original)(void*);
static void __cdecl field_encounter(void* cpu){
    if(!active()){field_encounter_original(cpu);return;}
    if(odd){guest_return(cpu);return;}
    uint32_t list=0;int16_t index=0;int16_t* speed=nullptr;
    // Only JP scales the stored speed. EFIGS already has the native value.
    if(!efigs()&&player_halved&&native_pose::fetch(others,&list,4)&&list&&native_pose::fetch(player_index,&index,2)&&index>=0&&index<32)
        speed=(int16_t*)native_pose::writable_guest(list+index*0x264+0x1fe,2);
    if(!speed){field_encounter_original(cpu);return;}
    const int16_t halved=*speed;
    *speed=int16_t(halved*2);field_encounter_original(cpu);*speed=halved;
}
static void __cdecl second_clock(void* cpu){if(active()){guest_return(cpu);return;}clock_original(cpu);}
static void __cdecl second_fade(void* cpu){if(active()){guest_return(cpu);return;}fade_original(cpu);}
// The limiter asks the field loop to skip drawing a tick it considers late.
// At 60 ticks every tick is drawn; a late tick only delays the next one.
static void (__cdecl *limiter_original)(void*);
static unsigned skips_refused=0,late_total=0,late_frames=0;
// The game's limiter sleeps in whole milliseconds, which cannot hold a
// 16.7 ms tick. While the experiment is active it is replaced by a
// high-resolution wait; every tick is drawn.
static double span_logic=0,span_swap=0,span_hook=0,limiter_exit=0,swap_entry=0;
struct SwapExit{~SwapExit(){if(test&&swap_entry>0)span_hook+=now()-swap_entry;}};static unsigned spans=0;
static HANDLE pace_timer=nullptr;static double deadline=0,last_tick=0;
static constexpr Edition frame_ms={0x1a78be0,0x1f7eb50};
// The game's own presentation waits for the desktop compositor before every
// swap (SDL's DwmFlush). Together with the pacer below that is two waits per
// tick, and on a display that is not 60 Hz it rounds every tick up to the
// next refresh. While this module paces the loop the compositor wait is
// skipped; on a 60 Hz display it is kept and is itself the pace.
static constexpr Edition compositor_flush_rva={0x1c94ed8,0x1ca6a18};
static HRESULT (WINAPI *compositor_flush_original)()=nullptr;
static double paced_at=0;static unsigned flushes_skipped=0;
static HRESULT WINAPI compositor_flush(){
    if(paced_at>0&&now()-paced_at<.1){++flushes_skipped;return 0;}
    return compositor_flush_original?compositor_flush_original():0;
}
static void own_compositor_flush(){
    auto slot=(void**)((BYTE*)engine+compositor_flush_rva);
    if(!readable(slot,4)||!*slot||*slot==(void*)compositor_flush)return;
    DWORD protect,ignored;
    if(!VirtualProtect(slot,4,PAGE_READWRITE,&protect))return;
    compositor_flush_original=(HRESULT(WINAPI*)())*slot;*slot=(void*)compositor_flush;
    VirtualProtect(slot,4,protect,&ignored);
}
static double wait_frame(double rate){
    if(!pace_timer)pace_timer=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_MODIFY_STATE|SYNCHRONIZE);
    double period=1./rate;
    double time=now();
    if(swap_entry>0){span_swap+=time-swap_entry;++spans;}
    if(deadline<=0||time-deadline>.1)deadline=time;
    deadline+=period;
    if(time>deadline){++skips_refused;++late_total;++late_frames;deadline=std::max(deadline,time-period);}
    else if(pace_timer){
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)std::max(1.,std::ceil((deadline-time)*1e7));
        if(SetWaitableTimer(pace_timer,&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(pace_timer,INFINITE);
        time=now();
    }
    limiter_exit=time;paced_at=time;
    return time;
}
// The game's own speed-up (three times as fast, on the left stick's button) lives in the limiter this
// module replaces: there the tick's length is divided by 3 and a tick that comes late is not drawn.
// While it is on, fields and the world map are lent back to that limiter (lend(), asked where each
// frame ends): three times the game's own ticks, where 60 would need six times as many. A battle
// stays here: each of its ticks, a third as long, is shown in one frame (engine_battle.h).
static constexpr Edition booster_object_rva={0x178b684,0x179d1bc};
static bool boosted(){
    if(!test)return false;
    auto slot=(BYTE**)((BYTE*)engine+booster_object_rva);
    if(!readable(slot,4)||!*slot||!readable(*slot+0x4b4,2)||!readable(*slot+0x12f4,4))return false;
    const BYTE* object=*slot;
    return object[0x4b5]&&!object[0x4b4]&&!((*(const uint32_t*)(object+0x12f4)>>3)&1);
}
static void pace(void* cpu,double rate=60.){
    const double time=wait_frame(rate);
    // Milliseconds since the previous tick, as the original limiter reports.
    if(double* elapsed=(double*)native_pose::writable_guest(frame_ms,8))*elapsed=last_tick>0?std::min(100.,(time-last_tick)*1000.):1000./60;
    last_tick=time;limiter_exit=time;paced_at=time;
    *(uint32_t*)cpu=0;guest_return(cpu);
}
static unsigned loop_ticks[4]{};
static void enter(Loop which,unsigned divisor){
    if(loop!=which){loop=which;phase=0;}
    ++phase;sub=divisor>1?phase%divisor:0;++loop_ticks[which];
}
static void __cdecl limiter(void* cpu){
    if(!active()||stage<3){limiter_original(cpu);deadline=0;return;}
    pace(cpu);
}
#include "train_motion.h"
// World-map systems that keep their original 30 Hz cadence: they run on the
// original tick only. None of them draws a picture.
namespace sites {
struct Gate {Edition call,target;bool silent=false;};   // silent: a skipped call reports 0
static const Gate world_gates[]={
    {{0x8bd10a,0x8f7b8e},{0x8d3720,0x90dd60}}, // 545480: roaming map objects
    {{0x8bd7ad,0x8f8236},{0x8f68e0,0x9304a0}}, // 54DAD0
    {{0x8bd82e,0x8f82b7},{0x90eb70,0x948130}}, // 5531F0: animated textures
    {{0x8bec3e,0x8f96aa},{0xd76320,0xdfaee0}}, // 6519D0: steps walked (step counters)
    // 541C80: the random-battle draw, on foot and in a vehicle. It reports a battle, which starts once.
    {{0x8bdde4,0x8f886c},{0x8c50f0,0x8ff850},true},
    {{0x8c296b,0x8fd256},{0x8c50f0,0x8ff850},true},
};
static void (__cdecl *original[std::size(world_gates)])(void*);static uint32_t last_result[std::size(world_gates)];
template<int N> static void __cdecl hook(void* cpu){
    // Reuse continuous results on inserted ticks. An encounter fires only once.
    if(sub&&loop==world_loop&&world_stage_now()>=2&&!(world_test&1)){
        if constexpr(N==0)if(train::enabled)train::between(cpu);
        *(uint32_t*)cpu=world_gates[N].silent?0:last_result[N];guest_return(cpu);return;
    }
    if constexpr(N==0){
        if(train::enabled){
            const bool captured=train::same_train()&&train::start.read(train::cars);
            original[N](cpu);last_result[N]=*(uint32_t*)cpu;
            train::after_route(cpu,captured);
            return;
        }
    }
    original[N](cpu);last_result[N]=*(uint32_t*)cpu;
}
static void (__cdecl *const hooks[])(void*)={hook<0>,hook<1>,hook<2>,hook<3>,hook<4>,hook<5>};
static_assert(std::size(hooks)==std::size(world_gates));
static unsigned gates_added=0;
static void add_gates(){
    auto base_address=(BYTE*)engine;
    for(size_t n=0;n<std::size(world_gates);++n){
        BYTE* at=base_address+world_gates[n].call;int32_t rel;DWORD protect,ignored;
        if(!readable(at,5)||*at!=0xe8)continue;
        memcpy(&rel,at+1,4);
        if(at+5+rel!=base_address+world_gates[n].target||!VirtualProtect(at,5,PAGE_EXECUTE_READWRITE,&protect))continue;
        original[n]=(void(__cdecl*)(void*))(base_address+world_gates[n].target);
        const uint32_t displacement=(uintptr_t)hooks[n]-(uintptr_t)(at+5);
        memcpy(at+1,&displacement,4);FlushInstructionCache(GetCurrentProcess(),at,5);
        VirtualProtect(at,5,protect,&ignored);++gates_added;
    }
}
}
// A value the engine advances by a whole original tick. After the engine's
// own update the value keeps only 1/divisor of that advance (the remainder is
// carried), so N ticks at 60 Hz cover what one original tick covered.
// wrap: modulus of an angle (0 for plain numbers). limit: a larger change is
// a jump (warp, wrap of the map) and is kept whole.
struct Scaled {Edition address;int size,wrap,limit;int remainder=0;int64_t old=0;bool have=false;};
static int64_t read_value(const Scaled& v,bool& ok){
    if(v.size==2){int16_t x=0;ok=native_pose::fetch(v.address,&x,2);return x;}
    int32_t x=0;ok=native_pose::fetch(v.address,&x,4);return x;
}
template<size_t N> static void remember(Scaled (&list)[N]){for(auto& v:list)v.old=read_value(v,v.have);}
template<size_t N> static void scale(Scaled (&list)[N],int divisor,int skip=0){
    int index=-1;
    for(auto& v:list){
        ++index;
        if(!v.have||(skip>>index&1))continue;
        bool ok=false;const int64_t now_value=read_value(v,ok);if(!ok)continue;
        int64_t delta=now_value-v.old;
        if(v.wrap)delta=((delta%v.wrap)+v.wrap+v.wrap/2)%v.wrap-v.wrap/2;
        if(!delta)continue;
        if(std::llabs(delta)>v.limit){v.remainder=0;continue;}
        const int64_t total=delta+v.remainder;
        int64_t part=total/divisor;if(total%divisor<0)--part;
        v.remainder=(int)(total-part*divisor);
        int64_t result=v.old+part;
        if(v.wrap)result=((result%v.wrap)+v.wrap)%v.wrap;
        if(v.size==2){if(auto to=(int16_t*)native_pose::writable_guest(v.address,2))*to=(int16_t)result;}
        else if(auto to=(int32_t*)native_pose::writable_guest(v.address,4))*to=(int32_t)result;
    }
}
// World map: the walker's position and heading, the camera, the walk cycle.
static Scaled world_values[]={
    {{0x203ee80,0x2542f60},4,0,4096},{{0x203ee84,0x2542f64},4,0,4096},{{0x203ee88,0x2542f68},4,0,1024},
    {{0x203fe52,0x2543f32},2,4096,1024},{{0x203ed02,0x2542de2},2,4096,1024},
    // 203ED00 (the camera's tilt) is not scaled here: the engine has already built the view from
    // the whole step, and half of one showed a frame of smeared ground. tilt_rate halves its steps.
    {{0x203fe3a,0x2543f1a},2,0,512},{{0x203fe3c,0x2543f1c},4,0,2048},
};
static ModelClock world_clocks[32];
static unsigned world_ticks=0;
// Party vehicle selected by WORLDMAPJUMP, not a nearby object's model or
// the atlas selector. The engine tests 16..22 at EFIGS 8E6297 / JP 92026E.
// The ride leaving Timber (bvtr_1) selects vehicle 20, rail 4.
static constexpr Edition world_vehicle={0x20409e0,0x2544ac0};
static bool train_ride=false;
static int world_stage_now(){return train_ride&&!train::enabled?0:world_stage;}
static void (__cdecl *world_update_original)(void*);
// The camera of the world map leans down while the walker is on some kinds of ground and comes back
// up afterwards: 6 units a tick down, 4 a tick up, the way up held back for 60 ticks. Those are counts
// of ticks, so at 60 ticks a second the camera went down and up twice as fast as in the game (the
// view is built from the tilt inside the update, so halving it afterwards smeared a frame). While
// the world map runs at 60 the steps in the engine's own code are halved and the wait doubled.
// The same for the change of view on a button or on boarding (tilt 16 a tick, distance 8, height 128
// and the pull-back 512 a tick, each up to a mark it then lands on, never nearer than a step) and
// for the tilt that follows the airship (32 a tick).
struct TiltSite {Edition rva;BYTE expect[4];int at;BYTE slow;};
static const TiltSite tilt_sites[]={
    {{0x924f9c,0x95e63e},{0x66,0x83,0xc0,0x04},3,2},{{0x924fce,0x95e670},{0x66,0x83,0xe8,0x06},3,3},{{0x9250e6,0x95e788},{0x66,0x83,0xe8,0x06},3,3},
    {{0x925050,0x95e6f2},{0x6a,0x3c,0x68,0xe0},1,0x78},{{0x9250c8,0x95e76a},{0x6a,0x3c,0x68,0xe0},1,0x78},
    {{0x928d30,0x962253},{0x66,0x83,0xe8,0x10},3,0x08},{{0x928d64,0x962287},{0x66,0x83,0xc0,0x10},3,0x08},
    {{0x928322,0x96184f},{0x83,0x46,0x08,0xf8},3,0xfc},{{0x92834f,0x96187c},{0x83,0x46,0x08,0x08},3,0x04},
    {{0x9283aa,0x9618d7},{0xc7,0x46,0x0c,0x80},3,0x40},
    {{0x928e4f,0x962365},{0xbf,0x00,0x02,0x00},2,0x01},{{0x928e60,0x962376},{0x30,0x00,0xfe,0xff},2,0xff},
    {{0x9265e4,0x95fc76},{0x66,0x83,0xc0,0x20},3,0x10},{{0x926675,0x95fd07},{0x66,0x83,0xe8,0x20},3,0x10},
};
static constexpr Edition tilt_wait={0x204dae0,0x2551bc0};   // what is left of the wait, in the units pushed above
static int tilt_state=-1;   // -1 not looked at, 0 the game's own steps, 1 halved, -2 not the code expected
static void tilt_rate(bool halved){
    if(tilt_state==-2||tilt_state==(halved?1:0))return;
    auto base_address=(BYTE*)engine;
    if(tilt_state==-1){
        for(const auto& site:tilt_sites)if(!readable(base_address+site.rva,4)||memcmp(base_address+site.rva,site.expect,site.expect[0]==0x6a?3:4)){tilt_state=-2;log("world camera: tilt steps not found, left as they are\n");return;}
        tilt_state=0;if(!halved)return;
    }
    for(const auto& site:tilt_sites){
        BYTE* at=base_address+site.rva+site.at;DWORD protect,ignored;
        if(!VirtualProtect(at,1,PAGE_EXECUTE_READWRITE,&protect))continue;
        *at=halved?site.slow:site.expect[site.at];FlushInstructionCache(GetCurrentProcess(),at,1);VirtualProtect(at,1,protect,&ignored);
    }
    // A wait already running was counted in the other rate's ticks.
    if(auto left=(int32_t*)native_pose::writable_guest(tilt_wait,4))if(*left>0)*left=halved?*left*2:*left/2;
    tilt_state=halved?1:0;
    log(halved?"world camera: tilt at the game's own speed while the engine runs at 60\n":"world camera: tilt steps as the game has them\n");
}
static void __cdecl world_update(void* cpu){
    const int effective=world_stage_now();
    tilt_rate(effective>=2);
    world_camera::step(effective>=2?60:30);
    if(effective<2){world_update_original(cpu);return;}
    remember(world_values);remember_models(world_models,world_clocks);
    if(train::enabled)train::begin();
    world_update_original(cpu);
    if(train::enabled)train::finish();
    // The first three entries are the absolute anchor of the followed car.
    if(!(world_test&4))scale(world_values,2,(world_test>>5)|(train::enabled?7:0));
    if(!(world_test&8))scale_models(world_models,world_clocks,2);
}
// The world map times its small animations with the engine's frame counter
// (guest 4022C0). It sees the counter advance once per original tick.
static void (__cdecl *world_frames_original)(void*);
static uint32_t world_frames_held=0;
static void __cdecl world_frames(void* cpu){
    world_frames_original(cpu);
    if(world_stage_now()<2||loop!=world_loop||(world_test&2)){world_frames_held=0;return;}
    if(sub)++world_frames_held;
    *(uint32_t*)cpu-=world_frames_held;
}
static void (__cdecl *world_limiter_original)(void*);
static void (__cdecl *battle_limiter_original)(void*);
static void (__cdecl *world_clock_original)(void*);
static void (__cdecl *battle_clock_original[3])(void*);
static void __cdecl world_limiter(void* cpu){
    const int effective=world_stage_now();
    enter(world_loop,effective?2:1);++world_ticks;
    if(!effective){world_limiter_original(cpu);deadline=0;return;}
    pace(cpu);
}
#include "engine_battle.h"
// While the swirl is paced here, the game's own waits are skipped.
static bool swirl_now(){return battle_stage>=2&&encounter::stepped_at>0&&now()-encounter::stepped_at<.2;}
static constexpr int card_game_mode=8;
static void __cdecl battle_limiter(void* cpu){
    enter(battle_loop,battle_stage==1?4:1);
    // Triple Triad runs on this loop too. It keeps the game's own limiter, which already shows
    // sixty frames a second there.
    if(!battle_stage||game_mode()==card_game_mode){battle_limiter_original(cpu);deadline=0;return;}
    if(battle_stage>=2){
        // The draw hook paced this tick's four frames; a tick that drew
        // nothing still lasts as long.
        if(!battle::drew){
            // Nothing was drawn (a battle loading): the picture already shown fills the other frames.
            if(boosted())wait_frame(45.);
            else{const int frames=battle::most_frames();for(int k=1;k<frames;++k){wait_frame(15.*frames);repeat_idle_frame();}wait_frame(15.*frames);}
        }
        battle::drew=false;
        if(double* elapsed=(double*)native_pose::writable_guest(frame_ms,8))*elapsed=boosted()?1000./45:1000./15;
        last_tick=now();*(uint32_t*)cpu=0;guest_return(cpu);return;
    }
    pace(cpu);
}
// The second clock call precedes the world update. Choose one cadence for
// the clock, roaming objects, pose, camera and limiter together.
static void __cdecl world_clock(void* cpu){
    int32_t vehicle_id=0;
    // The 3x booster can hand the limiter back during presentation. Keep
    // the ride latched through that handoff until the vehicle changes.
    const bool ride=!fixed&&world_rate==60&&native_pose::fetch(world_vehicle,&vehicle_id,sizeof(vehicle_id))&&
        vehicle_id>=16&&vehicle_id<=22;
    train::Cars cars;
    const bool smooth=ride&&world_stage==2&&sites::original[0]&&train::project&&
        train::valid_cpu(cpu)&&train::read_cars(cars);
    if(ride!=train_ride||smooth!=train::enabled||(smooth&&!(cars==train::cars))){
        train_ride=ride;
        train::enabled=smooth;train::cars=cars;train::ready=false;
        if(loop==world_loop)phase=sub=0;
        world_frames_held=0;
        for(auto& v:world_values){v.remainder=0;v.have=false;}
        for(auto& c:world_clocks)c={};
        deadline=last_tick=paced_at=0;
        log(!ride?"world train: returned to selected world timing\n":
            smooth?"world train: 60 FPS with native rail timing\n":"world train: using native ride timing\n");
    }
    if(world_stage_now()){guest_return(cpu);return;}
    world_clock_original(cpu);
}
template<int N> static void __cdecl battle_clock(void* cpu){if(battle_stage==1){guest_return(cpu);return;}battle_clock_original[N](cpu);}
#include "battle_cheats.h"
static bool install(){
    const Site jp_player{0x295d40,0x29c400,player,&player_original};
    const EditionSite sites[]={
        {{0x289e99,0x295783},{0x863820,0x89de00},entities,&entities_original},
        {{0x29246e,0x29dfea},{0x29fa80,0x2abfb0},field_encounter,&field_encounter_original},
        {{0x2713cd,0x27bcad},{0x271960,0x27c2b0},second_clock,&clock_original},
        {{0x271575,0x27be55},{0x27a3e0,0x285980},second_fade,&fade_original},
        {{0x87ceb6,0x8b7456},{0x88aab0,0x8c5060},pose,&pose_original},
        {{0x2717f6,0x27c0d6},{0x78bf0,0x727f0},limiter,&limiter_original},
        {{0x8baa9b,0x8f558e},{0x78bf0,0x727f0},world_limiter,&world_limiter_original},
        {{0x8ba89d,0x8f5391},{0x8bcb70,0x8f75e0},world_update,&world_update_original},
        {{0xd76e4c,0xdfb9fc},{0xd7f760,0xe04310},world_pose,&world_pose_original},
        {{0x929d71,0x96320a},{0x78c40,0x72770},world_frames,&world_frames_original},
        {{0x8ba7eb,0x8f52df},{0x271960,0x27c2b0},world_clock,&world_clock_original},
        {{0x2a2565,0x2aeaa5},{0x78bf0,0x727f0},battle_limiter,&battle_limiter_original},
        {{0x2a2025,0x2ae565},{0x271960,0x27c2b0},battle_clock<0>,&battle_clock_original[0]},
        {{0x2a202f,0x2ae56f},{0x271960,0x27c2b0},battle_clock<1>,&battle_clock_original[1]},
        {{0x2a2039,0x2ae579},{0x271960,0x27c2b0},battle_clock<2>,&battle_clock_original[2]},
        {{0x7dc980,0x816eb0},{0x7dd150,0x817680},battle::actor_draw,&battle::actor_draw_original},
        {{0x7d30c0,0x80d5f0},{0x220650,0x2212d0},battle::draw,&battle::draw_original},
        {{0x92ac9b,0x96409b},{0x92add0,0x9641d0},encounter::step<0>,&encounter::original[0]},
        {{0x92ac78,0x964078},{0x92cb90,0x965f90},encounter::step<1>,&encounter::original[1]},
        {{0x92b343,0x964743},{0x92b620,0x964a20},encounter::spin,&encounter::spin_original},
        {{0x92b20c,0x96460c},{0x92bfb0,0x9653b0},encounter::wipe,&encounter::wipe_original},
        {{0x92d148,0x966548},{0x92d1c0,0x9665c0},encounter::flash,&encounter::flash_original},
        {{0x92cdce,0x9661ce},{0x101d90,0x102ab0},encounter::color,&encounter::color_original},
    };
    auto base_address=(BYTE*)engine;
    const auto matches=[&](const auto& site){
        BYTE* at=base_address+site.call;int32_t rel;
        if(!readable(at,5)||*at!=0xe8)return false;
        memcpy(&rel,at+1,4);
        return at+5+rel==base_address+site.target;
    };
    for(const auto& site:sites)if(!matches(site))return false;
    if(efigs()){
        for(const auto& site:field_movement::sites)if(!matches(site))return false;
        for(const auto& site:field_dialogue::sites)if(!matches(site))return false;
    }else if(!matches(jp_player))return false;
    const auto redirect=[&](const auto& site){
        BYTE* at=base_address+site.call;DWORD protect,ignored;
        *site.original=reinterpret_cast<decltype(site.hook)>(base_address+site.target);
        if(!VirtualProtect(at,5,PAGE_EXECUTE_READWRITE,&protect))return false;
        const uint32_t displacement=(uintptr_t)site.hook-(uintptr_t)(at+5);
        memcpy(at+1,&displacement,4);FlushInstructionCache(GetCurrentProcess(),at,5);
        VirtualProtect(at,5,protect,&ignored);
        return true;
    };
    for(const auto& site:sites)if(!redirect(site))return false;
    // An unknown train projector or camera call keeps native ride timing
    // without disabling the rest of the frame-rate option.
    const auto projection=train::projection_site();
    if(matches(projection)&&matches(train::fraction_site)&&redirect(train::fraction_site))
        train::project=reinterpret_cast<decltype(train::project)>(base_address+projection.target);
    if(efigs()){
        for(const auto& site:field_movement::sites)if(!redirect(site))return false;
        for(const auto& site:field_dialogue::sites)if(!redirect(site))return false;
        // The two optional motion samples can fail independently. An
        // unknown call keeps the original steering or contact behavior.
        field_contact::installed=matches(field_contact::site)&&redirect(field_contact::site);
        field_steering::installed=matches(field_steering::site)&&redirect(field_steering::site);
        if(!field_contact::installed)log("field motion: contact sampling unavailable\n");
        if(!field_steering::installed)log("field motion: native steering only\n");
        // All three or none: the path and both axes belong to the same decision.
        world_steering::installed=true;
        for(const auto& site:world_steering::sites)world_steering::installed&=matches(site);
        if(world_steering::installed)for(const auto& site:world_steering::sites)redirect(site);
        else log("world map: native steering only\n");
        // The camera needs both: where the view is built, and the walking code that says it is on foot.
        world_camera::installed=world_steering::installed&&matches(world_camera::site)&&redirect(world_camera::site);
        if(!world_camera::installed)log("world map: the camera stays the game's own\n");
        // Each cheat needs only its own call; one that is not where it is expected stays off.
        const auto cheat=[&](retro_panel::Row id,const Site& site,const char* failure){
            const bool ready=matches(site)&&redirect(site);
            retro_panel::cheat_ready[id-retro_panel::Draw100]=ready;
            if(!ready)log(failure);
        };
        cheat(retro_panel::Draw100,battle_cheats::draw_site,"cheats: Draw up to 100 unavailable\n");
        cheat(retro_panel::GfAp,battle_cheats::ap_site,"cheats: GF AP multiplier unavailable\n");
    }else if(!redirect(jp_player))return false;
    native_pose::stage_observer=battle::stage_seen;
    // Every call of the engine's mesh routine except the stage's own, which
    // native_capture.h owns.
    {auto dos=(const IMAGE_DOS_HEADER*)base_address;auto nt=(const IMAGE_NT_HEADERS32*)(base_address+dos->e_lfanew);
        auto section=IMAGE_FIRST_SECTION(nt);unsigned found=0;
        for(unsigned n=0;n<nt->FileHeader.NumberOfSections;++n,++section){
            if(!(section->Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;
            BYTE* code=base_address+section->VirtualAddress;const size_t size=section->Misc.VirtualSize;
            for(size_t i=0;i+5<=size;++i){
                if(code[i]!=0xe8)continue;
                int32_t rel;memcpy(&rel,code+i+1,4);
                if(code+i+5+rel!=base_address+battle::mesh_rva||section->VirtualAddress+i==engine_layout->stage_call)continue;
                DWORD protect,ignored;
                if(!VirtualProtect(code+i,5,PAGE_EXECUTE_READWRITE,&protect))continue;
                const uint32_t displacement=(uintptr_t)battle::mesh-(uintptr_t)(code+i+5);
                memcpy(code+i+1,&displacement,4);VirtualProtect(code+i,5,protect,&ignored);++found;i+=4;
            }
        }
        FlushInstructionCache(GetCurrentProcess(),nullptr,0);
        (void)found;}
    return true;
}
// The frame-rate option of the menu: 60 runs the engine itself at 60 in the field, on the world
// map and in battle; 30 leaves the field and the world map to the game, which runs them at 30
// already, and shows each tick of a battle in two frames; Original leaves every loop to the game. A marker file
// FF8_geometry_engine60.enabled ("stage world battle [test]") fixes the stages for testing.
static bool stats=false;
static bool lent=false;
static void apply(){
    const bool full=field_rate==60&&!lent;
    if(full!=(stage>=3)){
        reset_field_animation();
        field_dialogue::clear();
        std::fill_n(script_after,32,ScriptPose{});
    }
    stage=full?3:0;world_stage=world_rate==60&&!lent?2:0;battle_stage=battle_rate?2:0;
}
// Each kind of scene has its own loop, and each loop looks only at its own stage.
static void select(int in_field,int in_world,int in_battle){
    if(!test||fixed)return;
    field_rate=in_field;world_rate=in_world;
    if(battle_rate!=in_battle){battle_rate=in_battle;battle::frames_per_tick=battle::most_frames();}
    apply();
}
static void select(int fps){select(fps,fps,fps);}
// The game's speed-up went on or off; true when that changed who paces fields and the world map.
static bool lend(bool on){
    if(!test||fixed||lent==on)return false;
    lent=on;apply();
    log(on?"engine pace: the game's speed-up is on, its own limiter paces fields and the world map\n":"engine pace: the game's speed-up is off\n");
    return field_rate==60||world_rate==60;
}
static void load(){
    test=engine!=nullptr;
    stats=GetFileAttributesA("FF8_geometry_engine60_stats.enabled")!=INVALID_FILE_ATTRIBUTES;
    HANDLE file=CreateFileA("FF8_geometry_engine60.enabled",GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(file!=INVALID_HANDLE_VALUE){
        char text[32]{};DWORD got=0;ReadFile(file,text,31,&got,nullptr);CloseHandle(file);
        fixed=true;stage=1;if(got)sscanf(text,"%d %d %d %d",&stage,&world_stage,&battle_stage,&world_test);
    }
    const bool hooks=test&&install();
    if(!hooks){test=false;stage=world_stage=battle_stage=0;}
    if(hooks)sites::add_gates();
    char line[128];snprintf(line,sizeof(line),"Engine rate: %s%s\n",hooks?"available":"not available",fixed?" (stages fixed by marker)":"");log(line);
}
static void observe_field_tick(int mode,uint32_t frames){
    // The field loop is the only writer of this counter.
    const bool was_field=field;
    // If entities already ran on the new clock, their steps are current.
    if(clock_restarted(swap_frames,frames)&&clock_restarted(entity_frame,frames))discard_field_steps();
    field=stage>=1&&mode==1&&frames!=swap_frames;swap_frames=frames;
    if(was_field&&!field)finish_steps(StepPass::pause);
    if(!field){field_dialogue::clear();reset_field_animation();}
}
static void tick(int mode,double time){
    if(!test||!engine)return;
    own_compositor_flush();
    if(stats){static std::unordered_map<int,int> seen;if(seen[mode]<2){++seen[mode];void* frames[24];const USHORT n=RtlCaptureStackBackTrace(0,24,frames,nullptr);
        char line[400];int at=snprintf(line,sizeof(line),"engine swap trace mode %d:",mode);
        for(USHORT i=0;i<n&&at<380;++i){const uintptr_t a=(uintptr_t)frames[i],b=(uintptr_t)engine;
            at+=snprintf(line+at,sizeof(line)-at,a>=b&&a<b+engine_layout->image_size?" E+%x":" %x",(unsigned)(a>=b&&a<b+engine_layout->image_size?a-b:a));}
        snprintf(line+at,sizeof(line)-at,"\n");log(line);}}
    if(stats){static double since=0;static unsigned count=0;static int last_mode=-1;++count;
        if(time-since>=1.||mode!=last_mode){
            if(since>0&&time>since){char line[200];snprintf(line,sizeof(line),"engine mode %d presented %.1f/s over %.2f s | loop ticks field %u world %u battle %u late %u flushes skipped %u\n",last_mode,count/(time-since),time-since,loop_ticks[1],loop_ticks[2],loop_ticks[3],late_total,flushes_skipped);log(line);}
            if(encounter::frames){char e[80];snprintf(e,sizeof(e),"engine encounter frames %u step %u\n",encounter::frames,encounter::count);log(e);encounter::frames=0;}
            if(battle_stage>=2&&(battle::stat_ticks||battle::stat_seen)){char b[300];battle::report(b,sizeof(b));log(b);}
            late_total=0;flushes_skipped=0;
            loop_ticks[1]=loop_ticks[2]=loop_ticks[3]=0;
            since=time;count=0;last_mode=mode;}}
    swap_entry=time;if(limiter_exit>0)span_logic+=time-limiter_exit;
    BYTE* state=*(BYTE**)((BYTE*)engine+state_rva);
    if(!state||!readable(state+0xbe8,16))return;
    if(stats){static int last=-99;static uint32_t last_main=0;const uint32_t* h=(const uint32_t*)(state+0xb4c);
        if(mode!=last||h[2]!=last_main){last=mode;last_main=h[2];char line[160];snprintf(line,sizeof(line),"engine handlers mode %d: %x %x %x %x %x %x %x\n",mode,h[0],h[1],h[2],h[3],h[4],h[5],h[6]);log(line);}}
    double& interval=*(double*)(state+0xbe8);
    uint32_t frames=swap_frames;native_pose::fetch(field_frames,&frames,4);
    observe_field_tick(mode,frames);
    if(interval!=written){
        base=interval;
        if(stats&&logged<6){++logged;char line[128];snprintf(line,sizeof(line),"engine interval %.0f mode %d\n",interval,mode);log(line);}
    }
    // Stage 4 (diagnostic): no vertical sync while the engine paces itself.
    static bool sync_off=false;
    if(stage>=4&&(uintptr_t)set_interval>3&&(uintptr_t)set_interval!=UINTPTR_MAX&&sync_off!=field){
        sync_off=field;set_interval(field?0:saved_interval);
    }
    if(stats){static int last=-99;if(mode!=last){last=mode;char line[128];snprintf(line,sizeof(line),"engine interval %.0f written %.0f mode %d\n",interval,written,mode);log(line);}}
    if(field&&base>0){written=base*.5;interval=written;}
    else if(interval==written&&base>0){interval=base;written=0;}
    if(!stats)return;
    // Distance walked by the player, in the engine's 20.12 units.
    uint32_t list=0;int16_t index=0;int32_t pos[3]{};
    if(mode==1&&native_pose::fetch(others,&list,4)&&list&&native_pose::fetch(player_index,&index,2)&&index>=0&&index<32&&
       native_pose::fetch(list+index*0x264+0x190,pos,12)){
        if(have_pos){double d=0;for(int i=0;i<3;++i){double v=(pos[i]-last_pos[i])/4096.;d+=v*v;}
            d=std::sqrt(d);if(d<64)travelled+=d;}
        memcpy(last_pos,pos,12);have_pos=true;
    } else have_pos=false;
    if(time-last_log>=1.){
        if(mode==1&&last_log>0){
            uint16_t anim=0,anim_speed=0,move_speed=0;
            if(list){native_pose::fetch(list+index*0x264+0x206,&anim,2);native_pose::fetch(list+index*0x264+0x208,&anim_speed,2);
                native_pose::fetch(list+index*0x264+0x1fe,&move_speed,2);}
            char spans_line[120];snprintf(spans_line,sizeof(spans_line),"engine tick split: limiter exit to swap %.2f ms | swap to limiter %.2f ms (swap hook %.2f)\n",spans?span_logic*1000/spans:0.,spans?span_swap*1000/spans:0.,spans?span_hook*1000/spans:0.);log(spans_line);
            char line[200];snprintf(line,sizeof(line),"engine field ticks %.1f/s | scripts ran %u skipped %u blends %u/%u script halves %u late %u | walked %.1f units/s | move speed %d anim %d step %d\n",
                (frames-last_frames)/(time-last_log),ran,skipped,blended,blend_skips,script_halves,skips_refused,travelled/(time-last_log),(int16_t)move_speed,(int16_t)anim,(int16_t)anim_speed);log(line);
        }
        span_logic=span_swap=span_hook=0;spans=0;
        last_frames=frames;last_log=time;travelled=0;ran=skipped=blended=blend_skips=skips_refused=script_halves=0;
    }
}
}
