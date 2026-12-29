#pragma once

// Optional cheats, off by default. Steam EFIGS. Each call site and its original target are checked separately.
namespace battle_cheats {
static void (__cdecl *draw_original)(void*);
static void (__cdecl *results_original)(void*);

static void __cdecl draw(void* cpu){
    // This call is exclusive to Stock. Cast calls the same quantity routine
    // elsewhere, and the GF branch bypasses it. Read args before the guest
    // return slot is popped (actor, target, spell).
    bool stock=false;
    if(enabled&&display_settings.engine_ready&&display_settings.draw_100){
        const uint32_t sp=battle::reg(cpu,0x2c);
        uint32_t args[3];
        stock=sp&&sp<=UINT32_MAX-15&&native_pose::fetch(sp+4,args,sizeof(args))&&
              args[0]<3&&args[2]>0&&args[2]<0x40;
    }
    draw_original(cpu);
    // Keep the game's roll and any failure. Stock consumes AL and counts
    // actual additions, stopping at 100 or when the inventory is full.
    BYTE& quantity=*static_cast<BYTE*>(cpu);
    if(stock&&quantity>=1&&quantity<=9)quantity=100;
}
static constexpr Site draw_site{0x2da2ee,0x2e1f60,draw,&draw_original};

static constexpr uint32_t gf_ap=0x1cff5c0;
static void __cdecl results(void* cpu){
    const int multiplier=display_settings.ap_multiplier;
    if(!enabled||!display_settings.engine_ready||(multiplier!=2&&multiplier!=4)){
        results_original(cpu);return;
    }
    // The game has already split EXP and assigned AP to eligible GFs.
    // Battle results uses these 16 words for both display and learning.
    uint16_t before[16],scaled[16];
    void* awards=native_pose::writable_guest(gf_ap,sizeof(before));
    if(!awards){results_original(cpu);return;}
    memcpy(before,awards,sizeof(before));
    for(unsigned i=0;i<16;++i){
        // The displayed reward and learned progress are bytes. Preserve
        // larger custom rewards unchanged.
        const int ap=before[i];
        scaled[i]=uint16_t(ap>255?ap:std::min(255,ap*multiplier));
    }
    memcpy(awards,scaled,sizeof(scaled));
    results_original(cpu);
    // The engine can consume individual awards. Restore only our remaining
    // overrides so another results pass cannot multiply them a second time.
    if(native_pose::writable_guest(gf_ap,sizeof(before))!=awards)return;
    auto* live=static_cast<BYTE*>(awards);
    for(unsigned i=0;i<16;++i)if(scaled[i]!=before[i]){
        auto* slot=live+i*sizeof(uint16_t);
        if(memcmp(slot,&scaled[i],sizeof(uint16_t))==0)memcpy(slot,&before[i],sizeof(uint16_t));
    }
}
static constexpr Site ap_site{0x2a1461,0x33fb00,results,&results_original};
}
