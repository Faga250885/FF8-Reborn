#pragma once
// Included in engine_rate. Riding uses an absolute carriage position. Unlike
// walking, halving the change *after* building the view pulls the camera back.
// The camera reads the cars before the rail update. The draw uses a separate
// local position and rotation calculated inside that update. Feed both the
// same sample, A then (A+B)/2, without advancing rail or station logic twice.
namespace train {
static constexpr Edition rail={0x2036b70,0x253ac50},descriptors={0x20430f8,0x25471d8},
    pool={0x2043248,0x2547328},script={0x203fd5c,0x2543e3c},frame={0x2040304,0x25443e4};
static constexpr Edition cpu_rva={0x1c8edd0,0x1ca09a0};
static bool valid_cpu(void* cpu){
#ifdef GEO_TEST
    if(!engine)return true;
#endif
    return cpu==(BYTE*)engine+cpu_rva;
}
static constexpr unsigned stride=0x34,capacity=10;
struct Cars {
    uint32_t desc=0,first=0;
    BYTE route=0,count=0;
    bool operator==(const Cars& b)const{
        return desc==b.desc&&first==b.first&&route==b.route&&count==b.count;
    }
};
static bool read_cars(Cars& c){
    // EFIGS 8DF8D0 / JP 919B50 follows car 1 on rail 1, car 2 on
    // rails 2..4. Rail 4 alone follows the second train.
    if(!native_pose::fetch(rail,&c.route,1)||c.route<1||c.route>4)return false;
    c.desc=descriptors+(c.route==4?0x24:0);
    // The initializer (8D339D / 90D9D5) allocates three or five records.
    if(!native_pose::fetch(c.desc+2,&c.count,1)||(c.count!=3&&c.count!=5)||
       !native_pose::fetch(c.desc+0x18,&c.first,4)||c.first<pool)return false;
    const uint32_t offset=c.first-pool;
    if(offset%stride||offset/stride>capacity-c.count)return false;
    const auto* p=(const int8_t*)native_pose::writable_guest(c.first,c.count*stride);
    if(!p)return false;
    // The native projector derives angles from the adjacent car.
    for(int i=0;i<c.count;++i){
        int delta=p[i*stride+0x2e];
        if(delta< -1||delta>1||i+delta<0||i+delta>=c.count)return false;
    }
    return true;
}
struct XYZ {int32_t v[3];};
struct Sample {
    XYZ car[5];
    bool read(const Cars& c){
        for(unsigned i=0;i<c.count;++i)
            if(!native_pose::fetch(c.first+i*stride,&car[i],sizeof(XYZ)))return false;
        return true;
    }
    bool middle(const Cars& c,const Sample& a,const Sample& b){
        for(unsigned i=0;i<c.count;++i)for(unsigned j=0;j<3;++j){
            const int64_t x=a.car[i].v[j],y=b.car[i].v[j];
            if(std::llabs(y-x)>4096)return false; // warp, route reset or map seam
            // Round the displacement, so two cars crossing zero keep their
            // spacing even when the displacement is an odd number of units.
            car[i].v[j]=int32_t(x+(y-x)/2);
        }
        return true;
    }
};
static Cars cars;
static Sample start,end,half;
static bool enabled=false,ready=false,showing=false,inserted=false;
static uint32_t camera=0;
static uint16_t clock_before=0;
static void (__cdecl *project)(void*)=nullptr;
// The script interpolates between keyframes in 12-bit fixed point. Its
// original division is local to this one camera calculation.
using Divide=int64_t (__stdcall *)(int64_t,int64_t);
static Divide divide=nullptr;
static int64_t __stdcall fraction(int64_t elapsed,int64_t duration){
    // Intervals end at the key itself. Sampling t+1 minus half a frame
    // also works on the first segment immediately following a key.
    if(inserted&&duration>0&&duration<=65535&&elapsed>0&&elapsed<=duration*4096)elapsed-=2048;
    return divide(elapsed,duration);
}
static const CallSite<Divide,Edition> fraction_site={
    {0x8ef27b,0x928fa1},{0x1649260,0x167a8c0},fraction,&divide};
static Site projection_site() {
    return {at(0x8d477a,0x90eda8),at(0x8e5b60,0x91fb70),nullptr,&project};
}
static bool same_train(){
    Cars current;
    return read_cars(current)&&current==cars;
}
// Only the three world coordinates are borrowed. Never write the route
// cursor, speed, timers or triggers. Validate every car before the first write.
static bool show(const Sample& pose){
    if(!same_train())return false;
    BYTE* p=(BYTE*)native_pose::writable_guest(cars.first,cars.count*stride);
    if(!p)return false;
    for(unsigned i=0;i<cars.count;++i)
        if(memcmp(p+i*stride,&end.car[i],sizeof(XYZ)))return false;
    for(unsigned i=0;i<cars.count;++i)memcpy(p+i*stride,&pose.car[i],sizeof(XYZ));
    showing=true;
    return true;
}
static void restore(){
    if(!showing)return;
    showing=false;
    BYTE* p=(BYTE*)native_pose::writable_guest(cars.first,cars.count*stride);
    const auto& pose=inserted?half:start;
    if(p)for(unsigned i=0;i<cars.count;++i)
        if(!memcmp(p+i*stride,&pose.car[i],sizeof(XYZ)))memcpy(p+i*stride,&end.car[i],sizeof(XYZ));
}
static void begin(){
    inserted=sub&&loop==world_loop&&ready&&show(half);
    ready=false;
    if(!native_pose::fetch(script,&camera,4)||!native_pose::fetch(frame,&clock_before,2))camera=0;
}
static void hold_clock(){
    // Hold only the regular +1. The camera can jump to a different
    // keyframe itself. Never undo a seek, script change or route reset.
    uint32_t now=0;
    if(camera&&native_pose::fetch(script,&now,4)&&now==camera){
        auto* clock=(uint16_t*)native_pose::writable_guest(frame,2);
        if(clock&&uint16_t(*clock-clock_before)==1)*clock=clock_before;
    }
}
static bool repaint(void* cpu){
    // Use the engine's own projector for wrapping, slopes, car angles and
    // visibility. Its geometry helpers also access the global CPU and x87
    // stack directly. Preserve that block and use the free stack below SP.
    const uint32_t sp=((uint32_t*)cpu)[0x2c/4];
    if(!valid_cpu(cpu)||sp<0x200||!native_pose::writable_guest(sp-0x200,4))return false;
    auto* arg=(uint32_t*)native_pose::writable_guest(sp-4,4);
    if(!arg)return false;
    BYTE saved[0x100];
    memcpy(saved,cpu,sizeof(saved));
    *arg=cars.desc;
    ((uint32_t*)cpu)[0x2c/4]=sp-8;
    project(cpu);
    memcpy(cpu,saved,sizeof(saved));
    return true;
}
static void after_route(void* cpu,bool captured){
    if(captured&&same_train()&&end.read(cars)&&half.middle(cars,start,end)&&show(start)){
        ready=repaint(cpu);
        restore();
    }
}
static void between(void* cpu){
    hold_clock();
    if(inserted&&same_train())repaint(cpu);
    restore();
}
static void finish(){
    restore(); // also covers a skipped gate during a scene change
    inserted=false;
}
}
