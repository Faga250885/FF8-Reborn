// Check the first 30 frames of a battle synchronously. After that the
// renderer already presents 59 of every 60 frames without a readback.
// Sample one of those trusted frames three ticks before the next check,
// giving the GPU time to finish while subsequent pictures are submitted.
// A delayed result never validates a new scene or changes its frame state.
struct BattleParity {
    static constexpr unsigned warmup=30;
    static constexpr int period=60,lead=3;
    unsigned matched=0,submitted=0,timeouts=0,sync_errors=0;
    int until_check=period;
    GLsync pending=nullptr;
    PFNGLFENCESYNCPROC fence=nullptr;
    PFNGLCLIENTWAITSYNCPROC poll=nullptr;
    PFNGLDELETESYNCPROC destroy=nullptr;
    WorldReadback pack; // Separate storage from the world's same-tick check.
    bool available(){
        if(!pack.checked){
            fence=pack.optional<PFNGLFENCESYNCPROC>("glFenceSync");
            poll=pack.optional<PFNGLCLIENTWAITSYNCPROC>("glClientWaitSync");
            destroy=pack.optional<PFNGLDELETESYNCPROC>("glDeleteSync");
        }
        return pack.available()&&fence&&poll&&destroy;
    }
    void release(){
        if(pending)destroy(pending);
        pending=nullptr;
    }
    void reset(){
        release();matched=0;until_check=period;
    }
    bool queue(){
        const bool queued=pack.enqueue();
        // The readback policy counts opportunities. Here they are 60 frames apart.
        if(pack.cooldown)pack.cooldown=10;
        if(!queued)return false;
        pending=fence(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
        const GLenum error=glGetError();
        if(!pending||error){release();++sync_errors;pack.cooldown=10;return false;}
        submitted=sources;
        return true;
    }
    enum class Status { busy, match, failed, rejected };
    Status collect(){
        if(sources-submitted>lead){release();++timeouts;return Status::failed;}
        const GLenum result=poll(pending,0,0);
        const GLenum error=glGetError();
        if(!error&&result==GL_TIMEOUT_EXPIRED&&until_check>0&&sources-submitted<lead)return Status::busy;
        release();
        if(error||(result!=GL_ALREADY_SIGNALED&&result!=GL_CONDITION_SATISFIED)){
            if(result==GL_TIMEOUT_EXPIRED)++timeouts;else ++sync_errors;
            return Status::failed;
        }
        static std::vector<BYTE> samples(parity_storage_bytes);
        if(!pack.copy(samples.data()))return Status::failed;
        const ParityScore score(samples.data());
        if(score.matches()){++parity_ok;return Status::match;}
        ++parity_fail;
        char line[128];snprintf(line,sizeof(line),"battle audit rejected tick %u: mean %.4f bad %u\n",submitted,score.mean(),score.bad);
        log(line);
        return Status::rejected;
    }
    template<class Write> void report(Write write){
        if(!pack.queues&&!pack.maps&&!timeouts&&!sync_errors)return;
        char line[192];
        snprintf(line,sizeof(line),"battle audit | queue %.3f ms (%u) | map %.3f ms (%u) | timeouts %u | errors %u | slow queues disabled %u\n",
                 pack.queues?1000*pack.queue_time/pack.queues:0,pack.queues,
                 pack.maps?1000*pack.map_time/pack.maps:0,pack.maps,timeouts,sync_errors+pack.failures,pack.backoffs);
        write(line);
        pack.queue_time=pack.map_time=0;
        pack.maps=pack.queues=pack.failures=pack.backoffs=timeouts=sync_errors=0;
    }
};
static BattleParity battle_parity;
static bool checked_battle(int mode){
    if(mode!=3)return parity();
    auto& audit=battle_parity;
    bool strict=previous.mode!=3||previous.w!=width||previous.h!=height||
                current.layout()!=3||previous.layout()!=3;
#ifdef GEO_QA_FULL
    static const bool always=GetFileAttributesA("FF8_geometry_check_all.enabled")!=INVALID_FILE_ATTRIBUTES;
    strict|=always;
#endif
    if(strict)audit.reset();
    const bool trusted=audit.matched>=audit.warmup;
    if(trusted&&--audit.until_check>audit.lead)return true;
    const bool early=trusted&&audit.until_check==audit.lead&&audit.available();
    if(!early&&!audit.pending&&trusted&&audit.until_check>0)return true;
    struct Timing {
        double began=now();
        ~Timing(){battle_cost.check+=now()-began;}
    } timing;
    if(audit.pending){
        const auto status=audit.collect();
        if(status==BattleParity::Status::busy)return true;
        if(status==BattleParity::Status::match){
            audit.until_check+=audit.period;
            return true;
        }
        // A late or unreadable result says nothing about the picture. Check this
        // tick instead, without the 30-frame warmup that would stall a slow card.
        if(status==BattleParity::Status::failed)audit.pack.cooldown=10;
        else audit.reset();
    }
    ++battle_cost.checks;
    submit_parity_samples();
    const GLenum error=glGetError();
    if(early&&!error&&audit.queue())return true;
    // Unavailable readback, a failed audit, or a busy fence at the deadline
    // uses this tick's synchronous test. Only a mismatch requires 30 fresh passes.
    const bool ok=collect_parity(error);
    audit.matched=ok?audit.matched+1:0;
    audit.until_check=audit.period;
    return ok;
}
