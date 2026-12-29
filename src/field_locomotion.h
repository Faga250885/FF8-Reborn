#pragma once
// Included inside engine_rate. Blend the field player's starts and stops
// after sampling the current keyframe and preserve stride during brief contact.
namespace field_locomotion {
static unsigned transitions=0,samples=0;
static constexpr unsigned duration=6; // 100 ms, independent of clip speed
static constexpr unsigned gait_duration=4; // keep up with an already moving foot
using field_motion::Clip;
struct Sample : ActorClip {
    Clip clip;
    bool moving_clip()const{return clip==Clip::walk||clip==Clip::run;}
    int32_t xyz[3];
    uint32_t tick;
    uint16_t cursor,bones,dpad;
    bool direction;
    unsigned size()const{return 4+4*bones;}
    uint32_t address()const{return data+(cursor>>4)*size();}
    bool read(){
        using field_motion::read;
        uint32_t list=0;
        uint16_t player,id,keys;
        uint8_t lock;
        if(!read(field_motion::locked,lock)||lock||!read(player_index,player)||player>=entity_count(list)||
           !read(engine_layout->field,id)||!read_actor(list+player*field_motion::stride,id)||
           !read(field_frames,tick)||!read(field_motion::buttons,keys)||!read(actor+0x190,xyz))return false;
        // Some scripts animate the unlocked player during a message.
        if(!field_dialogue::no_open_windows())return false;
        dpad=keys&field_motion::directions;direction=dpad!=0;
        return read_pose();
    }
    bool read_pose(){
        BYTE header[0x80];int32_t tag;
        if(!field_motion::read(model,header)||(header[0x60]&1)||(header[0x72]&4))return false;
        memcpy(&tag,header,4);if(tag==-1)return false;
        clip=field_motion::classify(actor,header);
        memcpy(&data,header+8,4);memcpy(&length,header+12,2);memcpy(&bones,header+14,2);
        memcpy(&cursor,header+0x52,2);
        return data&&bones>=2&&bones<=max_bones&&length>=16&&cursor<length&&
               uint64_t(data)+((length+15u)>>4)*size()<=0x100000000ULL;
    }
    // Limb and turn histories can reset independently. Reject a discontinuity
    // in any axis, but only planar movement counts as a step.
    bool continuous_from(const Sample& prior,bool& moved)const{
        const unsigned elapsed=tick-prior.tick;
        if(!prior.model||!same_actor(prior)||bones!=prior.bones||elapsed>1)return false;
        constexpr int64_t limit=64*4096;
        int64_t planar_squared=0;
        for(int i=0;i<3;++i){
            const int64_t delta=int64_t(xyz[i])-prior.xyz[i];
            if(delta>=limit||delta<=-limit||(!elapsed&&delta))return false;
            if(i<2)planar_squared+=delta*delta;
        }
        if(planar_squared>=limit*limit)return false;
        moved=planar_squared>0;
        return true;
    }
    // The native builder processes the whole table in one call. Editing any
    // part of a shared clip would also change an NPC's pose on this tick.
    bool exclusive()const{
        uint32_t table[32];
        if(!field_motion::read(models,table)||table[slot]!=model)return false;
        const uint64_t stop=uint64_t(data)+((length+15u)>>4)*size();
        for(unsigned i=0;i<std::size(table);++i){
            if(i==slot||!table[i])continue;
            struct {int32_t active;uint32_t unused,data;uint16_t length,bones;} clip;
            if(!field_motion::read(table[i],clip))return false;
            if(clip.active==-1||!clip.data||!clip.length)continue;
            const auto end=uint64_t(clip.data)+((clip.length+15u)>>4)*(4+4*clip.bones);
            if(clip.data<stop&&data<end)return false;
        }
        return true;
    }
};
#include "field_stride.h"
#include "field_gait.h"
struct History {
    Stride stride;
    Sample prior;
    bool moved,movement_changed,pending_steer;
    unsigned age,limit;
    BYTE displayed[keyframe_bytes],source[keyframe_bytes];
    field_rotation::Quaternion arc[max_bones-1];
};
static History history{};

// An integral pose (including single-frame idle) needs its own backup.
// Fractional poses already have one containing the unmodified keyframe.
static bool apply(const Sample& s,const BYTE* target,BYTE* displayed,PosePatches& patches){
    if(!s.exclusive())return false;
    const uint32_t at=s.address();
    const unsigned size=s.size(),first=std::min(size,4096u-(at&4095));
    if(!native_pose::writable_guest(at,first)||
       (first<size&&!native_pose::writable_guest(at+first,size-first)))return false;
    bool saved=false;
    for(unsigned i=0;i<patches.count;++i){
        const auto& p=patches.entries[i];
        if(p.address==at&&p.size==size)saved=true;
        else if(p.address<uint64_t(at)+size&&at<uint64_t(p.address)+p.size)return false;
    }
    if(!saved){
        if(patches.count>=std::size(patches.entries))return false;
        auto& p=patches.entries[patches.count++];
        p.address=at;p.size=size;memcpy(p.bytes,target,size);
    }
    // Keep the current key's metadata even when reusing the previous
    // stride's local offset and joint angles during contact.
    memcpy(displayed+6,target+6,2);
    for(unsigned i=11;i<size;i+=4)displayed[i]=(displayed[i]&63)|(target[i]&192);
    return store(at,displayed,size);
}
#include "field_followers.h"
static void reset(){history.prior.model=0;followers.clear();}
// Blend whole local rotations from the last displayed pose to the live
// target. Keep the root and the two upper bits of every target joint.
static void ease(const Sample& s,const BYTE* target,bool start){
    auto& h=history;
    if(start)memcpy(h.source,h.displayed,s.size());
    const double t=double(h.age)/h.limit,weight=t*t*(3-2*t);
    for(unsigned bone=2;bone<=s.bones;++bone){
        const unsigned i=4*bone;
        field_rotation::between(h.displayed+i,h.source+i,target+i,weight,
                                target[i+3],&h.arc[bone-2],start);
    }
}
static bool identify(Sample& s){
    return field_motion::animations_enabled()&&s.read()&&s.clip!=Clip::other&&Stride::playable(s);
}
static void prepare_player(PosePatches& patches,const Sample& s){
    BYTE target[keyframe_bytes];
    if(!native_pose::fetch(s.address(),target,s.size())){reset();return;}
    auto& h=history;
    const auto& p=h.prior;
    auto seed=[&](){
        followers.clear();
        h.prior=s;h.moved=h.movement_changed=h.pending_steer=false;h.age=0;
        h.stride.begin(s);memcpy(h.displayed,target,s.size());
    };
    bool moved;
    if(!s.continuous_from(p,moved)){
        // A new script can reuse the same actor inside the two-tick NPC
        // contact window. Keep only a probe from this first tick.
        if(field_contact::hit.tick!=s.tick)field_contact::reset();
        seed();return;
    }
    const bool same=s==p&&s.clip==p.clip;
    auto display=[&](){
        if(!apply(s,target,h.displayed,patches)){reset();return false;}
        return true;
    };
    if(s.tick==p.tick){
        if(!same||s.cursor!=p.cursor){seed();return;}
        if(h.age||h.stride.blocked||h.stride.shifted(s))display();
        return;
    }
    if(h.stride.pause(s,moved)){
        h.prior=s;
        display();return;
    }
    const bool paused=h.stride.blocked!=0;
    const bool changed=change_gait(h.stride,s,p,moved);
    const bool resumed=!changed&&h.stride.advance(s,p);
    const bool shifted=h.stride.shifted(s);
    // An idle frame during a short obstruction is part of the same stride.
    // Releasing input or staying blocked long enough produces one real stop.
    bool start=false;
    const bool movement_changed=moved!=h.moved;
    const bool steering_edge=s.direction!=p.direction&&s.direction!=moved;
    if(!resumed){
        if(paused||changed)start=true;
        else if(s.clip!=Clip::unknown&&p.clip!=Clip::unknown)
            start=!same&&s.moving_clip()!=p.moving_clip();
        else{
            // Legacy or ambiguous selectors. Allow one tick of skew between
            // a press, the first displacement and the new clip.
            const bool pending=h.pending_steer&&s.direction==p.direction&&s.direction!=moved;
            start=!same&&(movement_changed||h.movement_changed||steering_edge||pending);
        }
    }
    if(start){h.age=1;h.limit=changed?gait_duration:duration;}
    else if(!same&&!resumed)h.age=0;
    else if(h.age&&++h.age>=h.limit)h.age=0;
    h.prior=s;h.moved=moved;h.movement_changed=movement_changed;h.pending_steer=same&&steering_edge;
    BYTE gait[keyframe_bytes];
    if(shifted&&!h.stride.sample(s,patches,gait)){seed();return;}
    const BYTE* pose=shifted?gait:target;
    // These offsets are local to the pose. World position, collision and
    // the animation cursor always remain under the engine's control.
    memcpy(h.displayed,pose,6);
    if(h.age)ease(s,pose,start);
    else memcpy(h.displayed+8,pose+8,s.size()-8);
    if((h.age||shifted)&&display()&&h.age){++samples;if(start)++transitions;}
}
static void prepare(PosePatches& patches,const Sample& s){
    prepare_player(patches,s);
    if(history.prior.model)followers.prepare(patches,s);
}
}
