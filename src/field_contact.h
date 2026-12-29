#pragma once
// Included inside engine_rate. At the last of the three actor probes the
// native solver still holds the earlier two results, separate from terrain.
namespace field_contact {
static void (__cdecl *original)(void*)=nullptr;
static bool installed=false;
struct Hit {
    uint32_t actor,tick;
    uint16_t field_id;
};
static Hit hit{};
static void reset(){hit={};}
static bool recent(uint32_t actor,uint16_t field_id,uint32_t tick){
    // The solver can retry a corrected heading in the same tick. Keep
    // the first hit through one more 30 Hz script step at 60 FPS.
    if(!hit.actor)return false;
    if(hit.actor!=actor||hit.field_id!=field_id||tick-hit.tick>2){reset();return false;}
    return true;
}
static void __cdecl probe(void* cpu){
    // The guest pops the return slot. Keep its incoming stack pointer and
    // leave both its result and the optional NPC touch event untouched.
    uint32_t sp;
    memcpy(&sp,static_cast<const BYTE*>(cpu)+0x2c,sizeof(sp));
    original(cpu);
    if(!field_motion::animations_enabled())return;
    // 29662E and 296830 test the two 45-degree offsets. Their 0/1
    // results become 0/4 in preserved guest registers at 2966E5 and
    // 296910. The unlocked player tests all three at 296B4B..296B7B.
    uint32_t forward,plus,minus;
    memcpy(&forward,cpu,4);
    memcpy(&plus,static_cast<const BYTE*>(cpu)+0x30,4);
    memcpy(&minus,static_cast<const BYTE*>(cpu)+0x28,4);
    if(forward!=1&&plus!=4&&minus!=4)return;
    // The native probe leaves its first argument (moving actor index)
    // intact. Only look it up on hits, including successful slide retries.
    using field_motion::read;
    uint16_t moving,player,id;
    uint8_t lock,count;
    uint32_t tick,list;
    if(!sp||sp>UINT32_MAX-5||!read(sp+4,moving)||!read(player_index,player)||moving!=player||
       !read(other_count,count)||count<=1||count>32||player>=count||!read(others,list)||!list||
       list>UINT32_MAX-count*field_motion::stride||!read(engine_layout->field,id)||
       !read(field_motion::locked,lock)||lock||!read(field_frames,tick))return;
    hit={list+player*field_motion::stride,tick,id};
}
static constexpr Site site={0x296a4d,0x2979a0,probe,&original};
}
