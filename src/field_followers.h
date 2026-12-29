#pragma once
// Included in field_locomotion. The field party replays the leader's
// trail 14 and 29 accepted steps later. A rejected step doesn't move the
// trail, but can select idle for the whole party for just one tick.
struct PartyTrail {
    struct Point {
        int32_t xyz[3];
        bool matches(const int32_t* position)const{
            // The field trail stores whole units, truncating towards zero.
            // Accept an exact copy or the complete quantized point. A
            // nearby actor with even one unmatched axis is not a follower.
            if(!memcmp(xyz,position,sizeof(xyz)))return true;
            for(int i=0;i<3;++i)if(position[i]!=xyz[i]/4096*4096)return false;
            return true;
        }
    };
    Point path[32];
    unsigned head,count;
    struct Follower {
        Sample prior;
        Stride stride;
        BYTE displayed[keyframe_bytes];
        bool matched;
        void clear(){prior.model=0;matched=false;}
        void follow(PosePatches& patches,const Sample& s,bool blocked){
            BYTE native[keyframe_bytes];
            if(!native_pose::fetch(s.address(),native,s.size())){clear();return;}
            bool moved;
            if(!s.continuous_from(prior,moved)){
                clear();
                if(!blocked){
                    prior=s;stride.begin(s);memcpy(displayed,native,s.size());
                }
                return;
            }
            if(s.tick==prior.tick){
                if(!(s==prior)||s.cursor!=prior.cursor){clear();return;}
            }else if(blocked){
                if(!matched||moved||!stride.gait.model){clear();return;}
                ++stride.blocked;
            }else{
                // Two distinct trail points must match before a hold.
                matched|=moved;
                stride.advance(s,prior,false);
                if(stride.shifted(s)){
                    if(!stride.sample(s,patches,displayed)){clear();return;}
                }else memcpy(displayed,native,s.size());
            }
            prior=s;
            if((stride.blocked||stride.shifted(s))&&!apply(s,native,displayed,patches))clear();
        }
    } party[2];
    void clear(){count=head=0;for(auto& f:party)f.clear();}
    void prepare(PosePatches& patches,const Sample& leader){
        const bool blocked=history.stride.blocked!=0;
        if(!blocked&&!leader.moving_clip()){clear();return;}
        if(!count||memcmp(leader.xyz,path[head].xyz,sizeof(leader.xyz))){
            head=(head+1)&31;
            memcpy(path[head].xyz,leader.xyz,sizeof(leader.xyz));
            if(count<32)++count;
        }
        if(count<=14)return;
        uint32_t list;
        const unsigned actors=entity_count(list);
        for(unsigned k=0;k<2;++k){
            const unsigned lag=14+15*k;
            if(count<=lag)break;
            auto& f=party[k];
            const auto& point=path[(head-lag)&31];
            // Keep the validated actor while it remains on the trail.
            // Only search occasionally if a field has no visible followers.
            uint32_t actor=f.prior.model?f.prior.actor:0;
            if(!actor){
                if(blocked||(count>lag+1&&(leader.tick&7)))continue;
                for(unsigned i=0;i<actors;++i){
                    const uint32_t candidate=list+i*field_motion::stride;
                    Point p;
                    if(candidate==leader.actor||!field_motion::read(candidate+0x190,p)||
                       !point.matches(p.xyz))continue;
                    if(actor){actor=0;break;} // ambiguous overlap
                    actor=candidate;
                }
                if(!actor)continue;
            }
            Sample s{};s.tick=leader.tick;
            if(actor<list||actor>=list+actors*field_motion::stride||actor==leader.actor||
               !field_motion::read(actor+0x190,s.xyz)||!point.matches(s.xyz)||
               !s.read_actor(actor,leader.field_id)||!s.read_pose()||s.clip!=leader.clip||
               !Stride::playable(s)){f.clear();continue;}
            f.follow(patches,s,blocked);
        }
    }
};
static PartyTrail followers{};
