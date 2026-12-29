// Real WGL submission with controllable fence latency. No game files.
#define GEO_TEST
#include "../src/geometry.cpp"

using namespace geo;
static auto& audit=battle_parity;
static unsigned polls=0;
static GLenum APIENTRY busy(GLsync,GLbitfield flags,GLuint64 timeout){
    demand(!flags&&!timeout,"fence poll must never block");
    ++polls;return GL_TIMEOUT_EXPIRED;
}
static GLenum APIENTRY fail(GLsync,GLbitfield,GLuint64){return GL_WAIT_FAILED;}
static void* APIENTRY failed_map(GLenum,GLintptr,GLsizeiptr,GLbitfield){return nullptr;}
static GLint get(GLenum name){GLint value;glGetIntegerv(name,&value);return value;}
static bool tick(bool matches=true){
    ++sources;
    glClearColor(matches,0,!matches,1);glClear(GL_COLOR_BUFFER_BIT);
    return checked_battle(3);
}
static void queue(bool matches=true){
    audit.matched=audit.warmup;
    audit.until_check=audit.lead+1;
    audit.pack.cooldown=0;
    demand(tick(matches)&&audit.pending,"queue audit");
}
int main(){
    QueryPerformanceFrequency(&frequency);
    HWND window=CreateWindowA("STATIC","Battle audit",WS_POPUP,0,0,320,180,
                              nullptr,nullptr,GetModuleHandleA(nullptr),nullptr);
    HDC drawable=GetDC(window);
    PIXELFORMATDESCRIPTOR fmt{sizeof(fmt),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};
    demand(SetPixelFormat(drawable,ChoosePixelFormat(drawable,&fmt),&fmt)&&
           wglMakeCurrent(drawable,wglCreateContext(drawable))&&initialize_gl(),"OpenGL context");
    width=current.w=previous.w=320;height=current.h=previous.h=180;
    current.mode=previous.mode=3;
    glClearColor(1,0,0,1);
    Op op{};op.clear=GL_COLOR_BUFFER_BIT;op.state=get_state(&op.raster);
    current.ops.push_back(op);
    GLuint pack=0;pGenBuffers(1,&pack);pBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
    glPixelStorei(GL_PACK_ALIGNMENT,8);glPixelStorei(GL_PACK_ROW_LENGTH,77);
    glPixelStorei(GL_PACK_SKIP_ROWS,2);glPixelStorei(GL_PACK_SKIP_PIXELS,3);
    demand(!tick(false)&&!audit.matched,"startup rejection");
    for(unsigned n=0;n<audit.warmup;++n)demand(tick()&&!audit.pending,"strict warmup");
    demand(parity_ok==audit.warmup&&parity_fail==1,"one comparison per startup frame");
    if(!audit.available()){
        audit.until_check=1;
        demand(!tick(false)&&!audit.matched,"synchronous fallback");
        puts("Verified strict battle checks without sync support");return 0;
    }
    for(int n=1;n<audit.period-audit.lead;++n)demand(tick()&&!audit.pending,"between checks");
    demand(tick()&&audit.pending&&!audit.pack.maps,"readback queued without a CPU map");
    const auto poll=audit.poll;
    audit.poll=busy;
    for(int n=1;n<audit.lead;++n)demand(tick()&&audit.pending&&!audit.pack.maps,"fence still busy");
    glFinish();audit.poll=poll;
    demand(tick()&&!audit.pending&&audit.pack.maps==1&&audit.until_check==audit.period,"poll completed");
    demand(get(GL_PIXEL_PACK_BUFFER_BINDING)==GLint(pack)&&get(GL_PACK_ALIGNMENT)==8&&
           get(GL_PACK_ROW_LENGTH)==77&&get(GL_PACK_SKIP_ROWS)==2&&get(GL_PACK_SKIP_PIXELS)==3,
           "game pack state restored");
    // A fence ready on the next tick leaves 62 ticks to the next deadline.
    queue();glFinish();
    demand(tick()&&!audit.pending&&audit.until_check==audit.period+audit.lead-1,
           "early completion preserves the original cadence");
    // A stale pass cannot rescue an invalid current frame after a timeout.
    queue();audit.poll=busy;polls=0;
    const unsigned before=audit.pack.maps;
    for(int n=1;n<audit.lead;++n)demand(tick(),"bounded wait");
    demand(!tick(false)&&polls==audit.lead&&!audit.pending&&!audit.matched&&
           audit.pack.maps==before&&audit.pack.cooldown,"deadline fallback");
    queue();audit.poll=fail;
    demand(!tick(false)&&!audit.matched&&!audit.pending,"failed fence fallback");
    audit.poll=poll;
    queue();glFinish();
    const auto map=audit.pack.map;
    audit.pack.map=failed_map;
    demand(!tick(false)&&!audit.matched&&!audit.pending,"failed map fallback");
    audit.pack.map=map;
    queue();glFinish();sources+=audit.lead;
    demand(!tick(false)&&!audit.matched&&!audit.pending,"expired audit after a gap");
    audit.poll=nullptr;audit.pack.cooldown=0;
    audit.matched=audit.warmup;audit.until_check=audit.lead+1;
    for(int i=0;i<audit.lead;++i)demand(tick()&&!audit.pending,"unsupported sync skips early audit");
    demand(!tick(false)&&!audit.matched,"unsupported sync uses original deadline");
    audit.poll=poll;
    std::string report;audit.report([&](const char* line){report=line;});
    demand(report.find("timeouts 2 | errors 2")!=std::string::npos&&!audit.timeouts,"audit statistics");
    // A card that is always late costs one check per period, never a new warmup.
    audit.pack.cooldown=0;audit.matched=audit.warmup;audit.until_check=audit.period;audit.poll=busy;
    unsigned burst=0,longest=0,total=0;
    for(int i=0;i<22*audit.period;++i){
        const unsigned passed=parity_ok;
        demand(tick()&&audit.matched>=audit.warmup,"late result keeps a matching battle trusted");
        burst=parity_ok!=passed?burst+1:0;total+=burst>0;longest=std::max(longest,burst);
    }
    demand(longest==1&&total<=22,"late results never stall consecutive frames");
    audit.poll=poll;audit.timeouts=0;
    // A delayed mismatch requires a fresh comparison of this tick.
    queue(false);glFinish();
    const auto failures=parity_fail;
    demand(tick()&&parity_fail==failures+1&&audit.matched==1,"mismatch restarts strict checks");
    queue();previous.layout_override=6;
    demand(!tick(false)&&!audit.pending&&!audit.matched,"layout change restores strict checks");
    previous.layout_override=-1;
    queue();previous.w--;
    demand(!tick(false)&&!audit.pending&&!audit.matched,"resize discards old audit");
    previous.w=width;
    queue();building.mode=1;publish();
    demand(!audit.pending&&!audit.matched,"scene change discards old audit");
    demand(glGetError()==GL_NO_ERROR,"battle audit GL state");
    forget_deleted_context();
    demand(!audit.pack.buffer&&!audit.pack.checked&&!audit.fence,"Exit drops driver objects");
    puts("Battle warmup, nonblocking audits, deadline, mismatch, GL state and scene resets passed");
}
