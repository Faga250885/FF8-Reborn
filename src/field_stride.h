#pragma once
// Included inside field_locomotion. When following a moving NPC, the engine
// switches to idle on a rejected step, then restarts the run clip at frame
// zero on each accepted step. Carry phase only across brief actor contacts.
// Never change a cursor, animation selector, body position or collision result.
static unsigned pauses=0,resumes=0;
struct Stride {
    static constexpr unsigned max_pause=8,following_pause=12; // 133 / 200 ms
    ActorClip gait{};
    Clip gait_clip{};
    unsigned phase=0,step=0,blocked=0;
    bool following=false,restored_step=false;
    static bool playable(const Sample& s){
        // A script can take over the current clip without locking the
        // player or changing the script ID. Match both cursors, as the
        // actor's old idle range can survive while the model runs freely.
        const auto& script=script_after[s.slot];
        if(!(script==s)||script.position!=s.cursor)return true;
        uint32_t flags;
        struct {uint16_t cursor;int16_t step;uint16_t first,end;} range;
        if(!field_motion::read(s.actor+0x160,flags)||
           !field_motion::read(s.actor+0x206,range))return false;
        if((flags&4)||range.cursor!=s.cursor)return true;
        if(flags&0x1000)return false; // explicit freeze
        if(range.first>s.cursor||range.end<=s.cursor||range.end>s.length)return true;
        if(flags&0x2000){
            // Script loops with their own endpoints must wrap there.
            // A one-frame idle range is also the normal locomotion default.
            return range.end<=16||(!range.first&&range.end==s.length);
        }
        return !(flags&0x8000); // KEEP, including the last held frame
    }
    bool shifted(const Sample& s)const{return gait==s&&phase!=s.cursor;}
    void begin(const Sample& s){
        *this={};
        if(s.moving_clip()&&s.length>16&&!(s.length&15)){
            gait=s;gait_clip=s.clip;phase=s.cursor;
        }
    }
    static bool held(const Sample& s){
        return s.direction||field_steering::requested(s.actor,s.tick);
    }
    bool pause(const Sample& s,bool moved){
        if(!gait.model||!held(s))return false;
        // A rejected retry can select run before any displacement.
        if(s.clip!=Clip::idle&&(!blocked||moved||s.clip!=gait_clip||!(gait==s)))return false;
        // The solver need not report a new hit on every idle tick. Once
        // confirmed, bridge short gaps. Only repeated contact after a
        // successful step with fresh hits can use the extended window.
        if(!blocked&&!field_contact::recent(s.actor,s.field_id,s.tick))return false;
        if(blocked>=max_pause&&(!following||blocked>=following_pause||
           !field_contact::recent(s.actor,s.field_id,s.tick)))return false;
        // Contact on the very first step has no measured delta yet. The
        // rejected tick still carries the rate from the moving clip.
        if(!blocked&&!step)step=cadence(s);
        ++blocked;++pauses;
        return true;
    }
    unsigned cadence(const Sample& s)const{
        if(step)return step;
        int16_t native=0;
        if(field_motion::read(s.actor+0x208,native)&&native>0&&native<=16)return unsigned(native);
        return 8;
    }
    bool advance(const Sample& s,const Sample& prior,bool controlled=true){
        if(!s.moving_clip()||s.clip!=gait_clip||!(gait==s)){begin(s);return false;}
        const bool moved=s.xyz[0]!=prior.xyz[0]||s.xyz[1]!=prior.xyz[1];
        if(blocked){
            if(!moved){begin(s);return false;}
            step=cadence(s);
            phase=(phase+step)%s.length;
            blocked=0;
            if(controlled)++resumes;
            following=controlled&&held(s);
            restored_step=(!controlled||following)&&step>1&&s.cursor==2*step;
            return true;
        }
        unsigned delta=(s.length+s.cursor-prior.cursor)%s.length;
        // A one-key idle restores the full script step. Depending on the
        // script tick, the player then restarts at 16 and reaches either
        // 24 or 32 before 60 Hz steps resume. Discard only the second full
        // step of that restart. A newly split faster rate is legitimate.
        if(restored_step){
            restored_step=false;
            if(moved&&(!controlled||held(s))&&delta==prior.cursor){
                int16_t native=0;
                bool split=false;
                if(steps_halved)for(const auto& half:steps)
                    if(half.full&&half.written==int(delta)&&s.same_actor(half.owner)){split=true;break;}
                if(!split&&field_motion::read(s.actor+0x208,native)&&native==int(delta))delta=step;
            }
        }
        const bool contact=controlled&&held(s)&&field_contact::recent(s.actor,s.field_id,s.tick);
        if(!contact)following=false;
        // A slide retry can restart the moving clip without an intervening
        // idle pose. Ignore that reset, advancing only for actual progress.
        if(contact&&!moved)return false;
        if(contact&&s.cursor<=16&&(!delta||delta>16)){
            step=cadence(s);
            phase=(phase+step)%s.length;
            return false;
        }
        if(delta>32){begin(s);return false;} // a seek or a new scripted range
        if(delta&&delta<=16)step=delta;
        phase=(phase+delta)%s.length;
        return false;
    }
    // The normal subframe pass may already have patched one source frame.
    // In that case read its backup, never interpolate an interpolation.
    static bool original(const Sample& s,unsigned index,const PosePatches& patches,BYTE* out){
        const uint32_t address=s.data+index*s.size();
        for(unsigned i=0;i<patches.count;++i){
            const auto& p=patches.entries[i];
            if(p.address==address&&p.size==s.size()){memcpy(out,p.bytes,p.size);return true;}
            if(p.address<uint64_t(address)+s.size()&&address<uint64_t(p.address)+p.size)return false;
        }
        return native_pose::fetch(address,out,s.size());
    }
    bool sample(const Sample& s,const PosePatches& patches,BYTE* out)const{
        BYTE a[keyframe_bytes],b[keyframe_bytes];
        if(!original(s,phase>>4,patches,a))return false;
        memcpy(out,a,s.size());
        if(phase&15){
            if(!original(s,((phase>>4)+1)%(s.length>>4),patches,b))return false;
            // The local model offset follows its limbs. Bytes 6 and 7
            // remain metadata, and the actor's world position never moves.
            for(unsigned i=0;i<6;i+=2){
                int16_t u,v;
                memcpy(&u,a+i,2);memcpy(&v,b+i,2);
                const auto r=int16_t(u+(v-u)*int(phase&15)/16);
                memcpy(out+i,&r,2);
            }
            field_rotation::subframe(out,a,b,s.bones,phase&15);
        }
        return true;
    }
};
