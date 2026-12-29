#pragma once
// Field input is refreshed at 60 Hz, but the script interpreter only sees
// every other sample. Keep a missed confirm private to the two EFIGS message
// close tests. Never put it back in the field's shared button words.
namespace field_dialogue {
static constexpr uint32_t pressed=0x1ce48b8,confirm=0x40;
template<class T> static bool read(uint32_t at,T& value){
    return native_pose::fetch(at,&value,sizeof(value));
}
using ReadByte=uint8_t(__cdecl*)(uint32_t);
static ReadByte original=nullptr;
static constexpr uint32_t state_ptr=0xb8ee90,windows=0x1d2b330,stride=60;
// A null state means no message. If the EFIGS window mask cannot be
// read, leave motion to the game.
static bool no_open_windows(){
    uint32_t state;
    uint8_t mask;
    return read(state_ptr,state)&&
           (!state||(state<=UINT32_MAX-0xd4&&read(state+0xd3,mask)&&!mask));
}
struct Message {
    uint32_t state=0,text=0,owner=0,channel=0;
    uint16_t field=0;
    bool sync=false;
    bool operator==(const Message& other)const{
        return state&&state==other.state&&text==other.text&&owner==other.owner&&channel==other.channel&&
               field==other.field&&sync==other.sync;
    }
};
// Only one unambiguous, non-choice window. The script can display MES/AMES
// long before MESSYNC starts polling it. Its presence alone is insufficient.
static Message identify(uint32_t channel,bool sync,uint32_t owner,bool require_ready=true){
    if(channel>=8)return {};
    const uint32_t window=windows+stride*channel,bit=1u<<channel;
    uint8_t masks[3]{},ready=0,choice=0;
    int16_t opening=0,delta=0;
    Message m{};
    if(!read(state_ptr,m.state)||!m.state||m.state>UINT32_MAX-0xd4||
       !native_pose::fetch(m.state+0xd2,masks,3)||masks[1]!=bit||(masks[0]&bit)||bool(masks[2]&bit)!=sync||
       (require_ready&&(!read(window+0x28,ready)||ready!=1))||
       !read(window+0x29,choice)||choice!=0xff||
       !read(window+0x1c,opening)||opening<=0||!read(window+0x1e,delta)||delta<0||
       !read(window+8,m.text)||!m.text||!read(engine_layout->field,m.field))return {};
    m.channel=channel;m.sync=sync;m.owner=owner;
    return m;
}
static Message polled,pending;
static unsigned last_frame=0;
static uint64_t captured=0;
static const BYTE* context=nullptr;
static void clear(){polled=pending={};}
static bool allowed(){
    return !retro_panel::is_open()&&retro_panel::attached&&
           retro_panel::focused(retro_panel::attached)&&game_mode()==1;
}
static void skipped_tick(){
    const Message previous=polled;
    clear();
    uint16_t edges=0;
    if(!previous.state||state_frame-last_frame!=1||
       !read(pressed,edges)||edges!=confirm||!allowed())return;
    if(previous==identify(previous.channel,previous.sync,previous.owner)){
        pending=previous;last_frame=state_frame;captured=GetTickCount64();
    }
}
template<bool Sync> static uint8_t __cdecl buttons(uint32_t address){
    const uint8_t keys=original(address);
    if(!context||address!=pressed)return keys;
    uint32_t channel=0,bit=0,owner=0;
    std::memcpy(&channel,context+0x34,4);
    std::memcpy(&bit,context+4,4);
    if(channel>=8||bit!=(1u<<channel))return keys;
    if(Sync)std::memcpy(&owner,context+0x30,4);
    // Text may finish appearing between this poll and the skipped tick.
    // Require readiness at the tap and at delivery, even on the first such tick.
    polled=identify(channel,Sync,owner,pending.state!=0);
    last_frame=state_frame;
    if(keys||!(pending==polled))return keys;
    clear();
    return uint8_t(confirm);
}
static void run(void* cpu){
    polled={};
    if(pending.state&&(state_frame-last_frame!=1||GetTickCount64()-captured>100||!allowed()))pending={};
    context=static_cast<const BYTE*>(cpu);
    entities_original(cpu);
    context=nullptr;
    pending={};
}
static constexpr CallSite<ReadByte> sites[]={
    {0x863fda,0x4ec70,buttons<false>,&original}, // ordinary message
    {0x861ff0,0x4ec70,buttons<true>,&original},  // MESSYNC
};
}
