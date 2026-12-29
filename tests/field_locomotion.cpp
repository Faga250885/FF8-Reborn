#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

namespace rate=geo::engine_rate;
namespace locomotion=rate::field_locomotion;
namespace mem=geo::native_pose;
namespace motion=rate::field_motion;
// The controlled character is the second entity, with a nonzero model slot.
// Idle has one frame. Walk straddles a guest page. All poses are synthetic.
static constexpr uint32_t list=0x10000,actor=list+motion::stride,slot=12,model=0x11000,npc=0x11100;
static constexpr uint32_t idle=0x12000,walk=0x13ff4,run=0x15000,bytes=16;
static uint32_t pages[0x3000]{};
static std::vector<BYTE> storage(32*4096);
static unsigned used=0;
template<class T> static T& cell(uint32_t addr){
    assert(addr/4096<std::size(pages)&&(addr&4095)+sizeof(T)<=4096);
    auto& p=pages[addr/4096];
    if(!p){assert(used<32);p=uint32_t(uintptr_t(storage.data()+4096*used++));}
    return *reinterpret_cast<T*>(p+(addr&4095));
}
static void frame(uint32_t address,int angle){
    // Independent one-axis sweeps let us measure angular timing exactly.
    // The multi-axis cases compare physical matrices in field_joint_pose.
    const unsigned identity=address==idle?1:address<run?2:3;
    for(unsigned k=0;k<8;++k)cell<BYTE>(address+k)=BYTE(k*7+identity);
    for(unsigned offset:{8u,12u}){
        // The high bits are interleaved into the fourth byte.
        uint32_t packed=identity<<30;
        for(int k=0;k<3;++k){
            const int component=offset==8?(k==0?angle:k==2?256:0):(k==2?-angle:k==0?128:0);
            const auto a=unsigned(component&1023);
            packed|=(a&255)<<(k*8)|(a>>8)<<(24+2*k);
        }
        cell<uint32_t>(address+offset)=packed;
    }
}
static uint32_t poseAddress=0,heldRoot=0;
static BYTE pristine[bytes];
static int seen,mirrorTolerance=0;
static void __cdecl draw(void*){
    BYTE pose[bytes];assert(mem::fetch(poseAddress,pose,bytes));
    // During a blocked step only the visual root comes from the held
    // clip. Metadata still belongs to the native keyframe.
    BYTE root[6];
    if(heldRoot)assert(mem::fetch(heldRoot,root,6));
    assert(!memcmp(heldRoot?root:pristine,pose,6)&&!memcmp(pristine+6,pose+6,2));
    for(unsigned offset:{8u,12u}){
        BYTE* p=pose+offset;
        assert((p[3]&0xc0)==(pristine[offset+3]&0xc0));
        const int x=p[0]|((p[3]&3)<<8),y=p[1]|(((p[3]>>2)&3)<<8),z=p[2]|(((p[3]>>4)&3)<<8);
        assert(y==0);
        if(offset==8){assert(z==256);seen=x;}
        else assert(x==128&&std::abs(((seen+z+512)&1023)-512)<=mirrorTolerance);
    }
}
static int tick(uint32_t clip,int distance,int cursor=0,unsigned elapsed=1,bool steer=false,int length=32){
    cell<uint32_t>(rate::field_frames)+=elapsed;
    cell<uint16_t>(motion::buttons)=steer?0x1000:0;
    cell<int32_t>(actor+0x190)+=distance;
    cell<uint16_t>(model+0xc)=clip==idle?16:uint16_t(length);
    cell<uint16_t>(model+0x52)=uint16_t(cursor);
    cell<uint16_t>(model+0x7e)=cell<uint8_t>(actor+0x24f+(clip==idle?0:clip==walk?1:2));
    cell<uint32_t>(model+8)=clip;
    poseAddress=clip+(cursor>>4)*bytes;
    assert(mem::fetch(poseAddress,pristine,bytes));
    seen=-1;rate::pose(nullptr);
    BYTE restored[bytes];
    assert(seen>=0&&mem::fetch(poseAddress,restored,bytes)&&!memcmp(pristine,restored,bytes));
    assert(cell<uint16_t>(model+0x52)==cursor&&cell<uint32_t>(model+8)==clip);
    return seen;
}
static void cycle(uint32_t clip,int target,int stride){
    locomotion::reset();
    const unsigned count=locomotion::transitions,poses=locomotion::samples;
    assert(tick(idle,0)==1000);
    int before=0;
    for(int i=1;i<=6;++i){
        const int shown=tick(clip,stride,0,1,true);
        const int step=(shown-1000)&1023;
        assert(step>before&&step<=target+24);
        // Rebuilding the same pose cannot consume time or restart a blend.
        assert(tick(clip,0,0,0,true)==shown);
        before=step;
    }
    assert(before==target+24);
    for(int i=1;i<=6;++i){
        const int step=(tick(idle,0)-1000)&1023;
        assert(step<before);before=step;
    }
    assert(before==0&&locomotion::transitions==count+2&&locomotion::samples==poses+10);
}
static void brief_runs(){
    // The second run pose already matches idle. Carrying forward the
    // original 112-unit correction used to throw this joint to -83.
    frame(idle,0);frame(run,112);frame(run+bytes,0);
    locomotion::reset();assert(tick(idle,0)==0);
    const int first=tick(run,8192,0,1,true);
    assert(first>0&&first<16);
    assert(tick(run,8192,16,1,true)==0);
    assert(tick(idle,0)==0);

    // Release halfway between those two run poses. The stop must start
    // from the displayed joint, including when the pose is rebuilt.
    locomotion::reset();assert(tick(idle,0)==0);
    assert(tick(run,8192,0,1,true)==first);
    const int half=tick(run,8192,8,1,true);
    assert(half>first&&half<56&&tick(run,0,8,0,true)==half);
    int shown=tick(idle,0);
    assert(shown>0&&shown<=half&&tick(idle,0,0,0)==shown);
    for(unsigned i=1;i<locomotion::duration;++i){
        const int next=tick(idle,0);
        assert(next<=shown);shown=next;
    }
    assert(shown==0);

    // Repeatedly make progress, get blocked, then make progress again.
    // No authored angle lies outside [0,112], even for fractional poses.
    for(int cursor:{8,16}){
        locomotion::reset();assert(tick(idle,0)==0);
        for(int i=0;i<32;++i){
            assert(tick(run,8192,0,1,true)<=112);
            assert(tick(run,8192,cursor,1,true)<=112);
            assert(tick(idle,0,0,1,true)<=112);
        }
        for(unsigned i=0;i<locomotion::duration;++i)assert(tick(idle,0)<=112);
        assert(tick(idle,0)==0);
    }
}
static void moving_antipode(){
    // A small change in the target can cross the half-turn from idle.
    // Test both approaches. Switching arcs halfway would jump ~500 units.
    for(int start:{510,514}){
        frame(idle,0);frame(run,start);frame(run+bytes,1024-start);
        locomotion::reset();int before=tick(idle,0);
        for(unsigned i=0;i<locomotion::duration;++i){
            const int cursor=(i&1)*16;
            const int shown=tick(run,8192,cursor,1,true);
            assert(std::abs(((shown-before+512)&1023)-512)<180);
            assert(tick(run,0,cursor,0,true)==shown);
            before=shown;
        }
        assert(before==(locomotion::duration%2?start:1024-start));
    }
}
static void gait_changes(){
    // Two triangular joint sweeps with different lengths and no overlap.
    // Their values at fractional positions are exact, including at wrap.
    auto length=[](uint32_t clip){return clip==walk?128:96;};
    auto angle=[&](uint32_t clip,int phase){
        return (clip==walk?32:144)+std::abs(phase-length(clip)/2);
    };
    for(auto clip:{walk,run})
        for(int i=0;i<length(clip);i+=16)frame(clip+i,angle(clip,i));
    // Mirror-image angles can round to adjacent units at an exact half.
    mirrorTolerance=1;
    auto pose=[&](uint32_t clip,int cursor,bool repeat=false){
        return tick(clip,repeat?0:clip==walk?4096:8192,cursor,!repeat,true,length(clip));
    };
    for(auto from:{walk,run}){
        const auto to=from==walk?run:walk;
        const int src=length(from),dst=length(to),step=to==walk?4:8;
        for(int start=0;start<src;start+=4)for(int incoming:{0,8,dst/2,dst-8}){
            rate::reset_field_animation();
            const int before=pose(from,start);
            assert(before==angle(from,start));
            cell<int16_t>(actor+0x208)=int16_t(step);
            const unsigned count=locomotion::transitions,blends=locomotion::samples;
            for(int n=1;n<=2*dst/step;++n){
                const int cursor=(incoming+step*(n-1))%dst;
                const int phase=((start*dst+src/2)/src+step*n)%dst;
                const int expected=angle(to,phase);
                const int shown=pose(to,cursor);
                assert(locomotion::history.stride.phase==unsigned(phase));
                assert(pose(to,cursor,true)==shown);
                // Four-tick smoothstep, with at most half a unit of
                // rounding per encoded joint. Tick four is exact.
                constexpr int weight[]={0,5,16,27};
                static_assert(std::size(weight)==locomotion::gait_duration);
                if(n<int(locomotion::gait_duration))
                    assert(std::abs((shown-before)*32-(expected-before)*weight[n])<=16);
                else assert(shown==expected);
            }
            assert(locomotion::transitions==count+1&&locomotion::samples==blends+locomotion::gait_duration-1);
        }
        // A speed change on the first successful step after an NPC
        // collision must use the held gait, not the intervening idle.
        rate::reset_field_animation();
        const int before=pose(from,src/2);
        const unsigned resumes=locomotion::resumes;
        heldRoot=from+src/2;
        rate::field_contact::hit={actor,cell<uint32_t>(rate::field_frames)+1,cell<uint16_t>(engine_layout->field)};
        for(int n=0;n<3;++n)assert(tick(idle,0,0,1,true)==before);
        heldRoot=0;
        assert(pose(to,0)!=angle(to,0));
        assert(locomotion::history.stride.phase==unsigned(dst/2+step)&&locomotion::resumes==resumes+1);
        assert(locomotion::history.stride.following);
        // A speed request before displacement carries the current phase
        // without charging an extra tick, including remapped stick input.
        rate::reset_field_animation();
        pose(from,src/2);
        ++cell<uint32_t>(rate::field_frames);
        assert(rate::field_steering::resolve(actor+0x23f,0,{10000,30000})==243);
        --cell<uint32_t>(rate::field_frames);
        assert(tick(to,0,0,1,false,dst)!=angle(to,0));
        assert(locomotion::history.stride.phase==unsigned(dst/2));
        pose(to,step);
        assert(locomotion::history.stride.phase==unsigned(dst/2+step));
    }
    // Change speed before the start blend finishes, release immediately,
    // then switch repeatedly with both clips restarting on the wrong foot.
    rate::reset_field_animation();
    frame(idle,0);
    assert(tick(idle,0)==0);
    const int brief=pose(walk,0);
    const int switched=pose(run,0);
    assert(brief>0&&switched>brief&&switched<angle(walk,0));
    assert(tick(idle,0)<=switched);
    for(unsigned n=0;n<locomotion::duration;++n)tick(idle,0);
    assert(seen==0);
    rate::reset_field_animation();
    pose(walk,64);
    for(int n=0;n<48;++n){
        const auto clip=n%2?walk:run;
        cell<int16_t>(actor+0x208)=int16_t(length(clip)/16);
        const int shown=pose(clip,0);
        assert(shown>=32&&shown<=192);
        assert(locomotion::history.stride.phase==unsigned(((9+n)%16)*length(clip)/16));
    }
    for(unsigned i=1;i<locomotion::gait_duration;++i)pose(walk,8*i);
    assert(seen==angle(walk,64+8*(locomotion::gait_duration-1)));
    // Without steering or motion a clip replacement is a cut.
    assert(tick(run,0,0,1,false,length(run))==angle(run,0));
    mirrorTolerance=0;
}
int main(){
    mem::guest_page_table=pages;
    rate::test=rate::field=true;rate::select(60);
    rate::pose_original=draw;
    cell<uint16_t>(engine_layout->field)=123;
    cell<uint32_t>(rate::others)=list;
    cell<uint8_t>(rate::other_count)=2;
    cell<uint16_t>(rate::player_index)=1;
    cell<uint8_t>(actor+0x256)=slot;
    cell<uint8_t>(motion::locked)=0;
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0;
    cell<uint32_t>(rate::models+slot*4)=model;
    cell<uint16_t>(model+0xe)=3;
    frame(idle,1000);frame(walk,72);frame(walk+bytes,92);frame(run,144);frame(run+bytes,164);
    assert(!geo::display_settings.smooth_field_animations);
    assert(tick(idle,0)==1000&&tick(walk,4096)==72);
    geo::display_settings.smooth_field_animations=true;
    cycle(walk,72,4096);cycle(run,144,8192);
    // Native half-tick sampling still moves the target. The next start
    // comes from the currently visible pose, even on a rapid reversal.
    const int first=tick(walk,4096,8);
    assert(first==1008);
    const int second=tick(walk,4096,16);
    assert(second>0&&second<32);
    const int reversed=tick(idle,0);
    assert(((second-reversed)&1023)<6&&reversed!=1000);
    const int resumed=tick(run,8192);
    assert(((resumed-reversed)&1023)<20&&resumed!=144);
    // One-tick skew between a change of motion and a change of clip.
    locomotion::reset();tick(idle,0);tick(idle,4096);
    assert(tick(walk,4096)!=72);
    locomotion::reset();tick(idle,0);
    assert(tick(run,0,0,1,true)!=144);
    assert(tick(run,8192,0,1,true)!=144);
    tick(run,8192,0,1,true);
    assert(tick(walk,4096,0,1,true)==72); // continuous travel
    // Steering may change one tick before the clip, which can change
    // one tick before actual motion. Exercise both press and release.
    locomotion::reset();tick(idle,0);tick(idle,0,0,1,true);tick(idle,0,0,0,true);
    assert(tick(walk,0,0,1,true)!=72);
    for(int i=0;i<6;++i)tick(walk,4096,0,1,true);
    assert(tick(walk,4096)==72&&tick(idle,4096)!=1000);
    assert(tick(idle,0)!=1000);
    // A stale or canceled press cannot affect a later stationary clip cut.
    locomotion::reset();tick(idle,0);tick(idle,0,0,1,true);tick(idle,0,0,1,true);
    assert(tick(run,0,0,1,true)==144);
    locomotion::reset();tick(idle,0);tick(idle,0,0,1,true);
    assert(tick(walk,0)==72);
    // Stationary script cuts, warps, missing ticks and identity changes.
    locomotion::reset();tick(idle,0);
    assert(tick(walk,0)==72&&tick(idle,0)==1000);
    assert(tick(walk,64*4096)==72&&tick(idle,0,0,2)==1000);
    ++cell<uint16_t>(engine_layout->field);
    assert(tick(run,8192)==144);
    ++cell<uint16_t>(actor+motion::script);
    assert(tick(idle,0)==1000);
    // A shared clip is unsafe even when the other model reads a different
    // keyframe and even when the player has no existing fractional patch.
    cell<uint32_t>(rate::models)=npc;
    cell<uint32_t>(npc+8)=walk+bytes;
    cell<uint16_t>(npc+0xc)=16;cell<uint16_t>(npc+0xe)=3;
    assert(tick(walk,4096)==72);
    tick(idle,0);assert(tick(walk,4096,8)==82); // just the existing half-step
    cell<uint32_t>(rate::models)=0;
    // A failed write across a page boundary leaves both pages intact.
    tick(idle,0);
    auto& tail=mem::guest_page_cache[((walk+12)>>12)&1023];
    assert(mem::writable_guest(walk+12,4));tail.writable=false;
    assert(tick(walk,4096)==72);tail.writable=true;
    // All inactive paths cancel a partially completed blend.
    auto suspended=[&](auto change){
        locomotion::reset();tick(idle,0);assert(tick(walk,4096)!=72);
        change(true);assert(tick(walk,4096)==72);
        change(false);assert(tick(idle,0)==1000);
    };
    suspended([](bool on){cell<uint8_t>(motion::locked)=on;});
    // Unknown dialogue state suspends both blending and turning.
    suspended([](bool on){cell<uint32_t>(rate::field_dialogue::state_ptr)=on?UINT32_MAX:0;});
    suspended([](bool on){cell<uint32_t>(rate::field_dialogue::state_ptr)=on?0x1f000:0;});
    cell<uint32_t>(rate::field_dialogue::state_ptr)=0x16000;
    cell<uint8_t>(0x160d3)=0;
    suspended([](bool on){cell<uint8_t>(0x160d3)=on?4:0;});
    suspended([](bool on){geo::retro_panel::open=on;});
    suspended([](bool on){rate::field=!on;});
    suspended([](bool on){rate::select(on?30:60);});
    suspended([](bool on){assert(rate::lend(on));});
    suspended([](bool on){geo::display_settings.smooth_field_animations=!on;});
    suspended([](bool on){engine_layout=&engine_layouts[on?1:0];});
    // A movie or different mode can interrupt a transition without a
    // player pose call in between. No queued correction may survive it.
    locomotion::reset();tick(idle,0);assert(tick(run,8192)!=144);
    rate::observe_field_tick(2,7);rate::observe_field_tick(1,8);
    assert(tick(idle,0)==1000);
    // Keep the ambiguous-selector fallback above, then use the normal
    // field's distinct idle, walk and run selectors for the tap regressions.
    cell<uint8_t>(actor+0x24f)=0;cell<uint8_t>(actor+0x250)=1;cell<uint8_t>(actor+0x251)=2;
    brief_runs();
    moving_antipode();
    gait_changes();
    puts("Field starts, stops, walk/run handoffs, wrap, reversals, clip sharing, cancellation and restoration passed.");
}
