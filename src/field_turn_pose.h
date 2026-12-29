#pragma once
// Included inside engine_rate after field_locomotion. The field computes
// movement and interaction facing before this point. Change only the
// player's root rotation for the duration of the native pose builder.
namespace field_turn_pose {
using field_locomotion::Sample;
static unsigned blends=0;
struct History {
    Sample prior;
    int native,target,shown,age,duration,stick;
    bool steering,travelling;
};
static History history{};
static void reset(){history.prior.model=0;}

static int arc(int from,int to){return ((to-from+2048)&4095)-2048;}
static void advance(int target,bool moving){
    auto& h=history;
    // Fine stick updates pass straight through. A discrete turn starts
    // from the last visible yaw, even if a previous turn was incomplete.
    const int delta=arc(h.shown,target);
    const bool redirect=std::abs(arc(h.target,target))>=256;
    if(redirect||(moving&&h.duration&&!h.travelling)){
        // When the player starts moving partway through a stationary
        // turn, shorten the remaining arc without pushing its end back.
        const int n=moving?(std::abs(delta)<=1024?3:4):4+std::abs(delta)/768;
        h.duration=redirect?n:std::min(h.duration-h.age,n);
        h.travelling=moving;
        h.age=0;
    }
    h.target=target;
    if(!h.duration||!delta||(redirect&&std::abs(delta)<256)||h.age+1>=h.duration){
        h.shown=target;h.duration=0;return;
    }
    // A moving character has already stepped in the new direction. Give
    // the turn some initial velocity so a reversal passes 90 degrees by
    // tick two. A stationary pivot still eases in from rest. Evaluate the
    // remaining fraction to let small steering changes adjust the endpoint.
    const int n=h.duration;
    auto weight=[&](int t){return (n-t)*(n-t)*(n+(h.travelling?t:2*t));};
    const int before=weight(h.age),after=weight(h.age+1);
    ++h.age;
    h.shown=(h.shown+(delta*(before-after)+(delta<0?-before/2:before/2))/before)&4095;
}
static bool unique_model(const Sample& s){
    // Distinct models can share a clip without sharing their root rotation.
    uint32_t table[32];
    if(!field_motion::read(models,table)||table[s.slot]!=s.model)return false;
    for(unsigned i=0;i<std::size(table);++i)if(i!=s.slot&&table[i]==s.model)return false;
    return true;
}
class Guard {
    uint32_t address=0;
    uint16_t *yaw=nullptr,original=0,written=0;
public:
    Guard(const Guard&)=delete;
    Guard& operator=(const Guard&)=delete;
    explicit Guard(const Sample* player){
        if(!player)return; // pose() already cleared both histories
        const auto& s=*player;
        // EFIGS 27A98B..27AA15 converts (facing + 64) << 4 to Z yaw.
        // 87F170 writes XYZ at model+0x18, consumed by 88B05C. Skip custom
        // rotations and scripts that disable movement-to-facing transfer.
        uint8_t heading[3];uint16_t xyz[3];
        if(!field_motion::read(s.actor+0x23f,heading)||heading[1]||
           !field_motion::read(s.model+0x18,xyz)||xyz[0]||xyz[1]||
           (xyz[2]&4095)!=(((heading[2]+64)<<4)&4095)){reset();return;}
        auto& h=history;
        const auto& p=h.prior;
        const int native=xyz[2]&4095;
        const int stick=field_steering::requested(s.actor,s.tick)?field_steering::input_heading:-1;
        const bool commanded=s.direction||stick>=0;
        auto seed=[&](){h={s,native,native,native,0,0,stick,commanded,false};};
        bool moved;
        if(!s.continuous_from(p,moved)){seed();return;}
        const bool new_tick=s.tick!=p.tick;
        if(!new_tick){
            if(!(s==p)||s.cursor!=p.cursor||h.native!=native){seed();return;}
        }else{
            // Native analog input can move without mapped D-pad bits.
            // Allow the idle clip on release. Discard stationary turns
            // and unrelated clip changes while no one is steering.
            const bool steering=commanded||(s.clip!=field_motion::Clip::idle&&moved&&heading[0]==heading[2]);
            if(!steering&&(native!=h.native||(!(s==p)&&!h.steering))){seed();return;}
            // A rejected step can temporarily face a different direction.
            // Keep the last accepted turn through an NPC block only while
            // the command stays put. Compare stick drift against the last
            // accepted input so deliberate slow turns still get through.
            const bool held=stick>=0&&h.stick>=0?std::abs(arc(stick<<4,h.stick<<4))<=32:
                            s.dpad&&s.dpad==p.dpad;
            const auto& limbs=field_locomotion::history;
            const bool blocked=!moved&&held&&s.clip!=field_motion::Clip::unknown&&
                ((limbs.prior.model&&limbs.stride.blocked)||field_contact::recent(s.actor,s.field_id,s.tick));
            if(!blocked)h.stick=stick;
            advance(blocked?h.target:native,moved);
            h.prior=s;h.steering=steering;h.native=native;
        }
        if(h.shown==native)return;
        address=s.model+0x1c;
        if((address&1)||!unique_model(s)){reset();return;}
        yaw=static_cast<uint16_t*>(native_pose::writable_guest(address,2));
        if(!yaw||*yaw!=xyz[2]){yaw=nullptr;reset();return;}
        original=*yaw;written=uint16_t((original&0xf000)|h.shown);
        *yaw=written;
        if(new_tick)++blends;
    }
    ~Guard(){
        if(!yaw)return;
        if(native_pose::writable_guest(address,2)==yaw&&*yaw==written)*yaw=original;
        else reset();
    }
};
}
