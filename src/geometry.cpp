#define WIN32_LEAN_AND_MEAN
#include <memory_resource>
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <xinput.h>
#include <GL/glew.h>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <memory>
#include <array>
#include <bitset>
#include <string>
#include <cstddef>
#include <atomic>
#include "update_version.h"
#include "engine_layout.h"
#include "menu_locale.h"
#ifdef GEO_NATIVE_CAPTURE
#include <winhttp.h>
#include "update_feed.h"
#include "update_slots.h"
#include "texture_feed.h"
#endif

// Geometry replay, never optical flow. All GL work stays on the game's thread.
// Unsupported frames stay native. Replay must pass an image parity test first.
namespace geo {
#if defined(GEO_STEAM_DECK)||defined(GEO_DIRECT_RENDERER)
static constexpr bool deck_renderer=true;
#else
static constexpr bool deck_renderer=false;
#endif
// The build for the Steam Deck itself: Windows uses the same renderer.
#ifdef GEO_STEAM_DECK
static constexpr bool steam_deck=true;
#else
static constexpr bool steam_deck=false;
#endif
#define API_LIST(X) \
 X(PFNGLACTIVETEXTUREPROC,ActiveTexture) X(PFNGLCLIENTACTIVETEXTUREPROC,ClientActiveTexture) \
 X(PFNGLUSEPROGRAMPROC,UseProgram) X(PFNGLGETPROGRAMIVPROC,GetProgramiv) \
 X(PFNGLGETACTIVEATTRIBPROC,GetActiveAttrib) \
 X(PFNGLGETACTIVEUNIFORMPROC,GetActiveUniform) X(PFNGLGETUNIFORMLOCATIONPROC,GetUniformLocation) \
 X(PFNGLGETUNIFORMFVPROC,GetUniformfv) X(PFNGLGETUNIFORMIVPROC,GetUniformiv) \
 X(PFNGLUNIFORM1FVPROC,Uniform1fv) X(PFNGLUNIFORM2FVPROC,Uniform2fv) \
 X(PFNGLUNIFORM3FVPROC,Uniform3fv) X(PFNGLUNIFORM4FVPROC,Uniform4fv) \
 X(PFNGLUNIFORM1IVPROC,Uniform1iv) X(PFNGLUNIFORM2IVPROC,Uniform2iv) \
 X(PFNGLUNIFORM3IVPROC,Uniform3iv) X(PFNGLUNIFORM4IVPROC,Uniform4iv) \
 X(PFNGLUNIFORMMATRIX2FVPROC,UniformMatrix2fv) X(PFNGLUNIFORMMATRIX3FVPROC,UniformMatrix3fv) \
 X(PFNGLUNIFORMMATRIX4FVPROC,UniformMatrix4fv) X(PFNGLBINDBUFFERPROC,BindBuffer) \
 X(PFNGLGENBUFFERSPROC,GenBuffers) X(PFNGLBUFFERDATAPROC,BufferData) X(PFNGLGETBUFFERPARAMETERIVPROC,GetBufferParameteriv) \
 X(PFNGLGENFRAMEBUFFERSPROC,GenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC,BindFramebuffer) \
 X(PFNGLDELETEFRAMEBUFFERSPROC,DeleteFramebuffers) X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,CheckFramebufferStatus) \
 X(PFNGLGENRENDERBUFFERSPROC,GenRenderbuffers) X(PFNGLBINDRENDERBUFFERPROC,BindRenderbuffer) \
 X(PFNGLDELETERENDERBUFFERSPROC,DeleteRenderbuffers) X(PFNGLRENDERBUFFERSTORAGEPROC,RenderbufferStorage) \
 X(PFNGLFRAMEBUFFERRENDERBUFFERPROC,FramebufferRenderbuffer) X(PFNGLBLITFRAMEBUFFERPROC,BlitFramebuffer) \
 X(PFNGLGETFRAMEBUFFERATTACHMENTPARAMETERIVPROC,GetFramebufferAttachmentParameteriv) X(PFNGLFRAMEBUFFERTEXTURE2DPROC,FramebufferTexture2D) \
 X(PFNGLBLENDFUNCSEPARATEPROC,BlendFuncSeparate) X(PFNGLBLENDEQUATIONSEPARATEPROC,BlendEquationSeparate) \
 X(PFNGLBLENDCOLORPROC,BlendColor) X(PFNGLSTENCILFUNCSEPARATEPROC,StencilFuncSeparate) \
 X(PFNGLSTENCILOPSEPARATEPROC,StencilOpSeparate) X(PFNGLSTENCILMASKSEPARATEPROC,StencilMaskSeparate)
#define DECLARE(type,name) static type p##name;
API_LIST(DECLARE)
#undef DECLARE
static bool loaded=false,inside=false,enabled=true,can_present=false,accessibility_test=false,diagnostic_trace=false,slow_capture_test=false,capture_cache_off=false;
#include "retro_settings.h"
#include "controller_bindings.h"
struct DisplaySettings {
    // Stored by earlier versions for "follow the display".
    static constexpr int auto_fps=-1;
    static constexpr int frame_rates[]={0,30,60};
    static constexpr int frame_rate_count=int(std::size(frame_rates));
    // fps_setting is the menu's choice: 0 (the game's own cadence), 30 or 60. The engine itself
    // runs at that rate (engine_rate.h) and fps stays 0: no frame is made up in between. At 30
    // only battles change, which the game draws 15 times a second. Only where the engine route
    // does not exist (the Japanese build) does fps carry the choice, and the older in-between
    // frames stand in.
    int fps=0;
    int fps_setting=60;
    bool engine=false;
    bool engine_ready=false;
    void (*engine_select)(int)=nullptr;
    int monitor_target=60;
    int fps_counter=0;
    static constexpr int min_menu_scale=70, max_menu_scale=150, menu_scale_step=10;
    int menu_scale=100;
    std::atomic<int> menu_shortcut{controller_bindings::menu};
    std::atomic<int> previous_filter_shortcut{controller_bindings::previous};
    std::atomic<int> next_filter_shortcut{controller_bindings::next};
    bool wide=true,atlas=true,field_sides=true;
    // With the wide picture, whether each kind of menu takes its width too or stays in the
    // middle as the game lays it out: the panels of a battle, and every other one (the main menu
    // and its pages, shops, results, title, saves, the small map of the world).
    bool wide_battle_menus=true,wide_menus=true;
    // The pack of sharper textures, where it is next to the game.
    bool hd_textures=true;
    // The sharp backgrounds of the fields, from the same pack, on a switch of their own.
    bool hd_backgrounds=true;
    RetroSettings retro;
    // Earlier versions also stored 90, 120 or -1 (follow the display).
    static constexpr int known_rate(int setting){return !setting||setting==30?setting:60;}
    // 60 is still experimental on the Steam Deck.
    static constexpr int default_fps=steam_deck?30:60;
    void select_fps(int setting){
        fps_setting=known_rate(setting);
        engine=fps_setting&&engine_ready;
        fps=engine_ready?0:fps_setting;
        if(engine_select)engine_select(engine?fps_setting:0);
    }
    void monitor_refresh(unsigned hz){monitor_target=hz>=119?120:hz>=89?90:hz>=59||hz<=1?60:30;}
    void load(const wchar_t* path);
} static display_settings;
// Whether the pack of sharper textures is complete next to the game, and a request for the
// drawing thread to open or close it: the menu and the download both ask.
static std::atomic<bool> hd_pack_installed{false},hd_refresh{false};
static bool deck_fixed_rate(){return deck_renderer&&(display_settings.fps==30||display_settings.fps==60);}
static bool deck_recovery_scene(int mode){
    return deck_fixed_rate()&&(mode==3||((mode==1||mode==2)&&display_settings.fps==60));
}
static std::wstring retro_ini_path;
#include "retro_panel.h"
void DisplaySettings::load(const wchar_t* path){
    const int value=GetPrivateProfileIntW(L"Display",L"FPS",default_fps,path);
    select_fps(value);
    if(value!=fps_setting)retro_panel::persist(path,retro,0,-1,retro_panel::FPS,fps_setting);
    wide=GetPrivateProfileIntW(L"Display",L"Wide",1,path)!=0;
    wide_battle_menus=GetPrivateProfileIntW(L"Display",L"WideBattleMenus",1,path)!=0;
    wide_menus=GetPrivateProfileIntW(L"Display",L"WideMenus",1,path)!=0;
    atlas=GetPrivateProfileIntW(L"Display",L"Atlas",1,path)!=0;
    field_sides=GetPrivateProfileIntW(L"Display",L"FieldSides",1,path)!=0;
    hd_textures=GetPrivateProfileIntW(L"Display",L"HDTextures",1,path)!=0;
    hd_backgrounds=GetPrivateProfileIntW(L"Display",L"HDBackgrounds",1,path)!=0;
    fps_counter=std::clamp(int(GetPrivateProfileIntW(L"Display",L"FPSCounter",0,path)),0,3);
    const int scale=std::clamp(int(GetPrivateProfileIntW(L"Menu",L"ScalePercent",100,path)),min_menu_scale,max_menu_scale);
    menu_scale=((scale+menu_scale_step/2)/menu_scale_step)*menu_scale_step;
    retro_panel::load_shortcuts(path);
    retro.load(path);
    retro_panel::update_factory_defaults(path,retro);
}
#ifdef GEO_NATIVE_CAPTURE
#include "update_menu.h"
#include "texture_pack.h"
#endif
#include "bug_report.h"
static HGLRC context;
static HDC dc;
static std::atomic<DWORD> thread{0};
static HMODULE engine;
static BOOL (WINAPI *real_swap)(HDC)=SwapBuffers;
static BOOL (WINAPI *real_delete_context)(HGLRC)=wglDeleteContext;
static FARPROC (WINAPI *real_get_proc_address)(HMODULE,LPCSTR)=GetProcAddress;
static DWORD (WINAPI *real_wait)(HANDLE,DWORD)=WaitForSingleObject;
static VOID (WINAPI *real_sleep)(DWORD)=Sleep;
static BOOL (WINAPI *real_counter)(LARGE_INTEGER*)=QueryPerformanceCounter;
static void (APIENTRY *real_draw)(GLenum,GLsizei,GLenum,const void*)=glDrawElements;
static void (APIENTRY *real_clear)(GLbitfield)=glClear;
static void (APIENTRY *real_tex_image)(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)=glTexImage2D;
static void (APIENTRY *real_tex_subimage)(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,const void*)=glTexSubImage2D;
static void (APIENTRY *real_copy_tex)(GLenum,GLint,GLenum,GLint,GLint,GLsizei,GLsizei,GLint)=glCopyTexImage2D;
static void (APIENTRY *real_delete_textures)(GLsizei,const GLuint*)=glDeleteTextures;
static PFNGLCOPYIMAGESUBDATAPROC copy_image;
static PFNGLGETPROGRAMRESOURCEIVPROC terrain_resource;
static LARGE_INTEGER frequency;
static double origin=0,period=1./30.,next_output=0,last_swap=0;
static unsigned sources=0,outputs=0,parity_ok=0,parity_fail=0,moving_draws=0;
static unsigned incoherent_draws=0;
static unsigned matched_candidates=0,singular_rejects=0;
static double replay_seconds=0,presentation_seconds=0;static unsigned replay_count=0,presentation_count=0;
// Time spent inside the system's own swap, where vertical sync waits for the screen.
static double real_swap_seconds=0;
static double capture_seconds=0,matching_seconds=0,parity_seconds=0;static unsigned capture_count=0,matching_count=0;
static unsigned waits=0;
static HANDLE output_timer=nullptr;
static int width=0,height=0,stencil_bits=0;
static int saved_interval=1;static bool interval_changed=false;
static BOOL (WINAPI *set_interval)(int);
// Keep the last verified wide layout briefly. The swap interval belongs to
// the display mode and can remain stable even after that layout expires.
struct DeckSwapInterval {
    int mode=0, w=0, h=0;
    unsigned grace=0, held=0, changes=0, failures=0;
    double until=0, retry_after=0;
    bool within(int scene,int width,int height,double time)const{
        return scene&&mode==scene&&width==w&&height==h&&grace&&time<until;
    }
    bool keep(int scene,int width,int height,bool valid,double time){
        if(valid&&scene){
            mode=scene;w=width;h=height;grace=3;until=time+.3;
        }else if(scene&&mode==scene&&w==width&&h==height){
            if(grace)--grace;
            ++held;return true;
        }else{
            mode=0;grace=0;
        }
        return valid;
    }
};
static DeckSwapInterval deck_interval;
// Keep a brief native fallback from toggling the driver's presentation mode
// twice during a camera change, while restoring the original setting promptly.
static double windows_interval_until=0,windows_interval_retry=0;
static const unsigned MAX_VERTICES=300000,MAX_OPS=12000;

static double now() { LARGE_INTEGER t;QueryPerformanceCounter(&t);return double(t.QuadPart)/frequency.QuadPart; }
static void log(const char *s) {FILE*f=fopen("FF8_geometry.log","a");if(f){fputs(s,f);fclose(f);}}
static void demand(bool ok,const char *s) {if(!ok)throw std::runtime_error(s);}
static void cap(GLenum name,bool on) {if(on)glEnable(name);else glDisable(name);}
static void APIENTRY qa_gl_message(GLenum,GLenum type,GLuint,GLenum,GLsizei len,const GLchar*msg,const void*){
    if(type!=GL_DEBUG_TYPE_ERROR||len<=0)return;
    static std::vector<std::string> seen;std::string s(msg,(size_t)std::min(len,512));
    if(seen.size()>=24||std::find(seen.begin(),seen.end(),s)!=seen.end())return;seen.push_back(s);
    log("QA GL: ");log(s.c_str());log("\n");
}
static void initialize_deck_bindings();
static void initialize_capture_observers();
static void forget_client_arrays();
static void forget_fixed_state();
// The mod's own unit changes, so the followed active unit stays right while
// the mod draws.
static PFNGLACTIVETEXTUREPROC real_mod_active_texture=nullptr;
static void note_mod_active_texture(GLenum unit);
static void APIENTRY mod_active_texture(GLenum unit){real_mod_active_texture(unit);note_mod_active_texture(unit);}
static bool initialize_gl() {
#define LOAD(type,name) p##name=(type)wglGetProcAddress("gl" #name);if((uintptr_t)p##name<=3 || (uintptr_t)p##name==UINTPTR_MAX)return false;
    API_LIST(LOAD)
#undef LOAD
    if(!deck_renderer){real_mod_active_texture=pActiveTexture;pActiveTexture=mod_active_texture;}
    QueryPerformanceFrequency(&frequency);context=wglGetCurrentContext();dc=wglGetCurrentDC();thread=GetCurrentThreadId();
    // The first intercepted draw can already target a game-owned FBO.
    // Backbuffer backups must match the window, including its stencil plane.
    GLint draw_target=0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw_target);
    if(draw_target)pBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glGetIntegerv(GL_STENCIL_BITS,&stencil_bits);
    if(draw_target)pBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw_target);
    loaded=true;forget_client_arrays();forget_fixed_state();
    terrain_resource=nullptr;
    if(!deck_renderer){
        static bool described=false;
        if(!described){
            described=true;
            const char* version=(const char*)glGetString(GL_VERSION);
            const char* renderer=(const char*)glGetString(GL_RENDERER);
            char driver[320];
            snprintf(driver,sizeof(driver),"OpenGL renderer %.160s | version %.120s\n",
                renderer?renderer:"unknown",version?version:"unknown");
            log(driver);
        }
        // Observe framebuffer binds and shader links through the engine's own
        // GLEW entries. Each observer verifies its slot first; when one does
        // not match, the capture keeps querying the driver on every draw.
        if(!capture_cache_off)initialize_capture_observers();
        else log("capture state observers disabled by diagnostic marker\n");
    }
    if(deck_renderer){
        initialize_deck_bindings();
        int major=0,minor=0;
        const char* version=(const char*)glGetString(GL_VERSION);
        const char* renderer=(const char*)glGetString(GL_RENDERER);
        char driver[320];
        snprintf(driver,sizeof(driver),"Deck OpenGL renderer %.160s | version %.120s\n",
            renderer?renderer:"unknown",version?version:"unknown");
        log(driver);
        if(version&&sscanf(version,"%d.%d",&major,&minor)==2&&(major>4||(major==4&&minor>=3))){
            auto proc=wglGetProcAddress("glGetProgramResourceiv");
            if((uintptr_t)proc>3&&(uintptr_t)proc!=UINTPTR_MAX)terrain_resource=(PFNGLGETPROGRAMRESOURCEIVPROC)proc;
        }
    }
    if(diagnostic_trace){auto callback=(PFNGLDEBUGMESSAGECALLBACKPROC)wglGetProcAddress("glDebugMessageCallback");
        if((uintptr_t)callback>3&&(uintptr_t)callback!=UINTPTR_MAX){glEnable(GL_DEBUG_OUTPUT);glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);callback(qa_gl_message,nullptr);}}
    if(!output_timer)output_timer=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_MODIFY_STATE|SYNCHRONIZE);
    copy_image=(PFNGLCOPYIMAGESUBDATAPROC)wglGetProcAddress("glCopyImageSubData");
    set_interval=(BOOL(WINAPI*)(int))wglGetProcAddress("wglSwapIntervalEXT");
    auto get_interval=(int(WINAPI*)())wglGetProcAddress("wglGetSwapIntervalEXT");
    if((uintptr_t)get_interval>3&&(uintptr_t)get_interval!=UINTPTR_MAX)saved_interval=get_interval();
    return true;
}

#include "deck_world_bindings.h"
#include "deck_programs.h"
#include "glew_state.h"
static void note_mod_active_texture(GLenum unit){glew_state::active=GLint(unit);}
struct Uniform {
    GLint location;GLenum type;std::array<float,16> f{};std::array<GLint,4> i{};
};
struct UniformShape {unsigned floats,integers;};
static UniformShape uniform_shape(GLenum type){
    switch(type) {
    case GL_FLOAT:return {1,0};case GL_FLOAT_VEC2:return {2,0};case GL_FLOAT_VEC3:return {3,0};
    case GL_FLOAT_VEC4:case GL_FLOAT_MAT2:return {4,0};
    case GL_FLOAT_MAT3:return {9,0};case GL_FLOAT_MAT4:return {16,0};
    case GL_INT:case GL_BOOL:case GL_SAMPLER_2D:return {0,1};
    case GL_INT_VEC2:case GL_BOOL_VEC2:return {0,2};
    case GL_INT_VEC3:case GL_BOOL_VEC3:return {0,3};
    case GL_INT_VEC4:case GL_BOOL_VEC4:return {0,4};
    default:throw std::runtime_error("unsupported shader uniform type");}
}
static bool same_uniform(const Uniform& a,const Uniform& b){
    if(a.location!=b.location||a.type!=b.type)return false;
    const auto shape=uniform_shape(a.type);
    return std::equal(a.f.begin(),a.f.begin()+shape.floats,b.f.begin())&&
           std::equal(a.i.begin(),a.i.begin()+shape.integers,b.i.begin());
}
static void read_uniform(GLuint program,GLint location,GLenum type,std::vector<Uniform>& out){
    auto& u=out.emplace_back();u.location=location;u.type=type;
    if(uniform_shape(type).integers){pGetUniformiv(program,u.location,u.i.data());
        if(type==GL_SAMPLER_2D)demand(u.i[0]>=0&&u.i[0]<4,"sampler outside captured units");}
    else pGetUniformfv(program,u.location,u.f.data());
}
static bool deck_battle_capture();
static std::vector<Uniform> uniforms(GLuint program,unsigned* inputs=nullptr,bool terrain=false) {
    if(inputs)*inputs=program?1u:127u;
    std::vector<Uniform> out;if(!program)return out;
    // Locations and input semantics belong to the link. Values (including
    // sampler unit selections) still belong to the individual draw.
    // Reflection describes the linked shader for every primitive type.
    // Fields submit many tile strips and quads through the same program.
    const bool cache=inputs&&(!deck_renderer||deck_battle_capture()||display_settings.fps==60)&&deck_programs::available();
    if(cache){
        auto entry=deck_programs::layouts.find(program);
        if(entry!=deck_programs::layouts.end()){
            *inputs=entry->second.inputs;out.reserve(entry->second.uniforms.size());
            for(const auto& spec:entry->second.uniforms)read_uniform(program,spec.first,spec.second,out);
            return out;
        }
    }
    GLint count=0,attrs=0;pGetProgramiv(program,GL_ACTIVE_UNIFORMS,&count);pGetProgramiv(program,GL_ACTIVE_ATTRIBUTES,&attrs);
    demand(count<=128 && attrs<=16,"shader attribute/uniform count unsupported");
    for(GLint j=0;j<attrs;j++) {char name[256];GLsizei len;GLint size;GLenum type;
        pGetActiveAttrib(program,j,sizeof(name),&len,&size,&type,name);
        unsigned bit=!strcmp(name,"gl_Vertex")?1u:!strcmp(name,"gl_Normal")?2u:!strcmp(name,"gl_Color")?4u:0u;
        static const char* const coordinates[]={"gl_MultiTexCoord0","gl_MultiTexCoord1","gl_MultiTexCoord2","gl_MultiTexCoord3"};
        if(!bit)for(int unit=0;unit<4;unit++)if(!strcmp(name,coordinates[unit])){bit=8u<<unit;break;}
        demand(bit!=0,"shader uses unsupported generic attributes");if(inputs)*inputs|=bit;}
    out.reserve(count);
    for(GLint j=0;j<count;j++) {
        // Query the linked interface on this draw so relinks and reused program
        // names are safe. Arrays retain the name-based per-element lookup.
        if(terrain&&terrain_resource){
            constexpr GLenum properties[]={GL_TYPE,GL_ARRAY_SIZE,GL_LOCATION};
            GLint values[3]={};GLsizei returned=0;
            terrain_resource(program,GL_UNIFORM,j,3,properties,3,&returned,values);
            demand(returned==3,"terrain uniform reflection failed");
            if(values[2]<0)continue;
            if(values[1]==1){read_uniform(program,values[2],values[0],out);continue;}
        }
        char name[256];GLsizei len=0;GLint size=0;GLenum type=0;
        pGetActiveUniform(program,j,sizeof(name),&len,&size,&type,name);
        demand(len>0 && len<255 && size>0 && size<=128,"uniform shape unsupported");
        for(GLint element=0;element<size;element++) {
            char indexed[300];const char *key=name;
            if(size>1) {char *bracket=strstr(name,"[0]");demand(bracket,"uniform array name unsupported");
                snprintf(indexed,sizeof(indexed),"%.*s[%d]%s",int(bracket-name),name,element,bracket+3);key=indexed;}
            const GLint location=pGetUniformLocation(program,key);
            if(location>=0)read_uniform(program,location,type,out);
        }
    }
    if(cache){
        deck_programs::Layout layout;layout.inputs=*inputs;layout.uniforms.reserve(out.size());
        for(const auto& u:out)layout.uniforms.emplace_back(u.location,u.type);
        deck_programs::layouts.emplace(program,std::move(layout));
    }
    return out;
}
static void apply_uniforms(GLuint program,const std::vector<Uniform>& values,const std::vector<Uniform>* previous=nullptr) {
    if(!previous)pUseProgram(program);
    for(size_t index=0;index<values.size();++index){
        const auto& u=values[index];
        if(previous&&index<previous->size()){
            const auto& before=(*previous)[index];
            if(same_uniform(u,before))continue;
        }
        const GLfloat*f=u.f.data();const GLint*i=u.i.data();
        switch(u.type){
        case GL_FLOAT:pUniform1fv(u.location,1,f);break;case GL_FLOAT_VEC2:pUniform2fv(u.location,1,f);break;
        case GL_FLOAT_VEC3:pUniform3fv(u.location,1,f);break;case GL_FLOAT_VEC4:pUniform4fv(u.location,1,f);break;
        case GL_FLOAT_MAT2:pUniformMatrix2fv(u.location,1,GL_FALSE,f);break;
        case GL_FLOAT_MAT3:pUniformMatrix3fv(u.location,1,GL_FALSE,f);break;
        case GL_FLOAT_MAT4:pUniformMatrix4fv(u.location,1,GL_FALSE,f);break;
        case GL_INT:case GL_BOOL:case GL_SAMPLER_2D:pUniform1iv(u.location,1,i);break;
        case GL_INT_VEC2:case GL_BOOL_VEC2:pUniform2iv(u.location,1,i);break;
        case GL_INT_VEC3:case GL_BOOL_VEC3:pUniform3iv(u.location,1,i);break;
        case GL_INT_VEC4:case GL_BOOL_VEC4:pUniform4iv(u.location,1,i);break;
        }
    }
}

struct Surface {GLuint fbo=0,color=0,depth=0;int w=0,h=0;bool texture=false,has_depth=false,has_stencil=false;GLenum format=0;};
static void release(Surface&s){
    if(s.fbo)pDeleteFramebuffers(1,&s.fbo);
    if(s.color){if(s.texture)glDeleteTextures(1,&s.color);else pDeleteRenderbuffers(1,&s.color);}
    if(s.depth)pDeleteRenderbuffers(1,&s.depth);s=Surface{};
}
static bool resize(Surface&s,int w,int h,bool depth=true,bool texture=false,GLenum format=GL_RGBA8,int stencil=-1) {
    bool packed=depth&&(stencil<0?stencil_bits>0:stencil!=0);
    if(s.w==w&&s.h==h&&s.has_depth==depth&&s.has_stencil==packed&&s.format==format)return false;
    GLint r,d,b,tex;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&r);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&d);glGetIntegerv(GL_RENDERBUFFER_BINDING,&b);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
    if(!s.fbo)pGenFramebuffers(1,&s.fbo);s.texture=texture;
    pBindFramebuffer(GL_FRAMEBUFFER,s.fbo);
    if(texture){if(!s.color)glGenTextures(1,&s.color);glBindTexture(GL_TEXTURE_2D,s.color);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        pFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.color,0);
    }else{if(!s.color)pGenRenderbuffers(1,&s.color);pBindRenderbuffer(GL_RENDERBUFFER,s.color);
        pRenderbufferStorage(GL_RENDERBUFFER,format,w,h);pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,s.color);}
    if(depth){if(!s.depth)pGenRenderbuffers(1,&s.depth);pBindRenderbuffer(GL_RENDERBUFFER,s.depth);
        pRenderbufferStorage(GL_RENDERBUFFER,packed?GL_DEPTH24_STENCIL8:GL_DEPTH_COMPONENT24,w,h);
        pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,s.depth);
        pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,packed?s.depth:0);}
    else {pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,0);pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,0);}
    glDrawBuffer(GL_COLOR_ATTACHMENT0);glReadBuffer(GL_COLOR_ATTACHMENT0);
    bool complete=pCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    pBindFramebuffer(GL_READ_FRAMEBUFFER,r);pBindFramebuffer(GL_DRAW_FRAMEBUFFER,d);pBindRenderbuffer(GL_RENDERBUFFER,b);glBindTexture(GL_TEXTURE_2D,tex);
    demand(complete,"framebuffer creation failed");s.w=w;s.h=h;s.has_depth=depth;s.has_stencil=packed;s.format=format;
    return true;
}
static void blit(GLuint from,GLuint to,int w,int h,int tw,int th,GLbitfield bits,int inset_x=0,int inset_y=0,int dest_y=0,int dest_x=0) {
    GLint r,d,rb,db;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&r);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&d);
    glGetIntegerv(GL_READ_BUFFER,&rb);glGetIntegerv(GL_DRAW_BUFFER,&db);
    glPushAttrib(GL_SCISSOR_BIT);glDisable(GL_SCISSOR_TEST);
    pBindFramebuffer(GL_READ_FRAMEBUFFER,from);pBindFramebuffer(GL_DRAW_FRAMEBUFFER,to);
    glReadBuffer(from?GL_COLOR_ATTACHMENT0:GL_BACK);glDrawBuffer(to?GL_COLOR_ATTACHMENT0:GL_BACK);
    pBlitFramebuffer(inset_x,inset_y,w-inset_x,h-inset_y,dest_x,dest_y,dest_x+tw,dest_y+th,bits,
                     (inset_x||inset_y)?GL_LINEAR:GL_NEAREST);
    pBindFramebuffer(GL_READ_FRAMEBUFFER,r);pBindFramebuffer(GL_DRAW_FRAMEBUFFER,d);
    glReadBuffer(rb);glDrawBuffer(db);glPopAttrib();
}
static GLbitfield all_buffers(){return GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|(stencil_bits?GL_STENCIL_BUFFER_BIT:0);}
#include "retro_display.h"
struct TextureParameters {
    GLint min_filter,mag_filter,wrap_s,wrap_t,base_level,max_level;
    GLfloat border[4],min_lod,max_lod,lod_bias;
};
static TextureParameters texture_parameters(){
    TextureParameters p{};
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&p.min_filter);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&p.mag_filter);
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&p.wrap_s);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&p.wrap_t);
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,&p.base_level);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,&p.max_level);
    glGetTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,p.border);glGetTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_MIN_LOD,&p.min_lod);
    glGetTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_MAX_LOD,&p.max_lod);glGetTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_LOD_BIAS,&p.lod_bias);return p;
}
// Windows: sampling parameters of a game texture rarely change. Keep the
// values read once per texture and frame. Any parameter call or attribute
// restore by the game, and every intermediate presentation, clears them.
static std::unordered_map<GLuint,TextureParameters> parameter_cache;
// Diagnostics for FF8_geometry_query_count.enabled.
static struct ParameterEvents {unsigned engine_pop=0,own_pop_all=0,own_pop_erase=0,misses=0,frame=0,present=0;} parameter_events;
static bool parameter_cache_enabled=false;
// Diagnostic marker FF8_geometry_cache_check.enabled: compare every cached
// answer with a fresh driver query and count differences in the log.
static bool cache_check=false;
// Each cache compares one answer in this many with the driver (512: about
// fifteen checks a second on a busy scene); a mismatch turns it off.
static constexpr unsigned cache_sample_mask=511;
static struct CacheCheckStats {unsigned parameters=0,parameter_mismatches=0,targets=0,target_mismatches=0,arrays=0,array_mismatches=0,fixed=0,fixed_mismatches=0,
    bindings=0,binding_mismatches=0,stencil=0,stencil_mismatches=0;} cache_check_stats;
static void (APIENTRY *real_tex_parameteri)(GLenum,GLenum,GLint)=glTexParameteri;
static void (APIENTRY *real_pop_attrib)()=glPopAttrib;
// The texture bound to each unit, followed through the engine's binds and
// the mod's own while the active unit is known (GLEW observers and the mod's
// active-texture wrapper); -1 when unknown. A sample of the values used in
// a capture is compared with the driver.
static GLint unit_binding[4]={-1,-1,-1,-1};
static bool binding_tracking=false,own_texture_state=false;
static void forget_bindings(){for(auto& b:unit_binding)b=-1;}
static GLint tracked_active_texture();
static int known_unit(){
    if(!binding_tracking||!glew_state::installed)return -1;
    const int unit=tracked_active_texture()-GL_TEXTURE0;
    return unit>=0&&unit<4?unit:-1;
}
static void bound_texture(GLenum target,GLuint id){
    if(target!=GL_TEXTURE_2D||!binding_tracking)return;
    const int unit=glew_state::installed&&glew_state::active>=0?glew_state::active-GL_TEXTURE0:-1;
    if(unit>=0&&unit<4)unit_binding[unit]=GLint(id);else forget_bindings();
}
static GLint active_binding(){
    const int unit=known_unit();
    if(unit<0){GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);return id;}
    if(unit_binding[unit]<0)glGetIntegerv(GL_TEXTURE_BINDING_2D,&unit_binding[unit]);
    return unit_binding[unit];
}
// Sampling parameters survive mod presentations only while every change to
// them and every bind is followed: the engine's and the mod's.
static bool parameters_persist(){return parameter_cache_enabled&&binding_tracking&&own_texture_state&&glew_state::installed;}
// A parameter set on the bound texture updates its cached entry in place.
static void parameter_changed(GLenum target,GLenum name,const GLint* i,const GLfloat* f){
    if(target!=GL_TEXTURE_2D||parameter_cache.empty())return;
    auto found=parameter_cache.find(GLuint(active_binding()));
    if(found==parameter_cache.end())return;
    auto& p=found->second;
    GLint* integer=nullptr;GLfloat* real=nullptr;
    switch(name){
    case GL_TEXTURE_MIN_FILTER:integer=&p.min_filter;break;
    case GL_TEXTURE_MAG_FILTER:integer=&p.mag_filter;break;
    case GL_TEXTURE_WRAP_S:integer=&p.wrap_s;break;
    case GL_TEXTURE_WRAP_T:integer=&p.wrap_t;break;
    case GL_TEXTURE_BASE_LEVEL:integer=&p.base_level;break;
    case GL_TEXTURE_MAX_LEVEL:integer=&p.max_level;break;
    case GL_TEXTURE_MIN_LOD:real=&p.min_lod;break;
    case GL_TEXTURE_MAX_LOD:real=&p.max_lod;break;
    case GL_TEXTURE_LOD_BIAS:real=&p.lod_bias;break;
    case GL_TEXTURE_BORDER_COLOR:
        if(f){memcpy(p.border,f,sizeof(p.border));return;}
        break;
    default:break;
    }
    if(integer&&i){*integer=*i;return;}
    if(real&&i){*real=GLfloat(*i);return;}
    if(real&&f){*real=*f;return;}
    // Float enums, integer colours and anything else: read it again.
    parameter_cache.erase(found);
}
static void (APIENTRY *real_bind_texture)(GLenum,GLuint)=glBindTexture;
static void APIENTRY bind_texture_hook(GLenum target,GLuint id){real_bind_texture(target,id);bound_texture(target,id);}
static void APIENTRY tex_parameteri_hook(GLenum target,GLenum name,GLint value){
    real_tex_parameteri(target,name,value);parameter_changed(target,name,&value,nullptr);
}
static void (APIENTRY *real_tex_parameterf)(GLenum,GLenum,GLfloat)=glTexParameterf;
static void (APIENTRY *real_tex_parameterfv)(GLenum,GLenum,const GLfloat*)=glTexParameterfv;
static void (APIENTRY *real_tex_parameteriv)(GLenum,GLenum,const GLint*)=glTexParameteriv;
static void APIENTRY tex_parameterf_hook(GLenum target,GLenum name,GLfloat value){
    real_tex_parameterf(target,name,value);parameter_changed(target,name,nullptr,&value);
}
static void APIENTRY tex_parameterfv_hook(GLenum target,GLenum name,const GLfloat* value){
    real_tex_parameterfv(target,name,value);parameter_changed(target,name,nullptr,value);
}
static void APIENTRY tex_parameteriv_hook(GLenum target,GLenum name,const GLint* value){
    real_tex_parameteriv(target,name,value);
    // An integer border colour is normalized by the driver.
    if(name==GL_TEXTURE_BORDER_COLOR){if(target==GL_TEXTURE_2D)parameter_changed(target,GL_TEXTURE_RESIDENT,nullptr,nullptr);}
    else parameter_changed(target,name,value,nullptr);
}
static void APIENTRY pop_attrib_hook();
// The mod's own texture calls, observed through its own imports.
static void (APIENTRY *own_bind_texture)(GLenum,GLuint)=glBindTexture;
static void (APIENTRY *own_tex_parameteri)(GLenum,GLenum,GLint)=glTexParameteri;
static void (APIENTRY *own_tex_parameterf)(GLenum,GLenum,GLfloat)=glTexParameterf;
static void (APIENTRY *own_tex_parameterfv)(GLenum,GLenum,const GLfloat*)=glTexParameterfv;
static void (APIENTRY *own_tex_parameteriv)(GLenum,GLenum,const GLint*)=glTexParameteriv;
static void (APIENTRY *own_push_attrib)(GLbitfield)=glPushAttrib;
static void (APIENTRY *own_pop_attrib)()=glPopAttrib;
static void APIENTRY own_bind_texture_hook(GLenum target,GLuint id){own_bind_texture(target,id);bound_texture(target,id);}
static void APIENTRY own_tex_parameteri_hook(GLenum target,GLenum name,GLint value){
    own_tex_parameteri(target,name,value);parameter_changed(target,name,&value,nullptr);
}
static void APIENTRY own_tex_parameterf_hook(GLenum target,GLenum name,GLfloat value){
    own_tex_parameterf(target,name,value);parameter_changed(target,name,nullptr,&value);
}
static void APIENTRY own_tex_parameterfv_hook(GLenum target,GLenum name,const GLfloat* value){
    own_tex_parameterfv(target,name,value);parameter_changed(target,name,nullptr,value);
}
static void APIENTRY own_tex_parameteriv_hook(GLenum target,GLenum name,const GLint* value){
    own_tex_parameteriv(target,name,value);
    if(name==GL_TEXTURE_BORDER_COLOR){if(target==GL_TEXTURE_2D)parameter_changed(target,GL_TEXTURE_RESIDENT,nullptr,nullptr);}
    else parameter_changed(target,name,value,nullptr);
}
// A texture attribute restore brings back the bindings, the active unit and
// the parameters of the textures bound at the push. Those textures are read
// again; unknown bindings at the push forget every parameter. Other
// attribute groups leave textures alone.
struct SavedTextures {bool texture=false;GLint binding[4],active=-1;};
static std::vector<SavedTextures> own_attrib_stack,engine_attrib_stack;
static bool engine_pushes_observed=false;
static void pushed_attributes(std::vector<SavedTextures>& stack,GLbitfield mask){
    SavedTextures saved;saved.texture=(mask&GL_TEXTURE_BIT)!=0;
    if(saved.texture&&loaded&&parameters_persist()){
        const GLint active=tracked_active_texture();
        for(int j=0;j<4;j++)if(unit_binding[j]<0){pActiveTexture(GL_TEXTURE0+j);glGetIntegerv(GL_TEXTURE_BINDING_2D,&unit_binding[j]);}
        pActiveTexture(active);
    }
    memcpy(saved.binding,unit_binding,sizeof(saved.binding));saved.active=glew_state::active;
    if(stack.size()<64)stack.push_back(saved);else stack.clear();
}
static void popped_attributes(std::vector<SavedTextures>& stack){
    if(stack.empty()){++parameter_events.own_pop_all;parameter_cache.clear();forget_bindings();glew_state::active=-1;return;}
    const SavedTextures saved=stack.back();stack.pop_back();
    if(!saved.texture)return;
    bool all_known=true;
    for(GLint id:saved.binding){if(id<0)all_known=false;else if(id)parameter_cache.erase(GLuint(id));}
    if(!all_known){++parameter_events.own_pop_all;parameter_cache.clear();}else ++parameter_events.own_pop_erase;
    memcpy(unit_binding,saved.binding,sizeof(unit_binding));
    glew_state::active=saved.active;
}
static void APIENTRY own_push_attrib_hook(GLbitfield mask){own_push_attrib(mask);pushed_attributes(own_attrib_stack,mask);}
static void APIENTRY own_pop_attrib_hook(){own_pop_attrib();popped_attributes(own_attrib_stack);}
static void (APIENTRY *real_push_attrib)(GLbitfield)=glPushAttrib;
static std::unordered_map<unsigned,unsigned> engine_push_masks; // query_count diagnostics
static void APIENTRY push_attrib_hook(GLbitfield mask);
// Binding of the active unit for a capture.
static GLint sampled_binding(){
    const int unit=known_unit();
    if(unit<0){GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);return id;}
    GLint& known=unit_binding[unit];
    if(known<0){glGetIntegerv(GL_TEXTURE_BINDING_2D,&known);return known;}
    static unsigned reads=0;
    if(cache_check||(++reads&cache_sample_mask)==0){
        GLint fresh=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&fresh);
        if(cache_check)++cache_check_stats.bindings;
        if(fresh!=known){
            if(cache_check){
                ++cache_check_stats.binding_mismatches;
                char line[96];snprintf(line,sizeof(line),"binding mismatch unit %d: %d cached %d\n",unit,fresh,known);log(line);
            }else{
                binding_tracking=false;forget_bindings();parameter_cache.clear();
                log("texture binding tracking mismatch; reading bindings on every draw for this session\n");
                return fresh;
            }
            known=fresh;
        }
    }
    return known;
}
static bool own_texture_names_observed();
static TextureParameters bound_texture_parameters(GLuint id){
    if(deck_renderer||!parameter_cache_enabled)return texture_parameters();
    auto found=parameter_cache.find(id);
    if(found!=parameter_cache.end()){
        static unsigned parameter_reads=0;
        if(cache_check||(++parameter_reads&cache_sample_mask)==0){
            if(cache_check)++cache_check_stats.parameters;
            const auto fresh=texture_parameters();
            if(memcmp(&fresh,&found->second,sizeof(fresh))){
                if(cache_check){
                    ++cache_check_stats.parameter_mismatches;
                    const auto& c=found->second;char line[200];
                    snprintf(line,sizeof(line),"parameter mismatch texture %u | min %x/%x mag %x/%x wrap %x,%x/%x,%x levels %d,%d/%d,%d\n",id,
                        fresh.min_filter,c.min_filter,fresh.mag_filter,c.mag_filter,fresh.wrap_s,fresh.wrap_t,c.wrap_s,c.wrap_t,
                        fresh.base_level,fresh.max_level,c.base_level,c.max_level);
                    log(line);
                }
                else{parameter_cache_enabled=false;parameter_cache.clear();
                    log("texture parameter cache mismatch; reading parameters on every draw for this session\n");return fresh;}
                found->second=fresh;
            }
        }
        return found->second;
    }
    const auto values=texture_parameters();
    ++parameter_events.misses;
    if(parameter_cache.size()>=512)parameter_cache.clear();
    parameter_cache.emplace(id,values);
    return values;
}
static void apply_texture_parameters(const TextureParameters&p){
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,p.min_filter);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,p.mag_filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,p.wrap_s);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,p.wrap_t);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,p.base_level);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,p.max_level);
    glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,p.border);glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MIN_LOD,p.min_lod);
    glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAX_LOD,p.max_lod);glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_LOD_BIAS,p.lod_bias);
}
// Reuse only storage from released, single-level colour snapshots. Every
// checkout still copies all pixels from this native draw. At most 32 MiB.
struct SpareTexture {GLuint id=0;GLint w=0,h=0,format=0;};
static std::array<SpareTexture,32> spare_textures{};
static unsigned reused_storage=0;
struct TextureCopy {
    GLuint id=0;
    SpareTexture storage{};
    bool checked_map_detail=false,eligible_map_detail=false;
    ~TextureCopy(){if(context&&wglGetCurrentContext()==context){
        if(id&&storage.id)for(auto& slot:spare_textures)if(!slot.id){slot=storage;id=0;break;}
        if(id)glDeleteTextures(1,&id);
    }}
};
static std::unordered_map<GLuint,std::shared_ptr<TextureCopy>> texture_cache;
static unsigned texture_copies=0,texture_updates=0;
struct TextureState {GLint id=0,env=GL_MODULATE;bool enabled=false;float matrix[16];TextureParameters parameters{};std::shared_ptr<TextureCopy> copy;};
#include "texture_transfer.h"
#include "fps_counter.h"
#include "retro_panel_draw.h"
#include "chocobo_notice_sound.h"
#include "update_notice.h"
static std::shared_ptr<TextureCopy> freeze_texture(GLuint id){
    auto found=texture_cache.find(id);if(found!=texture_cache.end())return found->second;
    demand((uintptr_t)copy_image>3&&(uintptr_t)copy_image!=UINTPTR_MAX,"texture snapshots require copy image support");
    GLint old,pbo;glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);
    auto snapshot=std::make_shared<TextureCopy>();
    SpareTexture reusable{};
    // Do not misattribute a game/driver error from an earlier draw to this copy.
    // Output validation still compares the full rendered scene on every native frame.
    GLenum prior=glGetError();if(prior&&accessibility_test){static bool once=false;if(!once){once=true;char msg[80];snprintf(msg,sizeof(msg),"QA error pending before texture copy: 0x%x\n",prior);log(msg);}}
    pBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
    try{
        for(int level=0;level<15;level++){
            glBindTexture(GL_TEXTURE_2D,id);GLint w,h,format;
            glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_WIDTH,&w);glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_HEIGHT,&h);
            if(!w||!h)break;
            demand(w<=16384&&h<=16384,"texture snapshot dimensions unsupported");
            glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_INTERNAL_FORMAT,&format);
            bool allocated=false;
            if(level==0){
                if(w<=512&&h<=512&&(format==GL_RGB8||format==GL_RGBA8)){
                    GLint mip=0,base=0;
                    glGetTexLevelParameteriv(GL_TEXTURE_2D,1,GL_TEXTURE_WIDTH,&mip);
                    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,&base);
                    if(!mip&&base==0){
                        for(auto& slot:spare_textures)if(slot.id&&slot.w==w&&slot.h==h&&slot.format==format){
                            snapshot->id=slot.id;slot={};allocated=true;reused_storage++;break;
                        }
                        reusable={0,w,h,format};
                    }
                }
                if(!snapshot->id)glGenTextures(1,&snapshot->id);
            }
            glBindTexture(GL_TEXTURE_2D,snapshot->id);
            GLenum fmt,type;transfer_format(format,fmt,type);
            if(!allocated)real_tex_image(GL_TEXTURE_2D,level,format,w,h,0,fmt,type,nullptr);
            else{
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,0);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,1000);
            }
            // CopyImageSubData requires complete texture objects. A single
            // level filter avoids incompleteness while mip levels are allocated.
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            GLint min_filter;glBindTexture(GL_TEXTURE_2D,id);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&min_filter);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            copy_image(id,GL_TEXTURE_2D,level,0,0,0,snapshot->id,GL_TEXTURE_2D,level,0,0,0,w,h,1);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,min_filter);
            GLenum copy_error=glGetError();if(copy_error){
                if(accessibility_test){static int notice=0;if(notice++<8){char msg[160];snprintf(msg,sizeof(msg),"QA texture transfer id=%u format=%x level=%d %dx%d error=%x\n",id,format,level,w,h,copy_error);log(msg);}}
                copy_level_readback(id,snapshot->id,level,w,h,format,fmt,type);}
            if(w==1&&h==1)break;
        }
        if(!snapshot->id)glGenTextures(1,&snapshot->id);
        GLenum error=glGetError();demand(error==GL_NO_ERROR,"texture content snapshot failed");
    }catch(...){glBindTexture(GL_TEXTURE_2D,old);pBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);throw;}
    glBindTexture(GL_TEXTURE_2D,old);pBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);
    if(reusable.w){reusable.id=snapshot->id;snapshot->storage=reusable;}
    texture_cache[id]=snapshot;texture_copies++;return snapshot;
}
static void invalidate_texture(GLenum target){
    if(inside||!loaded||target!=GL_TEXTURE_2D||wglGetCurrentContext()!=context)return;
    if(texture_cache.empty())return;
    const GLint id=active_binding();if(texture_cache.erase(id))texture_updates++;
}
// Experiment (texture sharpness): with the marker FF8_geometry_texdump.enabled every picture the
// game uploads is written once, by its content, to the folder FF8_texdump, with a line in
// index.txt saying where it was seen. With the marker FF8_geometry_texhd.enabled, a 256x256 page
// whose first columns have a file in the folder FF8_texhd (<content>_w<columns>_<width>x<height>.raw,
// four channels in the order of the upload) is uploaded from that file instead, at the file's
// size. The content is told by the colours at five bits a channel, as the game's files hold
// them, and by the first columns alone, because the last page of a texture ends with whatever
// else is in the game's video memory.
static bool native_texture_filter(GLuint program);
static GLint tracked_program();
static int current_field_id();      // the field the game is in, or -1 (defined with the engine's layout)
static bool current_scene_is_field();
namespace texture_dump {
static int game_mode_now();
static int state=-1;static unsigned written=0;static unsigned long long bytes_written=0;
static std::unordered_set<uint64_t> seen;
static uint64_t fnv(uint64_t h,const void*p,size_t n){auto b=(const BYTE*)p;while(n--){h^=*b++;h*=1099511628211ULL;}return h;}
// Diagnostic marker FF8_geometry_texdump.enabled: every picture the game uploads, once, by content.
static void see(const char* call,GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,const void* data){
    if(state<0){state=GetFileAttributesA("FF8_geometry_texdump.enabled")!=INVALID_FILE_ATTRIBUTES;if(state)CreateDirectoryA("FF8_texdump",nullptr);}
    if(!state||target!=GL_TEXTURE_2D||level||!data||w<=0||h<=0||type!=GL_UNSIGNED_BYTE)return;
    const int channels=format==GL_RGBA||format==0x80E1?4:format==GL_RGB||format==0x80E0?3:format==GL_LUMINANCE||format==GL_ALPHA||format==GL_RED?1:0;
    if(!channels)return;
    GLint pbo=0,row=0,align=4;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    if(pbo)return;
    const size_t line=(size_t(row?row:w)*channels+align-1)/align*align,size=line*(h-1)+size_t(w)*channels;
    MEMORY_BASIC_INFORMATION info{};
    if(!VirtualQuery(data,&info,sizeof(info))||info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return;
    if((uintptr_t)data+size>(uintptr_t)info.BaseAddress+info.RegionSize)return;
    uint64_t key=fnv(1469598103934665603ULL,&w,sizeof(w));key=fnv(key,&h,sizeof(h));key=fnv(key,&channels,sizeof(channels));
    for(GLsizei r=0;r<h;++r)key=fnv(key,(const BYTE*)data+line*r,size_t(w)*channels);
    GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
    const bool fresh=seen.insert(key).second;
    char name[160];snprintf(name,sizeof(name),"FF8_texdump\\%016llx_%dx%d_%d_%s.raw",(unsigned long long)key,w,h,channels,format==0x80E1||format==0x80E0?"bgr":"rgb");
    if(fresh&&written<60000&&bytes_written<(6ULL<<30)){
        if(FILE* f=fopen(name,"wb")){for(GLsizei r=0;r<h;++r)fwrite((const BYTE*)data+line*r,1,size_t(w)*channels,f);fclose(f);++written;bytes_written+=size_t(w)*h*channels;}
    }
    if(FILE* f=fopen("FF8_texdump\\index.txt","a")){
        fprintf(f,"%s mode %d id %d at %d,%d %dx%d ch %d %016llx%s\n",call,game_mode_now(),id,x,y,w,h,channels,(unsigned long long)key,fresh?" new":"");fclose(f);
    }
}

// ---- Sharper textures (the optional pack FF8_texhd.idx + FF8_texhd.dat, see texture_pack.h) ----
// The game keeps the PlayStation's video memory: every texture is a 256x256 page of it, decoded
// with one palette. It does not draw with a page as uploaded: a filter pass first smooths it into
// a texture twice the size, and the 3D samples that. The pack holds the game's own pictures
// upscaled four times, cut into tiles of 16x16 original texels and keyed by the tile's content.
// At the filter pass the page is read back, its tiles are looked up, and where the pack knows
// them the pass is given a page of four times the size to copy instead of the page to smooth.
static const int HT=16,HS=4,HB=HT*HS/4,HP=256/HT,HD=256*HS;       // tile, scale, blocks a side, tiles a side, page side
static const size_t HTILE=size_t(HB)*HB*10;
static int hd_state=-1;
struct HdPicture{uint32_t first;uint16_t tw,th;};
static std::vector<HdPicture> hd_pictures;
static std::vector<uint64_t> hd_keys,hd_anchor_keys;
static std::vector<uint32_t> hd_data,hd_anchor_tiles,hd_first;
static HANDLE hd_file=INVALID_HANDLE_VALUE;
static uint64_t hd_weight[HT*HT];

// The textures the game smooths pages into, while they hold a page at the pack's size.
struct Enlarged{int w,h,old_w,old_h;GLint format;uint64_t content;};
static std::unordered_map<GLuint,Enlarged> hd_targets;
static unsigned hd_passes=0,hd_sharp=0,hd_pasted=0,hd_detailed=0;static double hd_seconds=0;
// Which page each of those textures was last filled from, kept while the pack is installed: when the menu
// switches the textures on or off the mod runs the game's filter over them again itself, so the change shows
// at once and not when the game next loads the area. The game uploads one page after another into the same
// texture, so the page itself is kept: as it was uploaded, shared by the upload and the target filled from it.
typedef std::shared_ptr<std::vector<BYTE>> HdBytes;
struct HdPair{GLint source;HdBytes page;GLfloat params[4];};
static std::unordered_map<GLint,HdPair> hd_pairs;
static std::unordered_map<GLint,HdBytes> hd_last;
static GLint hd_filter_program=0;static GLfloat hd_filter_colour[4]={1,1,1,1};static bool hd_redo=false;
static double hd_now(){LARGE_INTEGER c,f;QueryPerformanceCounter(&c);QueryPerformanceFrequency(&f);return double(c.QuadPart)/double(f.QuadPart);}
static void hd_open(){
    hd_state=0;
    if(!display_settings.hd_textures||!hd_pack_installed.load())return;
    FILE* f=fopen("FF8_texhd.idx","rb");
    if(!f){log("texture hd: no pack (FF8_texhd.idx)\n");return;}
    struct{char magic[8];uint32_t tile,scale,pictures,tiles,anchors,stored;} head{};
    bool ok=fread(&head,sizeof(head),1,f)==1&&!memcmp(head.magic,"FF8TXHD1",8)&&head.tile==unsigned(HT)&&head.scale==unsigned(HS)&&
        head.pictures<(1u<<24)&&head.tiles<(1u<<26)&&head.anchors<=head.tiles;
    if(ok){
        hd_pictures.resize(head.pictures);hd_keys.resize(head.tiles);hd_data.resize(head.tiles);hd_anchor_keys.resize(head.anchors);hd_anchor_tiles.resize(head.anchors);
        ok=fread(hd_pictures.data(),sizeof(HdPicture),head.pictures,f)==head.pictures&&fread(hd_keys.data(),8,head.tiles,f)==head.tiles&&
            fread(hd_data.data(),4,head.tiles,f)==head.tiles&&fread(hd_anchor_keys.data(),8,head.anchors,f)==head.anchors&&
            fread(hd_anchor_tiles.data(),4,head.anchors,f)==head.anchors;
    }
    fclose(f);
    if(ok){hd_file=CreateFileA("FF8_texhd.dat",GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_RANDOM_ACCESS,nullptr);ok=hd_file!=INVALID_HANDLE_VALUE;}
    if(!ok){log("texture hd: the pack could not be read\n");hd_pictures.clear();hd_keys.clear();hd_data.clear();hd_anchor_keys.clear();hd_anchor_tiles.clear();return;}
    hd_first.resize(hd_pictures.size());for(size_t i=0;i<hd_pictures.size();++i)hd_first[i]=hd_pictures[i].first;
    uint64_t v=1;for(int i=0;i<HT*HT;++i){hd_weight[i]=v;v*=0x9E3779B97F4A7C15ULL;}
    hd_state=1;
    char line[128];snprintf(line,sizeof(line),"texture hd: pack with %u pictures, %u tiles, %u anchors\n",head.pictures,head.stored,head.anchors);log(line);
}
// Which tile of the pack each of the page's 16x16 tiles is, if any. A tile with detail that the
// pack knows fixes which picture lies there and where; the picture's other tiles are then taken
// wherever the page holds exactly their content, so its flat tiles come from the same picture.
// A page that holds only a few of the pack's tiles is either a small texture with a palette of
// its own (a stretch of road, a shadow, a small part of a battle stage) or a few tiles that
// happen to match inside something the game redraws (the sea). The first is told from the second
// by how much of the picture is there: nearly all of it, or a stray tile or two.
static int hd_last_picture=-1;static const int HD_FEWEST=8;
static int hd_analyse(const BYTE* page,size_t line,uint32_t* out,bool* few){
    hd_last_picture=-1;*few=false;
    uint64_t keys[HP*HP];int detail[HP*HP],order[HP*HP],candidates=0;
    for(int ty=0;ty<HP;++ty)for(int tx=0;tx<HP;++tx){
        uint64_t key=0;int changes=0;
        for(int y=0;y<HT;++y){
            const BYTE* p=page+size_t(ty*HT+y)*line+size_t(tx*HT)*4;unsigned before=0;
            for(int x=0;x<HT;++x,p+=4){
                const unsigned q=(p[2]>>3)|((p[1]>>3)<<5)|((p[0]>>3)<<10);
                key+=uint64_t(q)*hd_weight[y*HT+x];
                if(x&&q!=before)++changes;
                if(y){const BYTE* u=p-line;if(q!=unsigned((u[2]>>3)|((u[1]>>3)<<5)|((u[0]>>3)<<10)))++changes;}
                before=q;
            }
        }
        const int i=ty*HP+tx;keys[i]=key;detail[i]=changes;out[i]=0xFFFFFFFFu;
        if(changes&&key){order[candidates++]=i;hd_detailed++;}
    }
    std::sort(order,order+candidates,[&](int a,int b){return detail[a]!=detail[b]?detail[a]>detail[b]:a<b;});
    struct Lying{int stored,agree;};Lying lying[HD_FEWEST];int found=0;signed char owner[HP*HP];
    int pasted=0;
    for(int c=0;c<candidates;++c){
        const int i=order[c];if(out[i]!=0xFFFFFFFFu)continue;
        const auto a=std::lower_bound(hd_anchor_keys.begin(),hd_anchor_keys.end(),keys[i]);
        if(a==hd_anchor_keys.end()||*a!=keys[i])continue;
        const uint32_t tile=hd_anchor_tiles[a-hd_anchor_keys.begin()];
        const size_t p=std::upper_bound(hd_first.begin(),hd_first.end(),tile)-hd_first.begin()-1;
        const HdPicture& picture=hd_pictures[p];
        const int px=int((tile-picture.first)%picture.tw)-i%HP,py=int((tile-picture.first)/picture.tw)-i/HP;
        int mine=-1;
        for(int y=std::max(0,-py);y<HP&&y+py<picture.th;++y)for(int x=std::max(0,-px);x<HP&&x+px<picture.tw;++x){
            const int j=y*HP+x;if(out[j]!=0xFFFFFFFFu)continue;
            const uint32_t there=picture.first+uint32_t(y+py)*picture.tw+uint32_t(x+px);
            if(hd_keys[there]==keys[j]&&keys[j]&&hd_data[there]!=0xFFFFFFFFu){
                if(mine<0&&found<HD_FEWEST){
                    // The first tile this picture gives here: how much of what the pack has of it does the page hold?
                    Lying& l=lying[mine=found++];l.stored=l.agree=0;
                    for(int v=std::max(0,-py);v<HP&&v+py<picture.th;++v)for(int u=std::max(0,-px);u<HP&&u+px<picture.tw;++u){
                        const uint32_t t=picture.first+uint32_t(v+py)*picture.tw+uint32_t(u+px);
                        if(hd_data[t]==0xFFFFFFFFu||!hd_keys[t])continue;
                        ++l.stored;if(hd_keys[t]==keys[v*HP+u])++l.agree;
                    }
                }
                out[j]=hd_data[there];owner[j]=(signed char)mine;++pasted;if(hd_last_picture<0)hd_last_picture=int(p);
            }
        }
    }
    if(pasted<HD_FEWEST){
        // With so few, every one has its picture in the list: those of a picture mostly absent are stray.
        int kept=0;
        for(int i=0;i<HP*HP;++i){
            if(out[i]==0xFFFFFFFFu)continue;
            const Lying& l=lying[owner[i]];
            if(l.agree*4>=l.stored*3)++kept;else out[i]=0xFFFFFFFFu;
        }
        pasted=kept;*few=kept>0;
    }
    return pasted;
}
// The page at four times the size: the pack's tiles where it has them, the page itself
// stretched smoothly elsewhere. Transparency is the page's own, with a smooth outline.
// only: the tiles to work out (all of them when null); the rest of hd is left as it is.
static bool hd_assemble(const BYTE* page,const uint32_t* tiles,BYTE* hd,const bool* only=nullptr){
    static int at0[HD],at1[HD],weight[HD];static bool tables=false;
    if(!tables){tables=true;for(int i=0;i<HD;++i){const float s=(i+.5f)/HS-.5f;int a=int(floorf(s));weight[i]=int((s-a)*256+.5f);at0[i]=std::min(255,std::max(0,a));at1[i]=std::min(255,std::max(0,a+1));}}
    const int side=HT*HS;
    for(int i=0;i<HP*HP;++i){
        if(only&&!only[i])continue;
        const int tx=i%HP,ty=i/HP;const bool pasted=tiles[i]!=0xFFFFFFFFu;
        if(pasted){
            // Only its transparency is the page's, and where the tile and its surroundings are all solid or all clear that is one value.
            const int x0=std::max(0,tx*HT-1),x1=std::min(255,tx*HT+HT),y0=std::max(0,ty*HT-1),y1=std::min(255,ty*HT+HT);
            const BYTE first=page[(size_t(y0)*256+x0)*4+3];bool same=true;
            for(int y=y0;y<=y1&&same;++y){const BYTE* p=page+(size_t(y)*256+x0)*4+3;for(int x=x0;x<=x1;++x,p+=4)if(*p!=first){same=false;break;}}
            if(same){
                for(int y=ty*side;y<(ty+1)*side;++y){BYTE* o=hd+(size_t(y)*HD+tx*side)*4+3;for(int x=0;x<side;++x,o+=4)*o=first;}
                continue;
            }
        }
        for(int y=ty*side;y<(ty+1)*side;++y){
            const BYTE* r0=page+size_t(at0[y])*256*4;const BYTE* r1=page+size_t(at1[y])*256*4;const int wy=weight[y];BYTE* o=hd+(size_t(y)*HD+tx*side)*4;
            for(int x=tx*side;x<(tx+1)*side;++x,o+=4){
                const BYTE* a=r0+at0[x]*4;const BYTE* b=r0+at1[x]*4;const BYTE* c=r1+at0[x]*4;const BYTE* d=r1+at1[x]*4;const int wx=weight[x];
                const int alpha=((a[3]*(256-wx)+b[3]*wx)*(256-wy)+(c[3]*(256-wx)+d[3]*wx)*wy)>>16;
                const int most=std::max(std::max(a[3],b[3]),std::max(c[3],d[3]));
                o[3]=BYTE(alpha*2>=most?most:0);
                if(!pasted)for(int k=0;k<3;++k)o[k]=BYTE(((a[k]*(256-wx)+b[k]*wx)*(256-wy)+(c[k]*(256-wx)+d[k]*wx)*wy)>>16);
            }
        }
    }
    // The pack's tiles, read in runs of neighbours in the file.
    struct Want{uint32_t data;int place;};Want wanted[HP*HP];int count=0;
    for(int i=0;i<HP*HP;++i)if(tiles[i]!=0xFFFFFFFFu&&(!only||only[i]))wanted[count++]={tiles[i],i};
    std::sort(wanted,wanted+count,[](const Want&a,const Want&b){return a.data<b.data;});
    static std::vector<BYTE> run;
    for(int i=0;i<count;){
        int n=1;while(i+n<count&&n<64&&wanted[i+n].data==wanted[i].data+n)++n;
        run.resize(HTILE*n);LARGE_INTEGER where;where.QuadPart=LONGLONG(wanted[i].data)*LONGLONG(HTILE);DWORD got=0;
        if(!SetFilePointerEx(hd_file,where,nullptr,FILE_BEGIN)||!ReadFile(hd_file,run.data(),DWORD(run.size()),&got,nullptr)||got!=run.size())return false;
        for(int t=0;t<n;++t){
            const BYTE* block=run.data()+HTILE*t;const int place=wanted[i+t].place;
            BYTE* corner=hd+(size_t(place/HP)*HT*HS*HD+size_t(place%HP)*HT*HS)*4;
            for(int by=0;by<HB;++by)for(int bx=0;bx<HB;++bx,block+=10){
                int colour[4][3];
                for(int k=0;k<3;++k){const int a=block[k],b=block[3+k];colour[0][k]=a;colour[1][k]=b;colour[2][k]=(2*a+b+1)/3;colour[3][k]=(a+2*b+1)/3;}
                uint32_t bits=block[6]|(uint32_t(block[7])<<8)|(uint32_t(block[8])<<16)|(uint32_t(block[9])<<24);
                for(int y=0;y<4;++y){BYTE* o=corner+(size_t(by*4+y)*HD+bx*4)*4;
                    for(int x=0;x<4;++x,o+=4,bits>>=2){const int* c=colour[bits&3];o[0]=BYTE(c[2]);o[1]=BYTE(c[1]);o[2]=BYTE(c[0]);}}
            }
        }
        i+=n;
    }
    return true;
}
static void resize_target(GLuint id,int w,int h,GLint format){
    GLint old=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);glBindTexture(GL_TEXTURE_2D,id);
    real_tex_image(GL_TEXTURE_2D,0,format,w,h,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);glBindTexture(GL_TEXTURE_2D,old);
}
// What each page texture holds, worked out when the game uploads it (its buffer is at hand
// then, and most pages are uploaded far more often than they are filtered).
// layout: which tiles of the pack lie where, as one number (the same for a page the game uploads again with something else changed).
struct HdKnown{int pasted;int picture;bool few;uint64_t content,layout;uint32_t tiles[HP*HP];};
static std::unordered_map<GLint,const HdKnown*> hd_known;
static uint64_t hd_content(const BYTE* page,size_t line){
    uint64_t a=0x9E3779B97F4A7C15ULL,b=0xC2B2AE3D27D4EB4FULL,c=0x165667B19E3779F9ULL,d=0x27D4EB2F165667C5ULL;
    for(int y=0;y<256;++y){
        const BYTE* p=page+line*y;
        for(int x=0;x<32;++x,p+=32){
            uint64_t v[4];memcpy(v,p,32);
            a=(a^v[0])*0xFF51AFD7ED558CCDULL;a^=a>>29;b=(b^v[1])*0xFF51AFD7ED558CCDULL;b^=b>>29;
            c=(c^v[2])*0xFF51AFD7ED558CCDULL;c^=c>>29;d=(d^v[3])*0xFF51AFD7ED558CCDULL;d^=d>>29;
        }
    }
    uint64_t h=a;h=(h^b)*0xC4CEB9FE1A85EC53ULL;h^=h>>31;h=(h^c)*0xC4CEB9FE1A85EC53ULL;h^=h>>31;h=(h^d)*0xC4CEB9FE1A85EC53ULL;h^=h>>31;
    return h?h:1;
}
// The game uploads the same pages over and over (every frame on the world map): what a page
// holds is worked out once per content and remembered.
static std::unordered_map<uint64_t,HdKnown> hd_seen;static unsigned hd_analysed=0;
static const HdKnown* hd_look(const BYTE* page,size_t line){
    const uint64_t content=hd_content(page,line);
    const auto seen=hd_seen.find(content);if(seen!=hd_seen.end())return &seen->second;
    if(hd_seen.size()>=8192){hd_seen.clear();hd_known.clear();}
    HdKnown& fresh=hd_seen[content];fresh.content=content;fresh.pasted=hd_analyse(page,line,fresh.tiles,&fresh.few);fresh.picture=hd_last_picture;++hd_analysed;
    fresh.layout=1469598103934665603ULL;for(const uint32_t tile:fresh.tiles){fresh.layout^=tile;fresh.layout*=1099511628211ULL;}
    return &fresh;
}
// Sharp pages already put together stay on the card, by content: the game filters the same
// pages again and again (every battle, every stretch of the world map walked twice).
// A texture of the mod's own was written again or deleted: a frame captured earlier must not go on using what it held.
static void hd_stale(GLuint name){if(!texture_cache.empty())texture_cache.erase(name);}
struct HdCached{GLuint texture;unsigned used;};
static std::unordered_map<uint64_t,HdCached> hd_cache;static unsigned hd_clock=0,hd_hits=0,hd_same=0,hd_uploads=0,hd_readbacks=0,hd_respecified=0,hd_respecified_same=0,hd_deleted=0;static double hd_upload_seconds=0,hd_pass_seconds=0;
static const size_t HD_CACHE=48;
static GLuint hd_keep(uint64_t content,const BYTE* hd){
    GLuint texture=0;
    if(hd_cache.size()>=HD_CACHE){
        auto oldest=hd_cache.begin();for(auto it=hd_cache.begin();it!=hd_cache.end();++it)if(it->second.used<oldest->second.used)oldest=it;
        texture=oldest->second.texture;hd_cache.erase(oldest);hd_stale(texture);
        glBindTexture(GL_TEXTURE_2D,texture);real_tex_subimage(GL_TEXTURE_2D,0,0,0,HD,HD,0x80E1,GL_UNSIGNED_BYTE,hd);
    }else{
        glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,HD,HD,0,0x80E1,GL_UNSIGNED_BYTE,hd);
    }
    hd_cache[content]=HdCached{texture,++hd_clock};return texture;
}
// A few pages never go through the filter pass: the game draws straight from them (the map on the globe of the
// world map). Each gets a sharp copy with the page's own sampling, and smaller levels so it does not shimmer when
// drawn small. The game goes on writing to such a page (what moves in it lies beside the picture the pack knows):
// then only the tiles that changed, and their neighbours, are worked out again. The game also deletes such a page and
// makes it anew several times a second, so a copy belongs to the tiles it holds, not to the texture it was made from.
// Leaves the copy bound; 0 when there is none.
struct HdDirect{GLuint texture;unsigned used;uint64_t content;bool levels;uint32_t tiles[HP*HP];std::vector<BYTE> page,fresh;uint64_t fresh_content;};
static std::unordered_map<uint64_t,HdDirect> hd_direct;static const size_t HD_DIRECT=8;static unsigned hd_direct_made=0,hd_direct_updates=0,hd_direct_tiles=0;
static GLuint hd_direct_page(const HdKnown* info){
    auto kept=hd_direct.find(info->layout);
    if(kept!=hd_direct.end()&&kept->second.content==info->content){kept->second.used=++hd_clock;glBindTexture(GL_TEXTURE_2D,kept->second.texture);return kept->second.texture;}
    GLint pbo=0,pack=0;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);if(pbo||pack)return 0;
    static std::vector<BYTE> page(256*256*4),hd(size_t(HD)*HD*4);
    GLint w=0,h=0,row=0,align=4,skip_rows=0,skip_pixels=0,magnify=GL_LINEAR,wrap_s=0x812F,wrap_t=0x812F;
    if(kept!=hd_direct.end()&&kept->second.fresh_content==info->content&&kept->second.fresh.size()==page.size())page=kept->second.fresh;   // as the game uploaded it
    else{
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);if(w!=256||h!=256)return 0;
        glGetIntegerv(GL_PACK_ROW_LENGTH,&row);glGetIntegerv(GL_PACK_ALIGNMENT,&align);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_ALIGNMENT,4);
        glGetTexImage(GL_TEXTURE_2D,0,0x80E1,GL_UNSIGNED_BYTE,page.data());++hd_readbacks;
        glPixelStorei(GL_PACK_ROW_LENGTH,row);glPixelStorei(GL_PACK_ALIGNMENT,align);
        // The page may have changed since it was looked at: only the page the tiles were found in is given them.
        if(hd_content(page.data(),256*4)!=info->content)return 0;
    }
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skip_rows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skip_pixels);
    const auto unpack=[&](GLint r,GLint a,GLint sr,GLint sp){glPixelStorei(GL_UNPACK_ROW_LENGTH,r);glPixelStorei(GL_UNPACK_ALIGNMENT,a);glPixelStorei(GL_UNPACK_SKIP_ROWS,sr);glPixelStorei(GL_UNPACK_SKIP_PIXELS,sp);};
    static const auto levels=(void(APIENTRY*)(GLenum))wglGetProcAddress("glGenerateMipmap");
    const int side=HT*HS;
    if(kept!=hd_direct.end()&&!memcmp(kept->second.tiles,info->tiles,sizeof(info->tiles))){
        // The same tiles of the pack in the same places: only what the game wrote since.
        bool only[HP*HP]{};int changed=0;
        for(int i=0;i<HP*HP;++i){
            const int tx=i%HP,ty=i/HP;bool differs=false;
            for(int y=0;y<HT&&!differs;++y){const size_t at=(size_t(ty*HT+y)*256+tx*HT)*4;differs=memcmp(&page[at],&kept->second.page[at],HT*4)!=0;}
            if(differs)for(int y=std::max(0,ty-1);y<=std::min(HP-1,ty+1);++y)for(int x=std::max(0,tx-1);x<=std::min(HP-1,tx+1);++x)only[y*HP+x]=true;
        }
        if(!hd_assemble(page.data(),info->tiles,hd.data(),only))return 0;
        glBindTexture(GL_TEXTURE_2D,kept->second.texture);unpack(HD,4,0,0);
        for(int i=0;i<HP*HP;++i)if(only[i]){
            real_tex_subimage(GL_TEXTURE_2D,0,(i%HP)*side,(i/HP)*side,side,side,0x80E1,GL_UNSIGNED_BYTE,hd.data()+(size_t(i/HP)*side*HD+size_t(i%HP)*side)*4);++changed;
        }
        unpack(row,align,skip_rows,skip_pixels);
        if(changed){hd_stale(kept->second.texture);if(kept->second.levels)levels(GL_TEXTURE_2D);}
        kept->second.page=page;kept->second.content=info->content;kept->second.used=++hd_clock;hd_direct_tiles+=changed;
        if(!(++hd_direct_updates%500)){char line[160];snprintf(line,sizeof(line),"texture hd: %u sharp copies of pages the game draws straight from, brought up to date %u times, %u tiles in all\n",hd_direct_made,hd_direct_updates,hd_direct_tiles);log(line);}
        return kept->second.texture;
    }
    if(!hd_assemble(page.data(),info->tiles,hd.data()))return 0;
    GLuint texture=0;
    if(kept!=hd_direct.end())texture=kept->second.texture;
    else{
        glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&magnify);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&wrap_s);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&wrap_t);
        if(hd_direct.size()>=HD_DIRECT){
            auto oldest=hd_direct.begin();for(auto it=hd_direct.begin();it!=hd_direct.end();++it)if(it->second.used<oldest->second.used)oldest=it;
            hd_stale(oldest->second.texture);real_delete_textures(1,&oldest->second.texture);hd_direct.erase(oldest);
        }
        glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,magnify);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,magnify);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap_s);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap_t);
        kept=hd_direct.emplace(info->layout,HdDirect{texture,0,0,false,{},{},{},0}).first;++hd_direct_made;
    }
    hd_stale(texture);glBindTexture(GL_TEXTURE_2D,texture);unpack(0,4,0,0);
    real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,HD,HD,0,0x80E1,GL_UNSIGNED_BYTE,hd.data());
    unpack(row,align,skip_rows,skip_pixels);
    GLint minify=0;glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&minify);
    if(levels&&(minify==GL_LINEAR||minify==GL_LINEAR_MIPMAP_LINEAR)){
        levels(GL_TEXTURE_2D);GLint half=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,1,GL_TEXTURE_WIDTH,&half);
        kept->second.levels=half==HD/2;glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,kept->second.levels?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);
    }
    memcpy(kept->second.tiles,info->tiles,sizeof(info->tiles));kept->second.page=page;kept->second.content=info->content;kept->second.used=++hd_clock;
    char line[160];snprintf(line,sizeof(line),"texture hd: a page the game draws straight from (%d tiles of the pack) has a sharp copy, %u so far, %u kept\n",info->pasted,hd_direct_made,(unsigned)hd_direct.size());log(line);
    return texture;
}
// One tile of the pack as a texture of its own, for the pages that hold only a few. Leaves it bound.
static std::unordered_map<uint32_t,HdCached> hd_tiles;static const size_t HD_TILES=512;
static int hd_flip=-1;      // how the filter pass lays a page in its target: 1 mirrored, 2 upside down, -1 not looked at yet, -2 not understood
static unsigned hd_patched=0,hd_patched_tiles=0;
static GLuint hd_tile(uint32_t data){
    const auto kept=hd_tiles.find(data);
    if(kept!=hd_tiles.end()){kept->second.used=++hd_clock;glBindTexture(GL_TEXTURE_2D,kept->second.texture);return kept->second.texture;}
    const int side=HT*HS;static BYTE blocks[HTILE],pixels[size_t(HT*HS)*HT*HS*4];
    LARGE_INTEGER where;where.QuadPart=LONGLONG(data)*LONGLONG(HTILE);DWORD got=0;
    if(!SetFilePointerEx(hd_file,where,nullptr,FILE_BEGIN)||!ReadFile(hd_file,blocks,DWORD(HTILE),&got,nullptr)||got!=HTILE)return 0;
    const BYTE* block=blocks;
    for(int by=0;by<HB;++by)for(int bx=0;bx<HB;++bx,block+=10){
        int colour[4][3];
        for(int k=0;k<3;++k){const int a=block[k],b=block[3+k];colour[0][k]=a;colour[1][k]=b;colour[2][k]=(2*a+b+1)/3;colour[3][k]=(a+2*b+1)/3;}
        uint32_t bits=block[6]|(uint32_t(block[7])<<8)|(uint32_t(block[8])<<16)|(uint32_t(block[9])<<24);
        for(int y=0;y<4;++y){BYTE* o=pixels+(size_t(by*4+y)*side+bx*4)*4;
            for(int x=0;x<4;++x,o+=4,bits>>=2){const int* c=colour[bits&3];o[0]=BYTE(c[2]);o[1]=BYTE(c[1]);o[2]=BYTE(c[0]);o[3]=255;}}
    }
    GLint row=0,align=4;glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
    GLuint texture=0;
    if(hd_tiles.size()>=HD_TILES){
        auto oldest=hd_tiles.begin();for(auto it=hd_tiles.begin();it!=hd_tiles.end();++it)if(it->second.used<oldest->second.used)oldest=it;
        texture=oldest->second.texture;hd_tiles.erase(oldest);
        glBindTexture(GL_TEXTURE_2D,texture);real_tex_subimage(GL_TEXTURE_2D,0,0,0,side,side,0x80E1,GL_UNSIGNED_BYTE,pixels);
    }else{
        glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,side,side,0,0x80E1,GL_UNSIGNED_BYTE,pixels);
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);
    hd_tiles[data]=HdCached{texture,++hd_clock};return texture;
}
static void forget_part(GLint id);static void forget_parts();
static void hd_sync();
#include "field_backgrounds.h"
static void forget(GLint id){
    if(!bg::canvases.empty())bg::canvas_forget(id);
    forget_part(id);hd_deleted+=unsigned(hd_targets.erase(id));hd_known.erase(id);
    if(!hd_pairs.empty())hd_pairs.erase(id);
    if(!hd_last.empty())hd_last.erase(id);
}
static void context_lost(){hd_cache.clear();hd_direct.clear();hd_tiles.clear();hd_flip=-1;hd_targets.clear();hd_known.clear();hd_pairs.clear();hd_last.clear();hd_filter_program=0;forget_parts();bg::context_lost();}
static void uploaded(GLenum target,GLint level,GLsizei w,GLsizei h,GLenum format,GLenum type,const void* data){
    hd_sync();
    if(target==GL_TEXTURE_2D&&!level&&hd_pack_installed.load(std::memory_order_relaxed)){
        GLint written=0,buffer=0,length=0,aligned=4,rows=0,pixels=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&written);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&buffer);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&length);glGetIntegerv(GL_UNPACK_ALIGNMENT,&aligned);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS,&rows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&pixels);
        bg::touched(written);
        if(w!=256||h!=256||format!=0x80E1||type!=GL_UNSIGNED_BYTE||!data||buffer||rows||pixels){hd_last.erase(written);if(!bg::known.empty())bg::known.erase(written);}
        else{
            HdBytes& kept=hd_last[written];if(!kept||kept.use_count()>1)kept=std::make_shared<std::vector<BYTE>>(256*256*4);
            const size_t each=(size_t(length?length:w)*4+aligned-1)/aligned*aligned;
            for(int y=0;y<256;++y)memcpy(kept->data()+size_t(y)*256*4,(const BYTE*)data+size_t(y)*each,256*4);
        }
    }
    if(hd_state<0)hd_open();
    if(hd_state<=0||target!=GL_TEXTURE_2D||level)return;
    GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
    if(w!=256||h!=256||format!=0x80E1||type!=GL_UNSIGNED_BYTE||!data){hd_known.erase(id);return;}
    GLint pbo=0,row=0,align=4,skip_rows=0,skip_pixels=0;
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skip_rows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skip_pixels);
    if(pbo||skip_rows||skip_pixels){hd_known.erase(id);return;}
    const size_t line=(size_t(row?row:w)*4+align-1)/align*align;
    const double began=hd_now();++hd_uploads;
    const HdKnown* info=hd_look((const BYTE*)data,line);hd_known[id]=info;
    // A page that has a sharp copy of its own: its bytes are kept at hand, so bringing the copy up to date
    // does not have to read the page back from the card.
    if(info&&!hd_direct.empty()){
        const auto kept=hd_direct.find(info->layout);
        if(kept!=hd_direct.end()&&kept->second.content!=info->content&&kept->second.fresh_content!=info->content){
            kept->second.fresh.resize(256*256*4);
            for(int y=0;y<256;++y)memcpy(&kept->second.fresh[size_t(y)*256*4],(const BYTE*)data+size_t(y)*line,256*4);
            kept->second.fresh_content=info->content;
        }
    }
    hd_upload_seconds+=hd_now()-began;
}
// A part written over a page: what it holds is no longer known, the filter pass reads it back.
static void changed(){
    if(hd_state<=0&&hd_last.empty())return;
    GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);hd_known.erase(id);bg::touched(id);
    if(!hd_last.empty())hd_last.erase(id);
    const auto target=hd_targets.find(id);if(target!=hd_targets.end())target->second.content=0;
}
// Around the one draw of the game's filter pass. With the filter's texel size set to nothing its
// nine samples are the same texel and its arithmetic returns that texel exactly: a plain copy.
struct FilterPass{
    GLint location=-1,viewport[4]{},unit=0,source=0,active=0,filter_params=-1;GLfloat params[4]{};bool scissor=false,skip=false,resized=false,probe=false;
    struct Patch{uint32_t data;int place;};Patch patch[HD_FEWEST];int patches=0;
    FilterPass(){
        hd_sync();
        if(hd_state<0)hd_open();
        // With the pack closed there is still work while a target holds a sharp page from before.
        const bool installed=hd_pack_installed.load(std::memory_order_relaxed);
        if(hd_state<=0&&hd_targets.empty()&&!installed)return;
        const GLint program=tracked_program();
        if(!program||!native_texture_filter(program))return;
        const double began=hd_now();++hd_passes;
        struct Timed{double began;~Timed(){hd_pass_seconds+=hd_now()-began;}}timed{began};
        if(!(hd_passes%20000)){char t[260];snprintf(t,sizeof(t),"texture hd work: %u passes %.0f ms in all, %u uploads looked at %.0f ms (%u different pages), %u pages read back, targets given a new image %u (%u of them the same empty one), deleted %u\n",
            hd_passes,hd_pass_seconds*1000,hd_uploads,hd_upload_seconds*1000,hd_analysed,hd_readbacks,hd_respecified,hd_respecified_same,hd_deleted);log(t);}
        GLint fbo=0,attachment=0,pbo=0,pack=0,w=0,h=0;
        const GLint tex=pGetUniformLocation(program,"tex"),where=pGetUniformLocation(program,"params");if(tex<0||where<0)return;
        pGetUniformiv(program,tex,&unit);if(unit<0||unit>=4)return;
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);pActiveTexture(GL_TEXTURE0+unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&source);
        if(installed&&source>0){
            // Remembered for the menu's switch: this target holds this page, filtered with these settings.
            GLint drawn=0,to=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawn);
            if(drawn)pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&to);
            if(to>0){
                HdPair& pair=hd_pairs[to];pair.source=source;pGetUniformfv(program,where,pair.params);
                const auto last=hd_last.find(source);pair.page=last==hd_last.end()?nullptr:last->second;
                hd_filter_program=program;probe=hd_flip==-1&&pair.params[3]<=0;
            }
        }
        if(hd_state<=0&&hd_targets.empty()){pActiveTexture(active);return;}
        const auto known=hd_known.find(source);
        // The usual case by far: a page the pack has nothing for, and no target to give back.
        if(known!=hd_known.end()&&!known->second->pasted&&hd_targets.empty()){pActiveTexture(active);return;}
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
        if(pbo||pack){pActiveTexture(active);return;}
        static std::vector<BYTE> page(256*256*4),hd(size_t(HD)*HD*4);int pasted=0;uint64_t content=0;bool have_page=false;
        const HdKnown* info=known!=hd_known.end()?known->second:nullptr;
        const auto read_page=[&]{
            GLint row=0,align=4;glGetIntegerv(GL_PACK_ROW_LENGTH,&row);glGetIntegerv(GL_PACK_ALIGNMENT,&align);
            glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_ALIGNMENT,4);
            glBindTexture(GL_TEXTURE_2D,source);glGetTexImage(GL_TEXTURE_2D,0,0x80E1,GL_UNSIGNED_BYTE,page.data());++hd_readbacks;
            glPixelStorei(GL_PACK_ROW_LENGTH,row);glPixelStorei(GL_PACK_ALIGNMENT,align);have_page=true;
        };
        if(!info&&source>0&&hd_state>0){
            // A page changed after its upload, or uploaded before the pack was open: it is read back.
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);
            if(w==256&&h==256){
                read_page();info=hd_look(page.data(),256*4);hd_known[source]=info;
            }
        }
        if(info){pasted=info->pasted;content=info->content;}
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
        if(fbo)pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&attachment);
        if(attachment<=0){pActiveTexture(active);return;}
        auto target=hd_targets.find(attachment);
        glGetIntegerv(GL_VIEWPORT,viewport);
        bool sharp=pasted>0;Enlarged fresh_target{HD,HD,0,0,0,0};
        const bool few=info&&info->few;if(few&&hd_flip==-2)sharp=false;
        // Only the pass that fills its whole target is understood.
        if(sharp){
            if(target!=hd_targets.end()){
                if(viewport[0]||viewport[1]||viewport[2]!=target->second.old_w||viewport[3]!=target->second.old_h)sharp=false;
                else if(!few&&target->second.content==content){
                    // The game filters the same page into the same texture over and over: it is already there.
                    ++hd_same;skip=true;pActiveTexture(active);return;
                }
            }else{
                glBindTexture(GL_TEXTURE_2D,attachment);
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&fresh_target.old_w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&fresh_target.old_h);
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&fresh_target.format);glBindTexture(GL_TEXTURE_2D,source);
                if(viewport[0]||viewport[1]||viewport[2]!=fresh_target.old_w||viewport[3]!=fresh_target.old_h||fresh_target.old_w<=0)sharp=false;
            }
        }
        GLuint ready=0;
        if(sharp&&!few){
            const auto kept=hd_cache.find(content);
            if(kept!=hd_cache.end()){ready=kept->second.texture;kept->second.used=++hd_clock;++hd_hits;}
            else{
                if(!have_page)read_page();
                if(!hd_assemble(page.data(),info->tiles,hd.data()))sharp=false;
            }
        }
        if(!sharp){
            // An ordinary page into a target that held a sharp one: back to the size the game gave it.
            if(target!=hd_targets.end()&&!viewport[0]&&!viewport[1]&&viewport[2]==target->second.old_w&&viewport[3]==target->second.old_h){
                glBindTexture(GL_TEXTURE_2D,attachment);
                real_tex_image(GL_TEXTURE_2D,0,target->second.format,target->second.old_w,target->second.old_h,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);hd_targets.erase(target);
            }
            glBindTexture(GL_TEXTURE_2D,source);pActiveTexture(active);return;
        }
        if(target==hd_targets.end()){
            glBindTexture(GL_TEXTURE_2D,attachment);real_tex_image(GL_TEXTURE_2D,0,fresh_target.format,HD,HD,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);
            target=hd_targets.emplace(attachment,fresh_target).first;
        }
        if(few){
            // The game smooths the page itself, into the larger target; its few known tiles are drawn over it afterwards.
            target->second.content=0;
            for(int i=0;i<HP*HP&&patches<HD_FEWEST;++i)if(info->tiles[i]!=0xFFFFFFFFu)patch[patches++]={info->tiles[i],i};
            glBindTexture(GL_TEXTURE_2D,source);pActiveTexture(active);
            scissor=glIsEnabled(GL_SCISSOR_TEST)!=0;if(scissor)glDisable(GL_SCISSOR_TEST);
            glViewport(0,0,HD,HD);resized=true;filter_params=where;
            return;
        }
        target->second.content=content;
        if(ready)glBindTexture(GL_TEXTURE_2D,ready);
        else{
            GLint row=0,align=4;glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
            glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            hd_keep(content,hd.data());
            glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);
        }
        // The pass now samples the sharp page: it stays bound to the filter's unit for this one draw.
        pActiveTexture(active);
        pGetUniformfv(program,where,params);const GLfloat copy[4]={1e9f,1e9f,params[2],params[3]};pUniform4fv(where,1,copy);
        scissor=glIsEnabled(GL_SCISSOR_TEST)!=0;if(scissor)glDisable(GL_SCISSOR_TEST);
        glViewport(0,0,HD,HD);location=where;resized=true;
        ++hd_sharp;hd_pasted+=pasted;hd_seconds+=hd_now()-began;
        if(hd_sharp==1||!(hd_sharp%25)){char line[260];snprintf(line,sizeof(line),"texture hd: %u filter passes, %u given a sharp page and %u already there (%u from the card, %u tiles from the pack), %.2f ms each, %u targets enlarged, %u pages kept\n",
            hd_passes,hd_sharp,hd_same,hd_hits,hd_pasted,hd_seconds*1000/hd_sharp,(unsigned)hd_targets.size(),(unsigned)hd_cache.size());log(line);}
    }
    // Which way up the pass lays a page: a page of four colours is drawn into a corner of the target and read back.
    template<class Draw> void orientation(GLint program,Draw draw){
        hd_flip=-2;
        static const BYTE probe[16]={255,0,0,255, 0,255,0,255, 0,0,255,255, 0,255,255,255};
        GLint row=0,align=4,fbo=0,reading=0,buffer=0,pack_row=0,pack_align=4,skip_rows=0,skip_pixels=0;BYTE seen[16]{};GLuint texture=0;
        glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,2,2,0,0x80E1,GL_UNSIGNED_BYTE,probe);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);
        glViewport(0,0,2,2);draw();
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&reading);
        pBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);glGetIntegerv(GL_READ_BUFFER,&buffer);glReadBuffer(GL_COLOR_ATTACHMENT0);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&pack_row);glGetIntegerv(GL_PACK_ALIGNMENT,&pack_align);glGetIntegerv(GL_PACK_SKIP_ROWS,&skip_rows);glGetIntegerv(GL_PACK_SKIP_PIXELS,&skip_pixels);
        glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_ALIGNMENT,4);glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
        glReadPixels(0,0,2,2,0x80E1,GL_UNSIGNED_BYTE,seen);
        glPixelStorei(GL_PACK_ROW_LENGTH,pack_row);glPixelStorei(GL_PACK_ALIGNMENT,pack_align);glPixelStorei(GL_PACK_SKIP_ROWS,skip_rows);glPixelStorei(GL_PACK_SKIP_PIXELS,skip_pixels);
        glReadBuffer(buffer);pBindFramebuffer(GL_READ_FRAMEBUFFER,reading);
        glBindTexture(GL_TEXTURE_2D,source);real_delete_textures(1,&texture);
        const auto same=[&](int pixel,int texel){for(int k=0;k<3;++k)if(abs(int(seen[pixel*4+k])-int(probe[texel*4+k]))>48)return false;return true;};
        for(int flip=0;flip<4;++flip){
            bool all=true;for(int pixel=0;pixel<4&&all;++pixel)all=same(pixel,pixel^flip);
            if(all){hd_flip=flip;break;}
        }
        char line[160];snprintf(line,sizeof(line),"texture hd: a page lies in its target %s (%d), seen %02x%02x%02x %02x%02x%02x %02x%02x%02x %02x%02x%02x\n",hd_flip<0?"in a way not understood":hd_flip&2?"upside down":"as it is",hd_flip,
            seen[2],seen[1],seen[0],seen[6],seen[5],seen[4],seen[10],seen[9],seen[8],seen[14],seen[13],seen[12]);log(line);
    }
    // After the game's own draw of a page that holds only a few of the pack's tiles: each is drawn over its place.
    // The colour is the tile's; the transparency stays the one the game's filter has just written.
    template<class Draw> void finish(Draw draw){
        if(!patches){
            // A pass the mod left alone, the first with the pack installed: which way up the game lays a page, and the
            // colour it draws with, are looked at here, for when the mod has to run the filter itself.
            if(!probe||hd_flip!=-1||location>=0||resized)return;
            const GLint program=tracked_program();if(!program)return;
            const GLint where=pGetUniformLocation(program,"params");if(where<0)return;
            GLint view[4];glGetIntegerv(GL_VIEWPORT,view);const bool cut=glIsEnabled(GL_SCISSOR_TEST)!=0;if(cut)glDisable(GL_SCISSOR_TEST);
            GLfloat old[4];pGetUniformfv(program,where,old);const GLfloat copy[4]={1e9f,1e9f,old[2],old[3]};
            pActiveTexture(GL_TEXTURE0+unit);pUniform4fv(where,1,copy);
            orientation(program,draw);
            pUniform4fv(where,1,old);glViewport(view[0],view[1],view[2],view[3]);draw();
            if(cut)glEnable(GL_SCISSOR_TEST);pActiveTexture(active);
            glGetFloatv(GL_CURRENT_COLOR,hd_filter_colour);
            if(glIsEnabled(GL_COLOR_ARRAY)){
                GLint size=0,type=0,buffer=0;void* at=nullptr;
                glGetIntegerv(GL_COLOR_ARRAY_SIZE,&size);glGetIntegerv(GL_COLOR_ARRAY_TYPE,&type);glGetIntegerv(0x8898,&buffer);glGetPointerv(GL_COLOR_ARRAY_POINTER,&at);
                MEMORY_BASIC_INFORMATION info{};
                if(size==4&&type==GL_UNSIGNED_BYTE&&!buffer&&at&&VirtualQuery(at,&info,sizeof(info))&&info.State==MEM_COMMIT&&!(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))
                    for(int k=0;k<4;++k)hd_filter_colour[k]=((const BYTE*)at)[k]/255.f;
            }
            char line[160];snprintf(line,sizeof(line),"texture hd: the filter draws with colour %.2f %.2f %.2f %.2f\n",hd_filter_colour[0],hd_filter_colour[1],hd_filter_colour[2],hd_filter_colour[3]);log(line);
            return;
        }
        const GLint program=tracked_program();if(!program)return;
        GLfloat old[4];pGetUniformfv(program,filter_params,old);const GLfloat copy[4]={1e9f,1e9f,old[2],old[3]};
        pActiveTexture(GL_TEXTURE0+unit);pUniform4fv(filter_params,1,copy);
        if(hd_flip==-1){
            orientation(program,draw);
            // The corner the probe was drawn into is the page's again.
            pUniform4fv(filter_params,1,old);glViewport(0,0,HD,HD);draw();pUniform4fv(filter_params,1,copy);
        }
        if(hd_flip>=0){
            GLboolean mask[4]{};glGetBooleanv(GL_COLOR_WRITEMASK,mask);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
            const int side=HT*HS;
            for(int i=0;i<patches;++i){
                if(!hd_tile(patch[i].data))continue;
                const int tx=patch[i].place%HP,ty=patch[i].place/HP;
                glViewport(hd_flip&1?HD-(tx+1)*side:tx*side,hd_flip&2?HD-(ty+1)*side:ty*side,side,side);
                draw();++hd_patched_tiles;
            }
            glColorMask(mask[0],mask[1],mask[2],mask[3]);
            if(!(hd_patched++%2000)){char line[160];snprintf(line,sizeof(line),"texture hd: %u pages with a few tiles of the pack, %u tiles drawn over them, %u kept as textures\n",hd_patched,hd_patched_tiles,(unsigned)hd_tiles.size());log(line);}
        }
        pUniform4fv(filter_params,1,old);glBindTexture(GL_TEXTURE_2D,source);pActiveTexture(active);
    }
    ~FilterPass(){
        if(location>=0)pUniform4fv(location,1,params);
        if(!resized)return;
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);if(scissor)glEnable(GL_SCISSOR_TEST);
        pActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,source);pActiveTexture(active);
    }
};
// A draw that samples a page of the pack itself: the sharp copy takes the page's place for that draw.
struct DirectPage{
    GLint source=0;bool on=false;
    // leave: the draw is the world map's full-screen map and the mod's own painting of it takes its place.
    explicit DirectPage(bool leave){
        hd_sync();
        const bool backgrounds=bg::field&&bg::active&&bg::on();
        if(leave||(hd_state<=0&&!backgrounds)||(hd_known.empty()&&!backgrounds))return;
        // What is bound first: nearly every draw samples something that is not a page, and stops here.
        const GLint bound=active_binding();if(bound<=0)return;
        const auto known=hd_known.find(bound);
        const bool pack=hd_state>0&&known!=hd_known.end()&&known->second&&!known->second->few&&known->second->pasted>=HD_FEWEST;
        const bool background=backgrounds&&(bg::known.count(bound)||hd_last.count(bound));
        if(!pack&&!background)return;
        const GLint program=tracked_program();if(!program||native_texture_filter(program))return;
        if(tracked_active_texture()!=GL_TEXTURE0)return;
        source=bound;
        // A page of the field's background has its own sharp copy, with the colours the game has in it now.
        if(background&&bg::page(bound)){on=true;return;}
        if(!pack){source=0;return;}
        if(hd_direct_page(known->second))on=true;else glBindTexture(GL_TEXTURE_2D,source);
    }
    ~DirectPage(){if(on)glBindTexture(GL_TEXTURE_2D,source);}
    DirectPage(const DirectPage&)=delete;DirectPage& operator=(const DirectPage&)=delete;
};
// ---- The pictures the Remaster already ships in high resolution ----
// Characters, weapons and part of the enemies and GFs are files the game writes, as parts, into a
// texture three times a page's size. The second pack (FF8_texhd_parts.idx + .dat) holds those
// files at twice their size, by content. The first time such a part arrives the whole texture is
// doubled, what it already held stretched, and from then on every part written to it lands at
// double size: the pack's picture where it has one, the part itself stretched where it has not.
struct HdPart{uint64_t key,offset;uint16_t w,h;uint32_t alpha;};
static std::vector<HdPart> hd_parts;static HANDLE hd_parts_file=INVALID_HANDLE_VALUE;static int hd_parts_state=-1;
struct Doubled{int w,h;};
static std::unordered_map<GLint,Doubled> hd_doubled;
static std::unordered_set<uint32_t> hd_part_sizes;
static unsigned hd_parts_used=0,hd_parts_stretched=0;
// What the game wrote to the textures that take such parts, as it wrote it, kept while the pack is installed:
// the menu's switch doubles those textures, or gives them back their own size, at once.
struct HdPiece{int x,y,w,h;GLenum format;std::vector<BYTE> bytes;};
static std::unordered_map<GLint,std::vector<HdPiece>> hd_pieces;static size_t hd_piece_bytes=0;
// State 1: the parts are in use. 2: the pack is installed and switched off, its list is still known.
static void hd_parts_open(){
    hd_parts_state=0;
    if(!hd_pack_installed.load())return;
    FILE* f=fopen("FF8_texhd_parts.idx","rb");if(!f)return;
    struct{char magic[8];uint32_t count,scale;} head{};
    bool ok=fread(&head,sizeof(head),1,f)==1&&!memcmp(head.magic,"FF8TXPT1",8)&&head.scale==2&&head.count<(1u<<20);
    if(ok){hd_parts.resize(head.count);ok=fread(hd_parts.data(),sizeof(HdPart),head.count,f)==head.count;}
    fclose(f);
    if(ok){hd_parts_file=CreateFileA("FF8_texhd_parts.dat",GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_RANDOM_ACCESS,nullptr);ok=hd_parts_file!=INVALID_HANDLE_VALUE;}
    if(!ok){hd_parts.clear();log("texture hd: the pack of parts could not be read\n");return;}
    for(const auto& p:hd_parts)hd_part_sizes.insert((uint32_t(p.w)<<16)|p.h);
    hd_parts_state=display_settings.hd_textures?1:2;
    if(hd_parts_state==1){char line[96];snprintf(line,sizeof(line),"texture hd: pack with %u parts\n",head.count);log(line);}
}
// Four channels, twice the size, smoothly.
static void hd_stretch(const BYTE* source,size_t line,int w,int h,BYTE* out){
    static std::vector<int> x0,x1,wx;x0.resize(2*w);x1.resize(2*w);wx.resize(2*w);
    for(int i=0;i<2*w;++i){const float s=(i+.5f)/2-.5f;const int a=int(floorf(s));wx[i]=int((s-a)*256+.5f);x0[i]=std::min(w-1,std::max(0,a));x1[i]=std::min(w-1,std::max(0,a+1));}
    for(int y=0;y<2*h;++y){
        const float s=(y+.5f)/2-.5f;const int a=int(floorf(s)),wy=int((s-a)*256+.5f);
        const BYTE* r0=source+size_t(std::min(h-1,std::max(0,a)))*line;const BYTE* r1=source+size_t(std::min(h-1,std::max(0,a+1)))*line;
        BYTE* o=out+size_t(y)*2*w*4;
        for(int x=0;x<2*w;++x,o+=4){
            const BYTE* p=r0+x0[x]*4;const BYTE* q=r0+x1[x]*4;const BYTE* r=r1+x0[x]*4;const BYTE* t=r1+x1[x]*4;const int f=wx[x];
            for(int k=0;k<4;++k)o[k]=BYTE(((p[k]*(256-f)+q[k]*f)*(256-wy)+(r[k]*(256-f)+t[k]*f)*wy)>>16);
        }
    }
}
static bool hd_part_read(const HdPart& part,BYTE* out){
    const int bw=part.w*2/4,bh=part.h*2/4,W=part.w*2;const size_t blocks=size_t(bw)*bh,size=blocks*(part.alpha?16:10);
    static std::vector<BYTE> file;file.resize(size);LARGE_INTEGER where;where.QuadPart=LONGLONG(part.offset);DWORD got=0;
    if(!SetFilePointerEx(hd_parts_file,where,nullptr,FILE_BEGIN)||!ReadFile(hd_parts_file,file.data(),DWORD(size),&got,nullptr)||got!=size)return false;
    const BYTE* block=file.data();
    for(int by=0;by<bh;++by)for(int bx=0;bx<bw;++bx,block+=10){
        int colour[4][3];
        for(int k=0;k<3;++k){const int a=block[k],b=block[3+k];colour[0][k]=a;colour[1][k]=b;colour[2][k]=(2*a+b+1)/3;colour[3][k]=(a+2*b+1)/3;}
        uint32_t bits=block[6]|(uint32_t(block[7])<<8)|(uint32_t(block[8])<<16)|(uint32_t(block[9])<<24);
        for(int y=0;y<4;++y){BYTE* o=out+(size_t(by*4+y)*W+bx*4)*4;
            for(int x=0;x<4;++x,o+=4,bits>>=2){const int* c=colour[bits&3];o[0]=BYTE(c[0]);o[1]=BYTE(c[1]);o[2]=BYTE(c[2]);o[3]=255;}}
    }
    if(part.alpha)for(int by=0;by<bh;++by)for(int bx=0;bx<bw;++bx,block+=6){
        const int lo=block[0],hi=block[1],level[4]={lo,hi,(2*lo+hi+1)/3,(lo+2*hi+1)/3};
        uint32_t bits=block[2]|(uint32_t(block[3])<<8)|(uint32_t(block[4])<<16)|(uint32_t(block[5])<<24);
        for(int y=0;y<4;++y){BYTE* o=out+(size_t(by*4+y)*W+bx*4)*4+3;
            for(int x=0;x<4;++x,o+=4,bits>>=2)*o=BYTE(level[bits&3]);}
    }
    return true;
}
// The menu turned the textures on or off, or the download completed the pack: both packs are
// closed here, on the drawing thread, and opened again by the next texture that asks. What the
// card already holds stays as it is until the game loads it again.
static void hd_sync(){
    if(!hd_refresh.load(std::memory_order_relaxed)||!hd_refresh.exchange(false))return;
    if(hd_file!=INVALID_HANDLE_VALUE){CloseHandle(hd_file);hd_file=INVALID_HANDLE_VALUE;}
    if(hd_parts_file!=INVALID_HANDLE_VALUE){CloseHandle(hd_parts_file);hd_parts_file=INVALID_HANDLE_VALUE;}
    hd_known.clear();hd_seen.clear();
    hd_pictures.clear();hd_keys.clear();hd_data.clear();hd_anchor_keys.clear();hd_anchor_tiles.clear();hd_first.clear();
    hd_parts.clear();hd_part_sizes.clear();
    for(const auto& kept:hd_cache){hd_stale(kept.second.texture);real_delete_textures(1,&kept.second.texture);}
    hd_cache.clear();
    for(const auto& kept:hd_tiles){hd_stale(kept.second.texture);real_delete_textures(1,&kept.second.texture);}
    hd_tiles.clear();
    for(const auto& kept:hd_direct){hd_stale(kept.second.texture);real_delete_textures(1,&kept.second.texture);}
    hd_direct.clear();
    bg::release();
    hd_state=-1;hd_parts_state=-1;hd_redo=true;
    log(display_settings.hd_textures&&hd_pack_installed.load()?"texture hd: on\n":"texture hd: off\n");
}
static void forget_pieces(GLint id){
    const auto kept=hd_pieces.find(id);if(kept==hd_pieces.end())return;
    for(const auto& piece:kept->second)hd_piece_bytes-=piece.bytes.size();
    hd_pieces.erase(kept);
}
static void forget_part(GLint id){hd_doubled.erase(id);if(!hd_pieces.empty())forget_pieces(id);}
static void forget_parts(){hd_doubled.clear();hd_pieces.clear();hd_piece_bytes=0;}
static const HdPart* hd_part_find(const BYTE* data,size_t line,int w,int h){
    uint64_t key=0xCBF29CE484222325ULL^((uint64_t(w)<<32)|uint64_t(h));
    for(int r=0;r<h;++r){const BYTE* p=data+line*r;for(int c=0;c<w;++c,p+=4){uint32_t v;memcpy(&v,p,4);key=key*0x9E3779B97F4A7C15ULL+v;}}
    const auto at=std::lower_bound(hd_parts.begin(),hd_parts.end(),key,[](const HdPart& p,uint64_t k){return p.key<k;});
    return at!=hd_parts.end()&&at->key==key&&at->w==w&&at->h==h?&*at:nullptr;
}
// The game gives a texture a new image: whatever size the mod had given it is gone. The game
// reuses its texture names freely, a filter target one moment and a page the next.
static void specified(GLsizei w,GLsizei h,const void* data){
    if(hd_doubled.empty()&&hd_targets.empty()&&hd_pairs.empty()&&hd_pieces.empty())return;
    GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);hd_doubled.erase(id);hd_pairs.erase(id);if(!hd_pieces.empty())forget_pieces(id);
    const auto target=hd_targets.find(id);
    if(target!=hd_targets.end()){++hd_respecified;if(!data&&w==target->second.old_w&&h==target->second.old_h)++hd_respecified_same;hd_targets.erase(target);}
}
static bool part(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,const void* data){
    hd_sync();
    if(hd_parts_state<0)hd_parts_open();
    // With the pack closed a texture doubled before still takes its parts at double size.
    if((hd_parts_state<=0&&hd_doubled.empty()&&hd_pieces.empty())||target!=GL_TEXTURE_2D||level||!data||w<=0||h<=0||w>2048||h>2048||type!=GL_UNSIGNED_BYTE||(format!=GL_RGBA&&format!=0x80E1))return false;
    const bool candidate=hd_parts_state>0&&format==GL_RGBA&&hd_part_sizes.count((uint32_t(w)<<16)|uint32_t(h));
    if(!candidate&&hd_doubled.empty()&&hd_pieces.empty())return false;
    GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);
    auto doubled=hd_doubled.find(id);auto pieces=hd_pieces.find(id);
    if(doubled==hd_doubled.end()&&pieces==hd_pieces.end()&&!candidate)return false;
    GLint pbo=0,pack=0,row=0,align=4,skip_rows=0,skip_pixels=0;
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skip_rows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skip_pixels);
    if(pbo||skip_rows||skip_pixels)return false;
    const size_t line=size_t(row?row:w)*4;
    const HdPart* found=candidate?hd_part_find((const BYTE*)data,line,w,h):nullptr;
    if(doubled==hd_doubled.end()&&pieces==hd_pieces.end()&&!found)return false;
    if(hd_parts_state>0&&x>=0&&y>=0&&(pieces!=hd_pieces.end()||hd_piece_bytes<(size_t(192)<<20))){
        // Kept as the game wrote it; a part written again to the same place takes the place of the earlier one.
        std::vector<HdPiece>& list=pieces!=hd_pieces.end()?pieces->second:hd_pieces[id];
        HdPiece* piece=nullptr;
        for(auto& old:list)if(old.x==x&&old.y==y&&old.w==w&&old.h==h){piece=&old;break;}
        if(!piece){list.push_back(HdPiece{x,y,w,h,format,{}});piece=&list.back();piece->bytes.resize(size_t(w)*h*4);hd_piece_bytes+=piece->bytes.size();}
        piece->format=format;
        for(int r=0;r<h;++r)memcpy(&piece->bytes[size_t(r)*w*4],(const BYTE*)data+line*r,size_t(w)*4);
    }
    // Installed and switched off: the game writes the part itself.
    if(doubled==hd_doubled.end()&&(hd_parts_state!=1||!found))return false;
    static std::vector<BYTE> out;
    if(doubled==hd_doubled.end()){
        GLint tw=0,th=0,internal=0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&tw);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&th);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&internal);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
        if(pack||tw<=0||th<=0||tw>2048||th>2048||x<0||y<0||x+w>tw||y+h>th)return false;
        // What the texture holds stays, at double size.
        std::vector<BYTE> old(size_t(tw)*th*4);out.resize(size_t(tw)*th*16);
        GLint pack_row=0,pack_align=4;glGetIntegerv(GL_PACK_ROW_LENGTH,&pack_row);glGetIntegerv(GL_PACK_ALIGNMENT,&pack_align);
        glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_ALIGNMENT,4);
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,old.data());
        glPixelStorei(GL_PACK_ROW_LENGTH,pack_row);glPixelStorei(GL_PACK_ALIGNMENT,pack_align);
        hd_stretch(old.data(),size_t(tw)*4,tw,th,out.data());
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        real_tex_image(GL_TEXTURE_2D,0,internal,2*tw,2*th,0,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
        glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);
        doubled=hd_doubled.emplace(id,Doubled{tw,th}).first;
    }
    out.resize(size_t(w)*h*16);
    if(found&&hd_part_read(*found,out.data()))++hd_parts_used;
    else{hd_stretch((const BYTE*)data,line,w,h,out.data());++hd_parts_stretched;}
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
    real_tex_subimage(target,0,2*x,2*y,2*w,2*h,format,type,out.data());
    glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);
    if(hd_parts_used==1||!((hd_parts_used+hd_parts_stretched)%10)){char text[160];snprintf(text,sizeof(text),"texture hd: %u parts from the pack, %u stretched, %u textures doubled\n",hd_parts_used,hd_parts_stretched,(unsigned)hd_doubled.size());log(text);}
    return true;
}
// The menu's switch, shown at once. Every filter target whose page is still the one it was filled from is filled
// again: with the sharp page, or with the game's own filter at the size the game gave it.
static void hd_again_pages(){
    if(hd_pairs.empty()||hd_flip<0||!hd_filter_program)return;
    const GLint program=hd_filter_program,tex=pGetUniformLocation(program,"tex"),where=pGetUniformLocation(program,"params");
    GLint unit=0;if(tex<0||where<0)return;
    pGetUniformiv(program,tex,&unit);if(unit<0||unit>=4)return;
    GLint before=0,drawn=0,active=0,row=0,align=4,pack_row=0,pack_align=4;GLfloat old[4];
    glGetIntegerv(GL_CURRENT_PROGRAM,&before);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawn);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_PACK_ROW_LENGTH,&pack_row);glGetIntegerv(GL_PACK_ALIGNMENT,&pack_align);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_ALIGNMENT,4);
    static GLuint fbo=0;if(!fbo)pGenFramebuffers(1,&fbo);
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);pUseProgram(program);pActiveTexture(GL_TEXTURE0+unit);pGetUniformfv(program,where,old);
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_FALSE);
    const float u0=hd_flip&1?1.f:0.f,v0=hd_flip&2?1.f:0.f;
    const auto quad=[&]{
        glBegin(GL_QUADS);glColor4fv(hd_filter_colour);
        glTexCoord2f(u0,v0);glVertex2f(-1,-1);glTexCoord2f(1-u0,v0);glVertex2f(1,-1);glTexCoord2f(1-u0,1-v0);glVertex2f(1,1);glTexCoord2f(u0,1-v0);glVertex2f(-1,1);
        glEnd();
    };
    // The page goes into a texture of the mod's own, sampled the way the game samples the one it uploads pages into.
    static GLuint scratch=0;static std::vector<BYTE> hd(size_t(HD)*HD*4);
    if(!scratch){glGenTextures(1,&scratch);glBindTexture(GL_TEXTURE_2D,scratch);real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,256,256,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);}
    unsigned sharpened=0,patched=0,restored=0,stale=0,gone=0,other=0,plain=0;
    for(auto& entry:hd_pairs){
        const GLint target=entry.first;const HdPair& pair=entry.second;
        if(pair.params[3]>0){++other;continue;}
        if(!pair.page){++stale;continue;}
        if(!glIsTexture(target)){++gone;continue;}
        const BYTE* page=pair.page->data();
        auto enlarged=hd_targets.find(target);const HdKnown* info=hd_state>0?hd_look(page,256*4):nullptr;
        bool sharp=info&&info->pasted>0;const bool few=sharp&&info->few;GLuint ready=0;
        if(sharp&&!few){
            const auto kept=hd_cache.find(info->content);
            if(kept!=hd_cache.end()){ready=kept->second.texture;kept->second.used=++hd_clock;}
            else if(!hd_assemble(page,info->tiles,hd.data()))sharp=false;
        }
        if(!sharp&&enlarged==hd_targets.end()){++plain;continue;}       // the game's own filter is what the target holds
        int tw=HD,th=HD;
        if(sharp){
            if(enlarged==hd_targets.end()){
                Enlarged fresh{HD,HD,0,0,0,0};glBindTexture(GL_TEXTURE_2D,target);
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&fresh.old_w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&fresh.old_h);
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&fresh.format);
                if(fresh.old_w<=0||fresh.old_h<=0)continue;
                real_tex_image(GL_TEXTURE_2D,0,fresh.format,HD,HD,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);
                enlarged=hd_targets.emplace(target,fresh).first;
            }
        }else{
            tw=enlarged->second.old_w;th=enlarged->second.old_h;glBindTexture(GL_TEXTURE_2D,target);
            real_tex_image(GL_TEXTURE_2D,0,enlarged->second.format,tw,th,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);hd_targets.erase(enlarged);
        }
        pFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
        const GLfloat copy[4]={1e9f,1e9f,pair.params[2],pair.params[3]};
        glViewport(0,0,tw,th);
        if(sharp&&!few){
            enlarged->second.content=info->content;
            if(ready)glBindTexture(GL_TEXTURE_2D,ready);else hd_keep(info->content,hd.data());
            pUniform4fv(where,1,copy);quad();++sharpened;
        }else{
            GLint sampling[4]={GL_LINEAR,GL_LINEAR,0x812F,0x812F};
            if(glIsTexture(pair.source)){
                glBindTexture(GL_TEXTURE_2D,pair.source);
                glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&sampling[0]);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&sampling[1]);
                glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&sampling[2]);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&sampling[3]);
                if(sampling[0]!=GL_NEAREST&&sampling[0]!=GL_LINEAR)sampling[0]=GL_LINEAR;      // the mod's texture has one level
            }
            glBindTexture(GL_TEXTURE_2D,scratch);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,sampling[0]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,sampling[1]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,sampling[2]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,sampling[3]);
            real_tex_subimage(GL_TEXTURE_2D,0,0,0,256,256,0x80E1,GL_UNSIGNED_BYTE,page);
            pUniform4fv(where,1,pair.params);quad();
            if(few){
                enlarged->second.content=0;pUniform4fv(where,1,copy);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
                const int side=HT*HS;int drawn_tiles=0;
                for(int i=0;i<HP*HP&&drawn_tiles<HD_FEWEST;++i)if(info->tiles[i]!=0xFFFFFFFFu){
                    ++drawn_tiles;if(!hd_tile(info->tiles[i]))continue;
                    const int tx=i%HP,ty=i/HP;
                    glViewport(hd_flip&1?HD-(tx+1)*side:tx*side,hd_flip&2?HD-(ty+1)*side:ty*side,side,side);quad();
                }
                glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);++patched;
            }else ++restored;
        }
        hd_stale(GLuint(target));
    }
    pFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
    pUniform4fv(where,1,old);pUseProgram(before);pBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawn);
    glPopAttrib();pActiveTexture(active);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);glPixelStorei(GL_PACK_ROW_LENGTH,pack_row);glPixelStorei(GL_PACK_ALIGNMENT,pack_align);
    char line[300];snprintf(line,sizeof(line),"texture hd: switched at once, %u pages made sharp, %u with a few sharp tiles, %u given back to the game's filter (%u left as they are, %u without their page, %u gone, %u other; %u targets still enlarged)\n",sharpened,patched,restored,plain,stale,gone,other,(unsigned)hd_targets.size());log(line);
}
// The same for the textures that take the Remaster's own parts: doubled with the pack's pictures, or given
// back their own size with the parts as the game wrote them.
static void hd_again_parts(){
    if(hd_parts_state<0)hd_parts_open();
    const bool on=hd_parts_state==1;
    if(on?hd_pieces.empty():hd_doubled.empty())return;
    GLint bound=0,row=0,align=4,pack_row=0,pack_align=4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_PACK_ROW_LENGTH,&pack_row);glGetIntegerv(GL_PACK_ALIGNMENT,&pack_align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_ALIGNMENT,4);
    static std::vector<BYTE> small,large,out;unsigned changed_textures=0;
    const auto size=[](GLint& w,GLint& h,GLint& internal){
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&internal);
    };
    if(on){
        for(const auto& entry:hd_pieces){
            const GLint id=entry.first;
            if(hd_doubled.count(id)||!glIsTexture(id))continue;
            bool any=false;
            for(const auto& piece:entry.second)if(piece.format==GL_RGBA&&hd_part_find(piece.bytes.data(),size_t(piece.w)*4,piece.w,piece.h)){any=true;break;}
            if(!any)continue;
            GLint tw=0,th=0,internal=0;glBindTexture(GL_TEXTURE_2D,id);size(tw,th,internal);
            if(tw<=0||th<=0||tw>2048||th>2048)continue;
            small.resize(size_t(tw)*th*4);large.resize(size_t(tw)*th*16);
            glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,small.data());
            hd_stretch(small.data(),size_t(tw)*4,tw,th,large.data());
            real_tex_image(GL_TEXTURE_2D,0,internal,2*tw,2*th,0,GL_RGBA,GL_UNSIGNED_BYTE,large.data());
            hd_doubled.emplace(id,Doubled{tw,th});
            for(const auto& piece:entry.second){
                if(piece.x+piece.w>tw||piece.y+piece.h>th)continue;
                out.resize(size_t(piece.w)*piece.h*16);
                const HdPart* found=piece.format==GL_RGBA?hd_part_find(piece.bytes.data(),size_t(piece.w)*4,piece.w,piece.h):nullptr;
                if(!found||!hd_part_read(*found,out.data()))hd_stretch(piece.bytes.data(),size_t(piece.w)*4,piece.w,piece.h,out.data());
                real_tex_subimage(GL_TEXTURE_2D,0,2*piece.x,2*piece.y,2*piece.w,2*piece.h,piece.format,GL_UNSIGNED_BYTE,out.data());
            }
            hd_stale(GLuint(id));++changed_textures;
        }
    }else{
        for(const auto& entry:hd_doubled){
            const GLint id=entry.first;const int tw=entry.second.w,th=entry.second.h;
            if(!glIsTexture(id))continue;
            GLint w=0,h=0,internal=0;glBindTexture(GL_TEXTURE_2D,id);size(w,h,internal);
            if(w!=2*tw||h!=2*th)continue;
            large.resize(size_t(w)*h*4);small.resize(size_t(tw)*th*4);
            glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,large.data());
            for(int y=0;y<th;++y)for(int x=0;x<tw;++x)for(int k=0;k<4;++k){
                const BYTE* p=&large[(size_t(2*y)*w+2*x)*4+k];small[(size_t(y)*tw+x)*4+k]=BYTE((p[0]+p[4]+p[size_t(w)*4]+p[size_t(w)*4+4]+2)>>2);
            }
            real_tex_image(GL_TEXTURE_2D,0,internal,tw,th,0,GL_RGBA,GL_UNSIGNED_BYTE,small.data());
            const auto kept=hd_pieces.find(id);
            if(kept!=hd_pieces.end())for(const auto& piece:kept->second){
                if(piece.x+piece.w>tw||piece.y+piece.h>th)continue;
                real_tex_subimage(GL_TEXTURE_2D,0,piece.x,piece.y,piece.w,piece.h,piece.format,GL_UNSIGNED_BYTE,piece.bytes.data());
            }
            hd_stale(GLuint(id));++changed_textures;
        }
        hd_doubled.clear();
    }
    glBindTexture(GL_TEXTURE_2D,bound);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);glPixelStorei(GL_PACK_ROW_LENGTH,pack_row);glPixelStorei(GL_PACK_ALIGNMENT,pack_align);
    char line[120];snprintf(line,sizeof(line),"texture hd: switched at once, %u textures of parts %s\n",changed_textures,on?"doubled":"given back their size");log(line);
}
// Once a frame, at its end: the switch is taken up even while the game uploads nothing.
static void frame_end(){
    hd_sync();
    bg::frame();
    if(!hd_redo)return;
    GLint pbo=0,pack=0;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
    if(pbo||pack)return;                                    // tried again at the next frame's end
    hd_redo=false;
    if(hd_state<0)hd_open();
    hd_again_pages();hd_again_parts();
}
}
static void APIENTRY tex_image_hook(GLenum target,GLint level,GLint format,GLsizei w,GLsizei h,GLint border,GLenum pixel_format,GLenum type,const void*data){
    texture_dump::see("image",target,level,0,0,w,h,pixel_format,type,data);texture_dump::uploaded(target,level,w,h,pixel_format,type,data);
    if(target==GL_TEXTURE_2D&&!level)texture_dump::specified(w,h,data);
    invalidate_texture(target);
    real_tex_image(target,level,format,w,h,border,pixel_format,type,data);
}
static void APIENTRY tex_subimage_hook(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,const void*data){
    texture_dump::see("part",target,level,x,y,w,h,format,type,data);texture_dump::changed();
    invalidate_texture(target);
    if(texture_dump::part(target,level,x,y,w,h,format,type,data))return;
    real_tex_subimage(target,level,x,y,w,h,format,type,data);
}
static void APIENTRY copy_tex_hook(GLenum target,GLint level,GLenum format,GLint x,GLint y,GLsizei w,GLsizei h,GLint border){
    texture_dump::changed();if(target==GL_TEXTURE_2D&&!level)texture_dump::specified(w,h,nullptr);
    invalidate_texture(target);real_copy_tex(target,level,format,x,y,w,h,border);
}
// A texture name can return with new parameters after a delete. Forget
// every name the engine, GLEW or the mod itself creates or deletes.
static void forget_texture_names(GLsizei count,const GLuint* ids){
    if(ids)for(GLsizei i=0;i<count;i++){
        parameter_cache.erase(ids[i]);texture_dump::forget(GLint(ids[i]));
        // Deleting a bound texture binds zero in its place.
        for(auto& b:unit_binding)if(b==GLint(ids[i]))b=-1;
    }
}
static void (APIENTRY *real_gen_textures)(GLsizei,GLuint*)=glGenTextures;
static void APIENTRY gen_textures_hook(GLsizei count,GLuint* ids){
    real_gen_textures(count,ids);forget_texture_names(count,ids);
}
static void (APIENTRY *own_gen_textures)(GLsizei,GLuint*)=glGenTextures;
static void (APIENTRY *own_delete_textures)(GLsizei,const GLuint*)=glDeleteTextures;
static void APIENTRY own_gen_textures_hook(GLsizei count,GLuint* ids){
    own_gen_textures(count,ids);forget_texture_names(count,ids);
}
static void APIENTRY own_delete_textures_hook(GLsizei count,const GLuint* ids){
    forget_texture_names(count,ids);own_delete_textures(count,ids);
}
static void APIENTRY delete_textures_hook(GLsizei count,const GLuint*ids){
    if(!inside&&loaded&&wglGetCurrentContext()==context)for(int i=0;i<count;i++)texture_cache.erase(ids[i]);
    forget_texture_names(count,ids);
    real_delete_textures(count,ids);
}
#include "field_raster.h"
struct State {
    GLint viewport[4],scissor[4],depth_func,cull_face,front_face,alpha_func,shade,logic,polygon[2];
    GLint src_rgb,dst_rgb,src_alpha,dst_alpha,eq_rgb,eq_alpha;GLint program=0;
    bool depth,blend,cull,alpha,scissor_on,logic_on,offset_fill,srgb;
    GLboolean mask[4],depth_mask;GLdouble depth_range[2],clear_depth;
    GLfloat blend_color[4],clear_color[4],alpha_ref,offset_factor,offset_units,line_width,point_size;
    GLint clear_stencil;float model[16],projection[16];TextureState texture[4];std::vector<Uniform> uniforms;
};
static bool uses_blend_constant(GLint factor){
    return factor==GL_CONSTANT_COLOR||factor==GL_ONE_MINUS_CONSTANT_COLOR||
           factor==GL_CONSTANT_ALPHA||factor==GL_ONE_MINUS_CONSTANT_ALPHA;
}
// Windows: fixed-function state the engine changes only through imported
// calls the mod observes. One read is kept until such a call, a swap or any
// presentation by the mod. A sampled full read guards the cache: a single
// mismatch turns it off for the session.
struct FixedRead {
    GLint viewport[4],scissor[4],front_face,shade,depth_func,cull_face,alpha_func,logic,clear_stencil,polygon[2],env[4];
    GLboolean clip,depth,blend,cull,alpha,scissor_on,logic_on,offset_fill,srgb,mask[4],depth_mask,texture[4],extra[3];
    GLint src_rgb,dst_rgb,src_alpha,dst_alpha,eq_rgb,eq_alpha;GLfloat blend_color[4];
    GLdouble clear_depth,depth_range[2];
    GLfloat alpha_ref,clear_color[4],offset_factor,offset_units,line_width,point_size;
};
static bool fixed_cache_enabled=false,fixed_cache_valid=false;
// query_count diagnostics: full reads and what forgot the cached state.
static unsigned fixed_full_reads=0,fixed_forgets[8]={};
// Values the GLEW observers follow; read from the driver when unknown.
static bool glew_state_disabled=false;
static GLint tracked_value(GLint& value,GLenum name){
    if(!glew_state::installed){GLint fresh=0;glGetIntegerv(name,&fresh);return fresh;}
    if(value<0)glGetIntegerv(name,&value);
    return value;
}
static GLint tracked_active_texture(){return tracked_value(glew_state::active,GL_ACTIVE_TEXTURE);}
static GLint tracked_client_texture(){return tracked_value(glew_state::client,GL_CLIENT_ACTIVE_TEXTURE);}
static GLint tracked_program(){return tracked_value(glew_state::program,GL_CURRENT_PROGRAM);}
static GLint tracked_array_buffer(){return tracked_value(glew_state::array_buffer,GL_ARRAY_BUFFER_BINDING);}
static GLint tracked_element_buffer(){return tracked_value(glew_state::element_buffer,GL_ELEMENT_ARRAY_BUFFER_BINDING);}
static FixedRead fixed_cache;
static unsigned fixed_cache_reads=0;
// Both stencil faces, followed through the engine's stencil calls. Masks
// keep their bits as the driver returns them; a reference out of the 8-bit
// range, which the driver clamps, is read again instead. A driver that
// returns masks differently fails the sampled check and turns this off.
static struct StencilCache {bool known=false;GLint face[2][7];} stencil_cache;
static bool stencil_cache_enabled=false;
// Matrices: the engine loads them through imported calls. A load copies
// the given matrix; any other change forgets the matrix it touches.
static struct MatrixCache {bool mode_known=false;GLint mode=GL_MODELVIEW;bool model=false,projection=false,texture=false;
    float m[16],p[16],t[4][16];} matrix_cache;
static void forget_fixed_state(){++fixed_forgets[0];fixed_cache_valid=false;stencil_cache.known=false;matrix_cache.mode_known=matrix_cache.model=matrix_cache.projection=matrix_cache.texture=false;glew_state::forget();}
static FixedRead read_fixed_state(){
    FixedRead f;memset(&f,0,sizeof(f));
    for(int j=0;j<6;j++)f.clip|=glIsEnabled(GL_CLIP_PLANE0+j);
    glGetIntegerv(GL_VIEWPORT,f.viewport);glGetIntegerv(GL_SCISSOR_BOX,f.scissor);
    f.depth=glIsEnabled(GL_DEPTH_TEST);f.blend=glIsEnabled(GL_BLEND);f.cull=glIsEnabled(GL_CULL_FACE);
    f.alpha=glIsEnabled(GL_ALPHA_TEST);f.scissor_on=glIsEnabled(GL_SCISSOR_TEST);f.logic_on=glIsEnabled(GL_COLOR_LOGIC_OP);
    f.offset_fill=glIsEnabled(GL_POLYGON_OFFSET_FILL);f.srgb=glIsEnabled(GL_FRAMEBUFFER_SRGB);
    f.extra[0]=glIsEnabled(GL_STENCIL_TEST);f.extra[1]=glIsEnabled(GL_FOG);f.extra[2]=glIsEnabled(GL_LIGHTING);
    glGetIntegerv(GL_BLEND_SRC_RGB,&f.src_rgb);glGetIntegerv(GL_BLEND_DST_RGB,&f.dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA,&f.src_alpha);glGetIntegerv(GL_BLEND_DST_ALPHA,&f.dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB,&f.eq_rgb);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&f.eq_alpha);
    glGetFloatv(GL_BLEND_COLOR,f.blend_color);
    glGetIntegerv(GL_FRONT_FACE,&f.front_face);glGetIntegerv(GL_SHADE_MODEL,&f.shade);
    glGetIntegerv(GL_DEPTH_FUNC,&f.depth_func);glGetIntegerv(GL_CULL_FACE_MODE,&f.cull_face);
    glGetIntegerv(GL_ALPHA_TEST_FUNC,&f.alpha_func);glGetFloatv(GL_ALPHA_TEST_REF,&f.alpha_ref);
    glGetIntegerv(GL_LOGIC_OP_MODE,&f.logic);
    glGetIntegerv(GL_STENCIL_CLEAR_VALUE,&f.clear_stencil);
    glGetDoublev(GL_DEPTH_CLEAR_VALUE,&f.clear_depth);glGetFloatv(GL_COLOR_CLEAR_VALUE,f.clear_color);
    glGetIntegerv(GL_POLYGON_MODE,f.polygon);glGetBooleanv(GL_COLOR_WRITEMASK,f.mask);glGetBooleanv(GL_DEPTH_WRITEMASK,&f.depth_mask);
    glGetDoublev(GL_DEPTH_RANGE,f.depth_range);
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&f.offset_factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&f.offset_units);
    glGetFloatv(GL_LINE_WIDTH,&f.line_width);glGetFloatv(GL_POINT_SIZE,&f.point_size);
    GLint active=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    for(int j=0;j<4;j++){pActiveTexture(GL_TEXTURE0+j);f.texture[j]=glIsEnabled(GL_TEXTURE_2D);glGetTexEnviv(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,&f.env[j]);}
    pActiveTexture(active);return f;
}
static const FixedRead* cached_fixed_state(){
    if(!fixed_cache_enabled)return nullptr;
    if(!fixed_cache_valid){++fixed_full_reads;fixed_cache=read_fixed_state();fixed_cache_valid=true;return &fixed_cache;}
    // Verify a sample of cached reads, and every one in the diagnostic check.
    if(cache_check||(++fixed_cache_reads&cache_sample_mask)==0){
        const FixedRead fresh=read_fixed_state();
        if(cache_check)++cache_check_stats.fixed;
        if(glew_state::installed){
            GLint fresh[5];
            glGetIntegerv(GL_ACTIVE_TEXTURE,&fresh[0]);glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE,&fresh[1]);glGetIntegerv(GL_CURRENT_PROGRAM,&fresh[2]);
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&fresh[3]);glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&fresh[4]);
            const GLint known[5]={glew_state::active,glew_state::client,glew_state::program,glew_state::array_buffer,glew_state::element_buffer};
            for(int k=0;k<5;k++)if(known[k]>=0&&known[k]!=fresh[k]){
                if(cache_check){
                    ++cache_check_stats.fixed_mismatches;
                    char line[96];snprintf(line,sizeof(line),"tracked GLEW state %d mismatch: %d cached %d\n",k,fresh[k],known[k]);log(line);
                    glew_state::forget();
                }else{
                    glew_state_disabled=true;glew_state::installed=false;glew_state::forget();
                    log("tracked GLEW state mismatch; reading it on every draw for this session\n");
                }
                break;
            }
        }
        if(!glew_state::installed){
            // Equations and colour are read live without the GLEW observers.
            fixed_cache.eq_rgb=fresh.eq_rgb;fixed_cache.eq_alpha=fresh.eq_alpha;
            memcpy(fixed_cache.blend_color,fresh.blend_color,sizeof(fresh.blend_color));
        }
        bool matrices_same=true;
        if(matrix_cache.model||matrix_cache.projection||matrix_cache.texture){
            float m[16];
            if(matrix_cache.model){glGetFloatv(GL_MODELVIEW_MATRIX,m);matrices_same&=!memcmp(m,matrix_cache.m,sizeof(m));}
            if(matrix_cache.projection){glGetFloatv(GL_PROJECTION_MATRIX,m);matrices_same&=!memcmp(m,matrix_cache.p,sizeof(m));}
            if(matrix_cache.texture){
                GLint active=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
                for(int j=0;j<4;j++){pActiveTexture(GL_TEXTURE0+j);glGetFloatv(GL_TEXTURE_MATRIX,m);matrices_same&=!memcmp(m,matrix_cache.t[j],sizeof(m));}
                pActiveTexture(active);
            }
            if(matrix_cache.mode_known){GLint mode=0;glGetIntegerv(GL_MATRIX_MODE,&mode);matrices_same&=mode==matrix_cache.mode;}
        }
        if(cache_check&&(memcmp(&fresh,&fixed_cache,sizeof(fresh))||!matrices_same)){
            static unsigned described=0;
            if(described<40){
                ++described;
                std::string what="fixed mismatch:";
#define FIELD(x) if(memcmp(&fresh.x,&fixed_cache.x,sizeof(fresh.x)))what+=" " #x;
                FIELD(viewport)FIELD(scissor)FIELD(front_face)FIELD(shade)FIELD(depth_func)FIELD(cull_face)FIELD(alpha_func)FIELD(logic)
                FIELD(clear_stencil)FIELD(polygon)FIELD(env)FIELD(clip)FIELD(depth)FIELD(blend)FIELD(cull)FIELD(alpha)FIELD(scissor_on)
                FIELD(logic_on)FIELD(offset_fill)FIELD(srgb)FIELD(mask)FIELD(depth_mask)FIELD(texture)FIELD(extra)FIELD(src_rgb)FIELD(dst_rgb)
                FIELD(src_alpha)FIELD(dst_alpha)FIELD(eq_rgb)FIELD(eq_alpha)FIELD(blend_color)FIELD(clear_depth)FIELD(depth_range)
                FIELD(alpha_ref)FIELD(clear_color)FIELD(offset_factor)FIELD(offset_units)FIELD(line_width)FIELD(point_size)
#undef FIELD
                if(!matrices_same){
                    float m[16];GLint mode=0;glGetIntegerv(GL_MATRIX_MODE,&mode);
                    if(matrix_cache.model){glGetFloatv(GL_MODELVIEW_MATRIX,m);if(memcmp(m,matrix_cache.m,sizeof(m)))what+=" modelview";}
                    if(matrix_cache.projection){glGetFloatv(GL_PROJECTION_MATRIX,m);if(memcmp(m,matrix_cache.p,sizeof(m)))what+=" projection";}
                    if(matrix_cache.texture)what+=" (texture matrices tracked)";
                    if(matrix_cache.mode_known&&mode!=matrix_cache.mode)what+=" matrix_mode";
                }
                char extra[96];snprintf(extra,sizeof(extra)," | src %x/%x cached %x/%x\n",fresh.src_rgb,fresh.dst_rgb,fixed_cache.src_rgb,fixed_cache.dst_rgb);
                what+=extra;log(what.c_str());
            }
        }
        if(memcmp(&fresh,&fixed_cache,sizeof(fresh))||!matrices_same){
            if(!matrices_same)matrix_cache.model=matrix_cache.projection=matrix_cache.texture=matrix_cache.mode_known=false;
            if(cache_check)++cache_check_stats.fixed_mismatches;
            else{fixed_cache_enabled=false;log("fixed state cache mismatch; reading state on every draw for this session\n");return nullptr;}
            fixed_cache=fresh;
        }
    }
    return &fixed_cache;
}
static void read_stencil(GLint (&face)[2][7]){
    for(int j=0;j<2;j++)for(int k=0;k<7;k++)glGetIntegerv(stencil_keys[j][k],&face[j][k]);
}
static const GLint (*cached_stencil())[7]{
    if(!stencil_cache_enabled||!glew_state::installed)return nullptr;
    auto& c=stencil_cache;
    if(!c.known){read_stencil(c.face);c.known=true;return c.face;}
    static unsigned reads=0;
    if(cache_check||(++reads&cache_sample_mask)==0){
        GLint fresh[2][7];read_stencil(fresh);
        if(cache_check)++cache_check_stats.stencil;
        if(memcmp(fresh,c.face,sizeof(fresh))){
            if(cache_check){
                ++cache_check_stats.stencil_mismatches;
                static unsigned described=0;
                if(described++<20){
                    std::string what="stencil mismatch:";
                    for(int j=0;j<2;j++)for(int k=0;k<7;k++)if(fresh[j][k]!=c.face[j][k]){
                        char item[48];snprintf(item,sizeof(item)," %d.%d=%x cached %x",j,k,unsigned(fresh[j][k]),unsigned(c.face[j][k]));what+=item;}
                    what+="\n";log(what.c_str());
                }
            }else{
                stencil_cache_enabled=false;c.known=false;
                log("stencil cache mismatch; reading stencil state on every draw for this session\n");
                return nullptr;
            }
            memcpy(c.face,fresh,sizeof(fresh));
        }
    }
    return c.face;
}
static State get_state(RasterExtra* extra=nullptr,bool stencil_clear=false,unsigned* inputs=nullptr,bool terrain_draw=false) {
    State s{};
    const FixedRead* fixed=terrain_draw?nullptr:cached_fixed_state();
    GLint active;
    if(fixed)active=tracked_active_texture();else glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    if(extra){
        const GLint (*faces)[7]=fixed&&(fixed->extra[0]||stencil_clear)?cached_stencil():nullptr;
        read_extra(*extra,stencil_clear,fixed?fixed->extra:nullptr,faces);
    }
    if(fixed){
        demand(!fixed->clip,"clip planes unsupported");
        memcpy(s.viewport,fixed->viewport,sizeof(s.viewport));memcpy(s.scissor,fixed->scissor,sizeof(s.scissor));
    }else{
    for(int j=0;j<6;j++)demand(!glIsEnabled(GL_CLIP_PLANE0+j),"clip planes unsupported");
    glGetIntegerv(GL_VIEWPORT,s.viewport);glGetIntegerv(GL_SCISSOR_BOX,s.scissor);
    }
    if(fixed)s.program=tracked_program();else glGetIntegerv(GL_CURRENT_PROGRAM,&s.program);
    s.uniforms=uniforms(s.program,inputs,terrain_draw);
    if(extra){demand(!extra->lighting||s.program||stencil_clear,"fixed-function light parameters not captured");
        demand(!extra->fog||s.program||extra->fog_source==GL_FRAGMENT_DEPTH,"fixed-function fog coordinate array unsupported");}
    if(fixed){
        auto& mc=matrix_cache;
        if(!mc.model){glGetFloatv(GL_MODELVIEW_MATRIX,mc.m);mc.model=true;}
        if(!mc.projection){glGetFloatv(GL_PROJECTION_MATRIX,mc.p);mc.projection=true;}
        if(!mc.mode_known){glGetIntegerv(GL_MATRIX_MODE,&mc.mode);mc.mode_known=true;}
        memcpy(s.model,mc.m,sizeof(s.model));memcpy(s.projection,mc.p,sizeof(s.projection));
    }else{glGetFloatv(GL_MODELVIEW_MATRIX,s.model);glGetFloatv(GL_PROJECTION_MATRIX,s.projection);}
    if(fixed){
        const auto& f=*fixed;
        s.depth=f.depth;s.blend=f.blend;s.cull=f.cull;s.alpha=f.alpha;s.scissor_on=f.scissor_on;s.logic_on=f.logic_on;
        s.offset_fill=f.offset_fill;s.srgb=f.srgb;s.front_face=f.front_face;s.shade=f.shade;s.depth_func=f.depth_func;
        s.cull_face=f.cull_face;s.alpha_func=f.alpha_func;s.alpha_ref=f.alpha_ref;s.logic=f.logic;
        if(s.blend){
            // Equations and the constant colour change through GLEW entries:
            // the cached values hold only while those are observed.
            s.src_rgb=f.src_rgb;s.dst_rgb=f.dst_rgb;s.src_alpha=f.src_alpha;s.dst_alpha=f.dst_alpha;
            if(glew_state::installed){s.eq_rgb=f.eq_rgb;s.eq_alpha=f.eq_alpha;memcpy(s.blend_color,f.blend_color,sizeof(s.blend_color));}
            else{
                glGetIntegerv(GL_BLEND_EQUATION_RGB,&s.eq_rgb);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&s.eq_alpha);
                glGetFloatv(GL_BLEND_COLOR,s.blend_color);
            }
        }else{
            // Factors of a disabled blend never reach a pixel; the replay
            // restores the same disabled state with neutral factors.
            s.src_rgb=s.src_alpha=GL_ONE;s.dst_rgb=s.dst_alpha=GL_ZERO;s.eq_rgb=s.eq_alpha=GL_FUNC_ADD;
        }
        s.clear_stencil=f.clear_stencil;s.clear_depth=f.clear_depth;memcpy(s.clear_color,f.clear_color,sizeof(s.clear_color));
        memcpy(s.polygon,f.polygon,sizeof(s.polygon));memcpy(s.mask,f.mask,sizeof(s.mask));s.depth_mask=f.depth_mask;
        memcpy(s.depth_range,f.depth_range,sizeof(s.depth_range));
        s.offset_factor=f.offset_factor;s.offset_units=f.offset_units;s.line_width=f.line_width;s.point_size=f.point_size;
        unsigned sampled=0;
        for(const auto& u:s.uniforms)if(u.type==GL_SAMPLER_2D)sampled|=1u<<u.i[0];
        const bool texture_matrices=matrix_cache.texture;
        for(int j=0;j<4;j++){auto&t=s.texture[j];
            t.enabled=f.texture[j];t.env=f.env[j];
            const bool used=!inputs||(s.program?bool(sampled&(1u<<j)):t.enabled);
            if(used||!texture_matrices)pActiveTexture(GL_TEXTURE0+j);
            if(used)t.id=sampled_binding();
            if(t.id)t.parameters=bound_texture_parameters(GLuint(t.id));
            if(texture_matrices)memcpy(t.matrix,matrix_cache.t[j],sizeof(t.matrix));
            else{glGetFloatv(GL_TEXTURE_MATRIX,t.matrix);memcpy(matrix_cache.t[j],t.matrix,sizeof(t.matrix));}
            if(!used){t.enabled=false;t.env=GL_MODULATE;}
            if(t.enabled&&t.env!=GL_MODULATE&&t.env!=GL_REPLACE&&t.env!=GL_DECAL){pActiveTexture(active);demand(false,"texture combining unsupported");}}
        matrix_cache.texture=true;
        pActiveTexture(active);return s;
    }
    s.depth=glIsEnabled(GL_DEPTH_TEST);s.blend=glIsEnabled(GL_BLEND);s.cull=glIsEnabled(GL_CULL_FACE);
    s.alpha=glIsEnabled(GL_ALPHA_TEST);s.scissor_on=glIsEnabled(GL_SCISSOR_TEST);s.logic_on=glIsEnabled(GL_COLOR_LOGIC_OP);
    s.offset_fill=glIsEnabled(GL_POLYGON_OFFSET_FILL);
    s.srgb=glIsEnabled(GL_FRAMEBUFFER_SRGB);
#define GI(key,field) glGetIntegerv(key,&s.field)
    GI(GL_FRONT_FACE,front_face);GI(GL_SHADE_MODEL,shade);
    if(!terrain_draw||s.depth){GI(GL_DEPTH_FUNC,depth_func);}else s.depth_func=GL_LESS;
    if(!terrain_draw||s.cull){GI(GL_CULL_FACE_MODE,cull_face);}else s.cull_face=GL_BACK;
    if(!terrain_draw||s.alpha){GI(GL_ALPHA_TEST_FUNC,alpha_func);glGetFloatv(GL_ALPHA_TEST_REF,&s.alpha_ref);}else s.alpha_func=GL_ALWAYS;
    if(!terrain_draw||s.logic_on){GI(GL_LOGIC_OP_MODE,logic);}else s.logic=GL_COPY;
    if(!terrain_draw||s.blend){
        GI(GL_BLEND_SRC_RGB,src_rgb);GI(GL_BLEND_DST_RGB,dst_rgb);
        GI(GL_BLEND_SRC_ALPHA,src_alpha);GI(GL_BLEND_DST_ALPHA,dst_alpha);GI(GL_BLEND_EQUATION_RGB,eq_rgb);GI(GL_BLEND_EQUATION_ALPHA,eq_alpha);
        if(!terrain_draw||uses_blend_constant(s.src_rgb)||uses_blend_constant(s.dst_rgb)||
           uses_blend_constant(s.src_alpha)||uses_blend_constant(s.dst_alpha))
            glGetFloatv(GL_BLEND_COLOR,s.blend_color);
    }else{s.src_rgb=s.src_alpha=GL_ONE;s.dst_rgb=s.dst_alpha=GL_ZERO;s.eq_rgb=s.eq_alpha=GL_FUNC_ADD;}
    // A clear is recorded separately with its actual masks and clear values.
    if(!terrain_draw){
        GI(GL_STENCIL_CLEAR_VALUE,clear_stencil);
        glGetDoublev(GL_DEPTH_CLEAR_VALUE,&s.clear_depth);glGetFloatv(GL_COLOR_CLEAR_VALUE,s.clear_color);
    }else s.clear_depth=1;
#undef GI
    glGetIntegerv(GL_POLYGON_MODE,s.polygon);glGetBooleanv(GL_COLOR_WRITEMASK,s.mask);glGetBooleanv(GL_DEPTH_WRITEMASK,&s.depth_mask);
    glGetDoublev(GL_DEPTH_RANGE,s.depth_range);
    if(!terrain_draw||s.offset_fill){
        glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&s.offset_factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&s.offset_units);
    }
    s.line_width=s.point_size=1;
    if(!terrain_draw||s.polygon[0]==GL_LINE||s.polygon[1]==GL_LINE)glGetFloatv(GL_LINE_WIDTH,&s.line_width);
    if(!terrain_draw||s.polygon[0]==GL_POINT||s.polygon[1]==GL_POINT)glGetFloatv(GL_POINT_SIZE,&s.point_size);
    // Query only units restored below; reject combining until implemented.
    unsigned sampled=0;
    for(const auto& u:s.uniforms)if(u.type==GL_SAMPLER_2D)sampled|=1u<<u.i[0];
    for(int j=0;j<4;j++){pActiveTexture(GL_TEXTURE0+j);auto&t=s.texture[j];
        const bool unused_sampler=deck_renderer&&inputs&&s.program&&!(sampled&(1u<<j));
        if(!unused_sampler)t.enabled=glIsEnabled(GL_TEXTURE_2D);
        const bool used=!inputs||(s.program?bool(sampled&(1u<<j)):t.enabled);
        if(used)glGetIntegerv(GL_TEXTURE_BINDING_2D,&t.id);
        if(t.id)t.parameters=bound_texture_parameters(GLuint(t.id));
        if(!deck_renderer||used)glGetTexEnviv(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,&t.env);
        glGetFloatv(GL_TEXTURE_MATRIX,t.matrix);
        if(!used){t.enabled=false;t.env=GL_MODULATE;}
        if(t.enabled&&t.env!=GL_MODULATE&&t.env!=GL_REPLACE&&t.env!=GL_DECAL){pActiveTexture(active);demand(false,"texture combining unsupported");}}
    pActiveTexture(active);return s;
}
static std::unordered_map<GLuint,GLuint> replay_textures;
static bool same_texture_units(const State& a,const State& b){
    for(int unit=0;unit<4;++unit){
        const auto& x=a.texture[unit];const auto& y=b.texture[unit];
        if(x.copy!=y.copy||memcmp(&x,&y,offsetof(TextureState,copy)))return false;
    }
    return true;
}
static bool same_uniforms(const State& a,const State& b){
    if(a.program!=b.program||a.uniforms.size()!=b.uniforms.size())return false;
    for(size_t i=0;i<a.uniforms.size();++i){
        const auto& x=a.uniforms[i];const auto& y=b.uniforms[i];
        if(!same_uniform(x,y))return false;
    }
    return true;
}
using SamplerState=std::unordered_map<GLuint,TextureParameters>;
static void set_state(const State&s,const State* prior,bool restore_view,SamplerState* samplers=nullptr) {
    // The wide camera overrides only viewport, scissor and projection.
    if(!prior||restore_view||memcmp(s.viewport,prior->viewport,sizeof(s.viewport)))glViewport(s.viewport[0],s.viewport[1],s.viewport[2],s.viewport[3]);
    if(!prior||restore_view||memcmp(s.scissor,prior->scissor,sizeof(s.scissor)))glScissor(s.scissor[0],s.scissor[1],s.scissor[2],s.scissor[3]);
    if(!prior||restore_view||memcmp(s.projection,prior->projection,sizeof(s.projection))){glMatrixMode(GL_PROJECTION);glLoadMatrixf(s.projection);}
    if(!prior||memcmp(s.model,prior->model,sizeof(s.model))){glMatrixMode(GL_MODELVIEW);glLoadMatrixf(s.model);}
    // Viewport, scissor and program are handled separately. On Proton their
    // changes must not re-issue unrelated blend, mask and raster settings.
    const size_t raster_begin=deck_renderer?offsetof(State,depth_func):0;
    const bool raster_changed=!prior||(deck_renderer?
        memcmp(&s.depth_func,&prior->depth_func,offsetof(State,program)-raster_begin)||
        memcmp(&s.depth,&prior->depth,offsetof(State,model)-offsetof(State,depth)):
        memcmp(&s,prior,offsetof(State,model)));
    if(raster_changed&&samplers&&prior){
        // Terrain often changes one blending or depth setting between adjacent
        // triangles. Keep the rest of the compatibility state on the driver.
        auto toggle=[&](GLenum key,bool value,bool before){if(value!=before)cap(key,value);};
        const auto& p=*prior;
        toggle(GL_DEPTH_TEST,s.depth,p.depth);toggle(GL_BLEND,s.blend,p.blend);
        toggle(GL_CULL_FACE,s.cull,p.cull);toggle(GL_ALPHA_TEST,s.alpha,p.alpha);
        toggle(GL_SCISSOR_TEST,s.scissor_on,p.scissor_on);toggle(GL_COLOR_LOGIC_OP,s.logic_on,p.logic_on);
        toggle(GL_POLYGON_OFFSET_FILL,s.offset_fill,p.offset_fill);toggle(GL_FRAMEBUFFER_SRGB,s.srgb,p.srgb);
        if(s.depth_func!=p.depth_func)glDepthFunc(s.depth_func);
        if(s.depth_mask!=p.depth_mask)glDepthMask(s.depth_mask);
        if(memcmp(s.depth_range,p.depth_range,sizeof(s.depth_range)))glDepthRange(s.depth_range[0],s.depth_range[1]);
        if(s.cull_face!=p.cull_face)glCullFace(s.cull_face);
        if(s.front_face!=p.front_face)glFrontFace(s.front_face);
        if(s.alpha_func!=p.alpha_func||s.alpha_ref!=p.alpha_ref)glAlphaFunc(s.alpha_func,s.alpha_ref);
        if(s.shade!=p.shade)glShadeModel(s.shade);
        if(s.logic!=p.logic)glLogicOp(s.logic);
        if(s.polygon[0]!=p.polygon[0])glPolygonMode(GL_FRONT,s.polygon[0]);
        if(s.polygon[1]!=p.polygon[1])glPolygonMode(GL_BACK,s.polygon[1]);
        if(s.offset_factor!=p.offset_factor||s.offset_units!=p.offset_units)glPolygonOffset(s.offset_factor,s.offset_units);
        if(s.line_width!=p.line_width)glLineWidth(s.line_width);
        if(s.point_size!=p.point_size)glPointSize(s.point_size);
        if(memcmp(s.mask,p.mask,sizeof(s.mask)))glColorMask(s.mask[0],s.mask[1],s.mask[2],s.mask[3]);
        if(s.src_rgb!=p.src_rgb||s.dst_rgb!=p.dst_rgb||s.src_alpha!=p.src_alpha||s.dst_alpha!=p.dst_alpha)
            pBlendFuncSeparate(s.src_rgb,s.dst_rgb,s.src_alpha,s.dst_alpha);
        if(s.eq_rgb!=p.eq_rgb||s.eq_alpha!=p.eq_alpha)pBlendEquationSeparate(s.eq_rgb,s.eq_alpha);
        if(memcmp(s.blend_color,p.blend_color,sizeof(s.blend_color)))pBlendColor(s.blend_color[0],s.blend_color[1],s.blend_color[2],s.blend_color[3]);
        if(memcmp(s.clear_color,p.clear_color,sizeof(s.clear_color)))glClearColor(s.clear_color[0],s.clear_color[1],s.clear_color[2],s.clear_color[3]);
        if(s.clear_depth!=p.clear_depth)glClearDepth(s.clear_depth);
        if(s.clear_stencil!=p.clear_stencil)glClearStencil(s.clear_stencil);
    }else if(raster_changed){
    cap(GL_DEPTH_TEST,s.depth);cap(GL_BLEND,s.blend);cap(GL_CULL_FACE,s.cull);cap(GL_ALPHA_TEST,s.alpha);
    cap(GL_SCISSOR_TEST,s.scissor_on);cap(GL_COLOR_LOGIC_OP,s.logic_on);cap(GL_POLYGON_OFFSET_FILL,s.offset_fill);
    cap(GL_FRAMEBUFFER_SRGB,s.srgb);
    glDisable(GL_POLYGON_OFFSET_LINE);glDisable(GL_POLYGON_OFFSET_POINT);
    glDepthFunc(s.depth_func);glDepthMask(s.depth_mask);glDepthRange(s.depth_range[0],s.depth_range[1]);
    glCullFace(s.cull_face);glFrontFace(s.front_face);glAlphaFunc(s.alpha_func,s.alpha_ref);glShadeModel(s.shade);glLogicOp(s.logic);
    glPolygonMode(GL_FRONT,s.polygon[0]);glPolygonMode(GL_BACK,s.polygon[1]);glPolygonOffset(s.offset_factor,s.offset_units);
    glLineWidth(s.line_width);glPointSize(s.point_size);glColorMask(s.mask[0],s.mask[1],s.mask[2],s.mask[3]);
    pBlendFuncSeparate(s.src_rgb,s.dst_rgb,s.src_alpha,s.dst_alpha);pBlendEquationSeparate(s.eq_rgb,s.eq_alpha);
    pBlendColor(s.blend_color[0],s.blend_color[1],s.blend_color[2],s.blend_color[3]);
    glClearColor(s.clear_color[0],s.clear_color[1],s.clear_color[2],s.clear_color[3]);glClearDepth(s.clear_depth);glClearStencil(s.clear_stencil);
    }
    // Texture parameters belong to the texture object, even when several units
    // sample it. Restore the four units in native order whenever one changes.
    if(!prior||!same_texture_units(s,*prior))for(int j=0;j<4;j++){const auto&t=s.texture[j];
        if(deck_renderer&&prior&&!t.id&&!prior->texture[j].id&&
           !memcmp(&t,&prior->texture[j],offsetof(TextureState,copy))){
            if(j==3)pActiveTexture(GL_TEXTURE3);
            continue;
        }
        pActiveTexture(GL_TEXTURE0+j);
        const TextureState* previous_unit=samplers&&prior?&prior->texture[j]:nullptr;
        if(!previous_unit||t.enabled!=previous_unit->enabled)cap(GL_TEXTURE_2D,t.enabled);
        auto replacement=replay_textures.find(t.id);
        GLuint texture=t.copy?t.copy->id:(replacement!=replay_textures.end()?replacement->second:(glIsTexture(t.id)?t.id:0));
        glBindTexture(GL_TEXTURE_2D,texture);
        if(!previous_unit||t.env!=previous_unit->env)glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,t.env);
        if(texture){
            bool changed=true;
            if(samplers){
                auto entry=samplers->try_emplace(texture,t.parameters);
                changed=entry.second||memcmp(&entry.first->second,&t.parameters,sizeof(t.parameters));
                if(changed)entry.first->second=t.parameters;
            }
            if(changed)apply_texture_parameters(t.parameters);
        }
        if(!previous_unit||memcmp(t.matrix,previous_unit->matrix,sizeof(t.matrix))){
            glMatrixMode(GL_TEXTURE);glLoadMatrixf(t.matrix);
        }}
    if(samplers&&prior&&s.program==prior->program)apply_uniforms(s.program,s.uniforms,&prior->uniforms);
    else if(!prior||!same_uniforms(s,*prior))apply_uniforms(s.program,s.uniforms);
}
struct Vertex {float p[4],c[4],uv[4][4],n[3];};
#include "stride_curve.h"
struct FaceDepthBias { float prior=NAN,current=NAN; };
struct Op {bool indexed_complete=false;GLbitfield clear=0;GLenum mode=0;GLuint target=0;State state;RasterExtra raster;std::vector<Vertex> vertices,card_before;std::vector<std::array<float,4>> prior_positions,prior_colors;std::vector<StrideKnot> actor_mid;std::vector<BYTE> motion_valid,color_valid,front_face;std::vector<FaceDepthBias> depth_bias;uint64_t key=0;int match=-1;};
struct Target {Surface seed;GLuint texture=0;int w=0,h=0;bool active=false,depth=false,stencil=false;GLenum format=GL_RGBA8;GLint min_filter=GL_LINEAR,mag_filter=GL_LINEAR,wrap_s=GL_CLAMP_TO_EDGE,wrap_t=GL_CLAMP_TO_EDGE;};
#include "native_tracks.h"
struct MatchInput;
struct SceneEdgeRepair {
    static constexpr std::array<float,8> phases={1.f,.0625f,.125f,.3125f,.5f,.6875f,.875f,.9375f};
    std::array<uint64_t,phases.size()> top{},bottom{};
    bool needed()const{
        for(unsigned i=1;i<phases.size();++i)if(top[i]||bottom[i])return true;
        return false;
    }
    // Once an intermediate pose loses native terrain, show the intact endpoint
    // for the rest of that pair. Returning to an earlier pose would rewind a pan.
    float world_phase(float alpha)const{
        for(size_t i=1;i<phases.size();++i){
            const float start=i==1?0.f:phases[i-1];
            if(i>1&&alpha<=start)break;
            if(top[i]||bottom[i])return 1.f;
        }
        return alpha;
    }
    std::pair<uint64_t,uint64_t> mask(float alpha)const{
        unsigned lower=1;
        while(lower+1<phases.size()&&alpha>phases[lower+1])++lower;
        const unsigned upper=lower+1<phases.size()?lower+1:0;
        return {top[lower]|top[upper],bottom[lower]|bottom[upper]};
    }
};
struct Frame {std::vector<BoneSample> bones;std::unordered_map<uint64_t,std::array<float,2>> stride_velocity;std::vector<Op> ops;std::unordered_map<GLuint,Target> targets;std::unordered_map<GLuint,GLuint> framebuffer_for_target;bool valid=true,started=false;unsigned vertex_count=0;int w=0,h=0,mode=-1,infirmary_room=-1,infirmary_top=-1;
    std::unordered_map<GLuint,GLuint> depth_texture_for_target;
    mutable std::unordered_map<GLuint,std::array<unsigned,3>> seed_clears;
    std::unordered_map<GLuint,GLbitfield> captured_seed_planes;
    std::shared_ptr<MatchInput> match_input;
    int layout_override=-1,menu_edge=0;
    enum class Opening { none, white_title, black_title, save_menu };
    Opening opening=Opening::none;
    std::array<int,4> compact_card_view{};
    int raster_rows=240;
    enum class Travel { none, scene, fade };
    Travel travel=Travel::none;
    int menu_top=28,menu_bottom=448,menu_half_width=282;
    int layout()const{return layout_override<0?mode:layout_override;}
    StrideFollow stride_follow;float stride_dt=1.f/30;
    bool reactive_sides=false,camera_cut=false,field_movie=false;
    bool world_camera_projection=false;
    SceneEdgeRepair border_repair;
    GLuint native_field_target=0;
    bool field_layout_only=false;};
static Frame building,previous,current;static Surface test_target,backup,reference_target,parity_samples;
#include "deck_draw_storage.h"
static DeckDrawStorage draw_storage;
static unsigned baked_passes=0,clock_presents=0,sleep_presents=0;
static uint64_t hash(uint64_t,const void*,size_t);
static std::unordered_map<GLuint,bool> recognized;
static bool native_texture_filter(GLuint program){
    if(!program)return false;
    auto found=recognized.find(program);if(found!=recognized.end())return found->second;
    auto attached=(PFNGLGETATTACHEDSHADERSPROC)wglGetProcAddress("glGetAttachedShaders");
    auto info=(PFNGLGETSHADERIVPROC)wglGetProcAddress("glGetShaderiv");
    auto source=(PFNGLGETSHADERSOURCEPROC)wglGetProcAddress("glGetShaderSource");
    bool filter=false;
    if(attached&&info&&source){GLuint shaders[8];GLsizei count=0;attached(program,8,&count,shaders);
        for(int i=0;i<count;i++){GLint type=0,size=0;info(shaders[i],GL_SHADER_TYPE,&type);if(type!=GL_FRAGMENT_SHADER)continue;
            info(shaders[i],GL_SHADER_SOURCE_LENGTH,&size);if(size<=0||size>65536)continue;
            std::vector<char> buffer(size);GLsizei used=0;source(shaders[i],size,&used,buffer.data());
            filter=hash(1469598103934665603ULL,buffer.data(),used)==0x9fdab56610f3e40bULL;
        }
    }
    recognized.emplace(program,filter);return filter;
}
static bool bake_texture_pass(GLuint attachment){
    auto target=building.targets.find(attachment);
    if(!attachment||(target!=building.targets.end()&&target->second.active))return false;
    GLint program=0;glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    if(!native_texture_filter(program))return false;
    GLint unit=0,active=0,source=0;GLint location=pGetUniformLocation(program,"tex");
    if(location<0)return false;
    pGetUniformiv(program,location,&unit);if(unit<0||unit>=4)return false;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);pActiveTexture(GL_TEXTURE0+unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&source);pActiveTexture(active);
    auto upstream=building.targets.find(source);
    if(upstream!=building.targets.end()&&upstream->second.active)return false;
    // The native pass is still executed. Consumers freeze its output on use.
    // Several different textures can be filtered by one scratch FBO in a frame.
    texture_cache.erase(attachment);baked_passes++;
    return true;
}
#ifdef GEO_AUTOTEST
static Surface previous_reference;
#endif
static std::unordered_map<GLuint,Surface> replay_targets;
// Sample the depth produced by this replay, not a frozen copy from an earlier
// foreground layer. FFVIII clears and reuses these textures within one frame.
struct ReplayDepth {GLuint texture=0,attachment=0;int w=0,h=0;bool stencil=false;};
static std::unordered_map<GLuint,ReplayDepth> replay_depth;
static void attach_replay_depth(GLuint key,Surface& surface,const Target& target,GLuint native_depth,bool resized){
    auto found=replay_depth.find(key);
    if(!native_depth){
        if(found!=replay_depth.end()){
            glDeleteTextures(1,&found->second.texture);replay_depth.erase(found);
            pBindFramebuffer(GL_FRAMEBUFFER,surface.fbo);
            pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,surface.depth);
            pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,target.stencil?surface.depth:0);
        }
        return;
    }
    auto& depth=replay_depth[key];
    if(!depth.texture)glGenTextures(1,&depth.texture);
    if(depth.w!=target.w||depth.h!=target.h||depth.stencil!=target.stencil){
        depth.attachment=0;
        glBindTexture(GL_TEXTURE_2D,depth.texture);
        real_tex_image(GL_TEXTURE_2D,0,target.stencil?GL_DEPTH24_STENCIL8:GL_DEPTH_COMPONENT24,target.w,target.h,0,
                       target.stencil?GL_DEPTH_STENCIL:GL_DEPTH_COMPONENT,target.stencil?GL_UNSIGNED_INT_24_8:GL_UNSIGNED_INT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        depth.w=target.w;depth.h=target.h;depth.stencil=target.stencil;
    }
    // A resize restores the surface's renderbuffer. Otherwise the private
    // depth texture stays attached across replays of the same scene.
    if(resized||depth.attachment!=surface.fbo){
        pBindFramebuffer(GL_FRAMEBUFFER,surface.fbo);
        pFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth.texture,0);
        if(target.stencil)pFramebufferTexture2D(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_TEXTURE_2D,depth.texture,0);
        demand(pCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"replayed depth texture incomplete");
        depth.attachment=surface.fbo;
    }
    replay_textures[native_depth]=depth.texture;
}
static GLuint capture_target=0;
static std::vector<Vertex> scratch;
static void fail_frame(const char*s){static char last[200]="";if(building.valid&&strcmp(last,s)){char line[256];snprintf(line,sizeof(line),"native fallback: %s\n",s);log(line);snprintf(last,sizeof(last),"%s",s);}building.valid=false;}
static int game_mode();
// Fields and world travel already advance at 30 Hz. Their original endpoint
// also keeps every NPC, animated tile and HUD layer on the same engine tick.
// A battle the engine draws four times per tick is composed from its captured draws, in 4:3 as
// well: only one of the four pictures the game makes carries its menus and numbers. Decided at
// each swap for the frame that follows, so a frame is captured whole or not at all.
static bool engine_battle_capture=false;
static bool native_rate_for_mode(int mode){
    return !display_settings.fps||(deck_renderer&&display_settings.fps==30&&mode!=3);
}
static constexpr int unknown_draw_mode=-2;
static thread_local int deck_draw_mode=unknown_draw_mode;
static bool deck_battle_capture(){
    if(!deck_fixed_rate())return false;
    if(deck_draw_mode==unknown_draw_mode)deck_draw_mode=game_mode();
    return deck_draw_mode==3;
}
static bool deck_pooled_capture(){
    if(!deck_fixed_rate())return false;
    if(deck_draw_mode==unknown_draw_mode)deck_draw_mode=game_mode();
    return deck_recovery_scene(deck_draw_mode);
}
static bool native_deck_frame(){
    if(!deck_renderer||display_settings.wide)return false;
    if(!display_settings.fps)return !engine_battle_capture;
    if(display_settings.fps!=30)return false;
    return !deck_battle_capture();
}
struct ReadableRegion { uintptr_t begin=0,end=0; };
struct CaptureRegions { ReadableRegion indices,arrays[7]; };
static thread_local CaptureRegions capture_regions;
static GLbitfield discarded_seed_planes(const Frame&,const Frame&,const Op&,const Target&);
static bool capture_start(Op* clear=nullptr) {
    if(inside)return false;
    if(!display_settings.fps&&!display_settings.wide&&!engine_battle_capture&&(deck_renderer||!display_settings.atlas))return false;
    const auto active_context=wglGetCurrentContext();if(!active_context)return false;
    if(!loaded&&!initialize_gl())return false;
    if(GetCurrentThreadId()!=thread||active_context!=context)return false;
    if(!building.valid)return false;
    if(!building.started){RECT r{};demand(GetClientRect(WindowFromDC(dc),&r),"no drawable");
        building.w=r.right;building.h=r.bottom;demand(r.right>0&&r.bottom>0&&r.right<=8192&&r.bottom<=8192,"drawable extent unsupported");
        if(deck_battle_capture()){capture_regions={};world_bindings::begin_frame();}
        if(engine_battle_capture)capture_regions={};
        else if(!deck_renderer){world_bindings::begin_frame();glew_state::intact();if(!parameters_persist()){++parameter_events.frame;parameter_cache.clear();}forget_bindings();forget_fixed_state();}
        building.started=true;}
    GLint fbo=0;
    if(deck_battle_capture()||!deck_renderer){
        fbo=world_bindings::draw_target();
        if(cache_check&&!deck_renderer&&world_bindings::tracked){
            GLint fresh=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fresh);++cache_check_stats.targets;
            if(fresh!=fbo){++cache_check_stats.target_mismatches;fbo=fresh;world_bindings::cached_target=fresh;}
        }
    }
    else glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    // FFVIII reattaches multiple particle textures to the same scratch FBO
    // during one attack. Each texture retains its own image when detached.
    GLint attachment=0;
    if(fbo)pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&attachment);
    demand(!fbo||attachment>0,"offscreen color missing");
    capture_target=(GLuint)attachment;
    if(bake_texture_pass(capture_target))return false;
    if(clear){
        clear->target=capture_target;
        clear->state=get_state(&clear->raster,(clear->clear&GL_STENCIL_BUFFER_BIT)!=0);
    }
    if(building.targets.size()>=32&&!building.targets.count(capture_target)){
        for(auto it=building.targets.begin();it!=building.targets.end();){
            if(!it->second.active){release(it->second.seed);it=building.targets.erase(it);}else ++it;
        }
        demand(building.targets.size()<48,"too many active render targets");
    }
    auto&target=building.targets[capture_target];
    if(!target.active){
        target.w=building.w;target.h=building.h;target.depth=true;target.stencil=stencil_bits>0;target.texture=0;target.format=GL_RGBA8;
        if(fbo){GLint type=0,name=attachment,level=0,depth_type=0;
            pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);
            pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&depth_type);
            demand(type==GL_TEXTURE&&name>0,"offscreen color is not a texture");
            pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,&level);demand(level==0,"offscreen mip target unsupported");
            GLint st=0;pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&st);
            target.texture=name;target.depth=depth_type!=GL_NONE;target.stencil=st!=GL_NONE;demand(!target.stencil||target.depth,"stencil target without depth unsupported");
            if(depth_type==GL_TEXTURE){
                GLint depth_name=0;
                pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&depth_name);
                demand(depth_name>0,"depth texture missing");
                building.depth_texture_for_target[capture_target]=GLuint(depth_name);
                texture_cache.erase(GLuint(depth_name));
            }
            if(target.depth)for(const auto&entry:building.framebuffer_for_target)
                demand(entry.second!=(GLuint)fbo||entry.first==capture_target,"reattached depth target unsupported");
            texture_cache.erase(name);
            GLint old_tex;glGetIntegerv(GL_TEXTURE_BINDING_2D,&old_tex);glBindTexture(GL_TEXTURE_2D,name);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&target.w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&target.h);
            GLint format;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);target.format=format;
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&target.min_filter);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&target.mag_filter);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&target.wrap_s);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&target.wrap_t);
            glBindTexture(GL_TEXTURE_2D,old_tex);
            demand(target.w>0&&target.h>0&&target.w<=8192&&target.h<=8192,"offscreen texture dimensions unsupported");
            demand(format==GL_RGBA8||format==GL_RGB8||format==GL_RGBA||format==GL_RGB||format==GL_SRGB8_ALPHA8,"offscreen color format unsupported");
            if(format==GL_RGBA)target.format=GL_RGBA8;if(format==GL_RGB)target.format=GL_RGB8;
        }
        building.framebuffer_for_target[capture_target]=(GLuint)fbo;
        GLbitfield bits=GL_COLOR_BUFFER_BIT|(target.depth?GL_DEPTH_BUFFER_BIT:0)|(target.stencil?GL_STENCIL_BUFFER_BIT:0);
#ifndef GEO_AUTOTEST
        // Diagnostic snapshot files serialize all attachments, including
        // the initial contents of planes the stock scene never reads.
        if(clear&&(!deck_renderer||display_settings.fps==60||deck_battle_capture())){
            const auto retained=bits&~discarded_seed_planes(building,current,*clear,target);
            if(retained!=bits)building.captured_seed_planes[capture_target]=retained;
            bits=retained;
        }
#endif
        if(bits){
            resize(target.seed,target.w,target.h,target.depth,false,target.format,target.stencil);
            blit(fbo,target.seed.fbo,target.w,target.h,target.w,target.h,bits);
        }
        target.active=true;
    }else demand(building.framebuffer_for_target.at(capture_target)==(GLuint)fbo,"texture used by multiple draw framebuffers");
    demand(building.ops.size()<MAX_OPS,"too many draw commands");return true;
}
// Attributes in an interleaved draw often share one committed region.
static bool readable(const void* pointer,size_t bytes,ReadableRegion* known=nullptr) {
    uintptr_t pos=reinterpret_cast<uintptr_t>(pointer);
    const uintptr_t end=pos+bytes;
    if(!pos||end<pos)return false;
    while(pos<end){
        if(known&&pos>=known->begin&&pos<known->end){
            pos=known->end;
            continue;
        }
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<const void*>(pos),&info,sizeof(info))||
           info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto begin=reinterpret_cast<uintptr_t>(info.BaseAddress);
        const auto next=begin+info.RegionSize;
        if(next<=pos)return false;
        if(known)*known={begin,next};
        pos=next;
    }
    return true;
}
struct Array {const BYTE*p=nullptr;GLint type=GL_FLOAT,size=4,stride=0;bool enabled=false;};
// Raw client array state as the driver reports it, before validation.
struct RawArray {const BYTE*p=nullptr;GLint size=4,type=GL_FLOAT,stride=0,binding=0;bool enabled=false;
    bool operator==(const RawArray& o)const{return p==o.p&&size==o.size&&type==o.type&&stride==o.stride&&binding==o.binding&&enabled==o.enabled;}};
static RawArray query_array(GLenum enable,GLenum pointer,GLenum size,GLenum type,GLenum stride,GLenum buffer,bool complete){
    RawArray a;a.enabled=glIsEnabled(enable);if(!a.enabled&&!complete)return a;
    glGetIntegerv(buffer,&a.binding);glGetPointerv(pointer,(void**)&a.p);
    if(size)glGetIntegerv(size,&a.size);else a.size=3;
    glGetIntegerv(type,&a.type);glGetIntegerv(stride,&a.stride);return a;
}
static Array checked_array(const RawArray& raw){
    Array a;a.enabled=raw.enabled;if(!a.enabled)return a;
    demand(!raw.binding,"VBO client arrays unsupported");
    a.p=raw.p;a.size=raw.size;a.type=raw.type;a.stride=raw.stride;
    demand(a.size>=1&&a.size<=4&&(a.type==GL_FLOAT||a.type==GL_UNSIGNED_BYTE),"client array format unsupported");
    if(!a.stride)a.stride=a.size*(a.type==GL_FLOAT?4:1);
    demand(a.stride>0&&a.stride<4096,"client array stride unsupported");return a;
}
static Array array(GLenum enable,GLenum pointer,GLenum size,GLenum type,GLenum stride,GLenum buffer) {
    return checked_array(query_array(enable,pointer,size,type,stride,buffer,false));
}
// Windows: the engine changes client arrays only through four imported
// calls. Observe them and keep the last complete query between the draws of
// one frame. Every swap and every presentation by the mod forgets it.
struct ArrayShadow {bool valid=false;RawArray pos,color,normal,uv[4];};
static ArrayShadow array_shadow;
static void forget_client_arrays(){array_shadow.valid=false;}
static bool array_shadow_enabled=false;
static RawArray query_texcoord_array(int unit,bool complete){
    pClientActiveTexture(GL_TEXTURE0+unit);
    return query_array(GL_TEXTURE_COORD_ARRAY,GL_TEXTURE_COORD_ARRAY_POINTER,GL_TEXTURE_COORD_ARRAY_SIZE,GL_TEXTURE_COORD_ARRAY_TYPE,GL_TEXTURE_COORD_ARRAY_STRIDE,GL_TEXTURE_COORD_ARRAY_BUFFER_BINDING,complete);
}
static ArrayShadow query_array_shadow(){
    ArrayShadow s;GLint client=GL_TEXTURE0;glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE,&client);
    s.pos=query_array(GL_VERTEX_ARRAY,GL_VERTEX_ARRAY_POINTER,GL_VERTEX_ARRAY_SIZE,GL_VERTEX_ARRAY_TYPE,GL_VERTEX_ARRAY_STRIDE,GL_VERTEX_ARRAY_BUFFER_BINDING,true);
    s.color=query_array(GL_COLOR_ARRAY,GL_COLOR_ARRAY_POINTER,GL_COLOR_ARRAY_SIZE,GL_COLOR_ARRAY_TYPE,GL_COLOR_ARRAY_STRIDE,GL_COLOR_ARRAY_BUFFER_BINDING,true);
    s.normal=query_array(GL_NORMAL_ARRAY,GL_NORMAL_ARRAY_POINTER,0,GL_NORMAL_ARRAY_TYPE,GL_NORMAL_ARRAY_STRIDE,GL_NORMAL_ARRAY_BUFFER_BINDING,true);
    for(int j=0;j<4;j++)s.uv[j]=query_texcoord_array(j,true);
    pClientActiveTexture(client);s.valid=true;return s;
}
static void (APIENTRY *real_vertex_pointer)(GLint,GLenum,GLsizei,const void*)=glVertexPointer;
static void (APIENTRY *real_color_pointer)(GLint,GLenum,GLsizei,const void*)=glColorPointer;
static void (APIENTRY *real_texcoord_pointer)(GLint,GLenum,GLsizei,const void*)=glTexCoordPointer;
static void (APIENTRY *real_enable_client_state)(GLenum)=glEnableClientState;
// The array buffer binding is checked once per draw instead of on every
// pointer call: a draw with a bound buffer reads the full state again.
static void shadow_pointer(RawArray& a,GLint size,GLenum type,GLsizei stride,const void* pointer){
    a.p=static_cast<const BYTE*>(pointer);a.size=size;a.type=GLint(type);a.stride=stride;a.binding=0;
}
static int shadow_client_unit(){
    const GLint client=tracked_client_texture();
    const int unit=client-GL_TEXTURE0;
    if(unit<0||unit>=4)array_shadow.valid=false;
    return unit;
}
static void APIENTRY vertex_pointer_hook(GLint size,GLenum type,GLsizei stride,const void* pointer){
    real_vertex_pointer(size,type,stride,pointer);
    if(array_shadow.valid)shadow_pointer(array_shadow.pos,size,type,stride,pointer);
}
static void APIENTRY color_pointer_hook(GLint size,GLenum type,GLsizei stride,const void* pointer){
    real_color_pointer(size,type,stride,pointer);
    if(array_shadow.valid)shadow_pointer(array_shadow.color,size,type,stride,pointer);
}
static void APIENTRY texcoord_pointer_hook(GLint size,GLenum type,GLsizei stride,const void* pointer){
    real_texcoord_pointer(size,type,stride,pointer);
    if(!array_shadow.valid)return;
    const int unit=shadow_client_unit();
    if(array_shadow.valid)shadow_pointer(array_shadow.uv[unit],size,type,stride,pointer);
}
static void APIENTRY enable_client_state_hook(GLenum cap){
    real_enable_client_state(cap);
    if(!array_shadow.valid)return;
    if(cap==GL_VERTEX_ARRAY)array_shadow.pos.enabled=true;
    else if(cap==GL_COLOR_ARRAY)array_shadow.color.enabled=true;
    else if(cap==GL_NORMAL_ARRAY)array_shadow.normal.enabled=true;
    else if(cap==GL_TEXTURE_COORD_ARRAY){const int unit=shadow_client_unit();if(array_shadow.valid)array_shadow.uv[unit].enabled=true;}
}
// Which components of the vertex are not a number, one bit each. They read as zero.
static unsigned read_array(const Array&a,unsigned index,float*out,bool color) {
    const BYTE*p=a.p+size_t(index)*a.stride;unsigned bad=0;
    for(int j=0;j<a.size;j++){if(a.type==GL_FLOAT)memcpy(out+j,p+j*4,4);else out[j]=color?p[j]/255.f:float(p[j]);
        if(!std::isfinite(out[j])){out[j]=0;bad|=1u<<j;}}
    return bad;
}
// A piece with a corner that is not a number is not drawn by the graphics card. Leave out that
// piece and no more: giving up the whole frame showed the change to a battle in 4:3 on a Steam Deck.
template<class Vertices>
static void drop_piece(Vertices& vertices,int count,int bad,GLenum mode){
    const int corners=mode==GL_TRIANGLES?3:mode==GL_QUADS?4:mode==GL_LINES?2:mode==GL_POINTS?1:0;
    if(corners>1){
        const int first=bad-bad%corners;
        for(int i=first;i<first+corners&&i<count;++i){auto& p=vertices[i].p;p[0]=p[1]=p[2]=0;p[3]=1;}
    }else if(!corners&&bad>0)memcpy(vertices[bad].p,vertices[bad-1].p,sizeof(vertices[bad].p));
}
static void report_nonfinite(const char* what,GLenum mode,int count){
    static unsigned told=0;if(told>=8)return;++told;
    char line[160];snprintf(line,sizeof(line),"vertex data: a %s is not a number (primitive %x, %d vertices, game mode %d)\n",what,mode,count,game_mode());log(line);
}
#ifdef GEO_QA_FULL
// Test builds only: spoils some vertices of the change to a battle. 2 also gives up the frame, as before.
static int nonfinite_test(){
    static const int kind=[]{int k=0;if(FILE* f=fopen("FF8_geometry_nonfinite_test.enabled","rb")){k=1;if(fscanf(f,"%d",&k)!=1)k=1;fclose(f);}return k;}();
    return kind&&game_mode()==3003?kind:0;
}
#endif
static uint64_t hash(uint64_t h,const void*p,size_t n){auto b=(const BYTE*)p;while(n--){h^=*b++;h*=1099511628211ULL;}return h;}
template<class Index,class Visitor>
static void visit_draw_indices(const BYTE* indices,GLsizei count,Visitor visit){
    for(GLsizei i=0;i<count;i++){
        Index index;memcpy(&index,indices+i*sizeof(Index),sizeof(Index));
        visit(i,unsigned(index));
    }
}
template<class Visitor>static void visit_draw_indices(GLenum type,const void* data,GLsizei count,Visitor visit){
    const auto* indices=static_cast<const BYTE*>(data);
    if(type==GL_UNSIGNED_SHORT)visit_draw_indices<GLushort>(indices,count,visit);
    else if(type==GL_UNSIGNED_INT)visit_draw_indices<GLuint>(indices,count,visit);
    else visit_draw_indices<GLubyte>(indices,count,visit);
}
static void read_draw_vertices(Op& op,unsigned inputs,GLsizei count,GLenum type,const void*indices,CaptureRegions* regions=nullptr){
    GLint element=0;
    if(array_shadow_enabled)element=tracked_element_buffer();else glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&element);
    demand(!element,"index VBO unsupported");size_t bytes=type==GL_UNSIGNED_SHORT?2:type==GL_UNSIGNED_INT?4:type==GL_UNSIGNED_BYTE?1:0;
    demand(bytes&&readable(indices,size_t(count)*bytes,regions?&regions->indices:nullptr),"index memory invalid");
    unsigned maxid=0;
    visit_draw_indices(type,indices,count,[&](int,unsigned id){maxid=std::max(maxid,id);});
    demand(maxid<1000000,"index range too large");
    op.vertices.resize(count);
    Array pos,color,normal,uv[4];
    if(array_shadow_enabled&&array_shadow.valid){
        if(tracked_array_buffer())array_shadow.valid=false;
    }
    if(array_shadow_enabled){
        static unsigned array_reads=0;
        if(!array_shadow.valid)array_shadow=query_array_shadow();
        else if(cache_check||(++array_reads&cache_sample_mask)==0){
            const auto fresh=query_array_shadow();if(cache_check)++cache_check_stats.arrays;
            bool same=fresh.pos==array_shadow.pos&&fresh.color==array_shadow.color&&fresh.normal==array_shadow.normal;
            for(int j=0;j<4;j++)same=same&&fresh.uv[j]==array_shadow.uv[j];
            if(!same&&!cache_check){
                array_shadow_enabled=false;array_shadow.valid=false;
                log("client array cache mismatch; reading arrays on every draw for this session\n");
            }
            if(!same&&cache_check)++cache_check_stats.array_mismatches;
            array_shadow=fresh;
        }
        pos=checked_array(array_shadow.pos);
        if(inputs&4)color=checked_array(array_shadow.color);
        if(inputs&2)normal=checked_array(array_shadow.normal);
        for(int j=0;j<4;j++)if(inputs&(8u<<j))uv[j]=checked_array(array_shadow.uv[j]);
    }else{
        struct RestoreClient {GLint client;RestoreClient(){glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE,&client);}~RestoreClient(){pClientActiveTexture(client);}} restore_client;
        pos=array(GL_VERTEX_ARRAY,GL_VERTEX_ARRAY_POINTER,GL_VERTEX_ARRAY_SIZE,GL_VERTEX_ARRAY_TYPE,GL_VERTEX_ARRAY_STRIDE,GL_VERTEX_ARRAY_BUFFER_BINDING);
        if(inputs&4)color=array(GL_COLOR_ARRAY,GL_COLOR_ARRAY_POINTER,GL_COLOR_ARRAY_SIZE,GL_COLOR_ARRAY_TYPE,GL_COLOR_ARRAY_STRIDE,GL_COLOR_ARRAY_BUFFER_BINDING);
        if(inputs&2)normal=array(GL_NORMAL_ARRAY,GL_NORMAL_ARRAY_POINTER,0,GL_NORMAL_ARRAY_TYPE,GL_NORMAL_ARRAY_STRIDE,GL_NORMAL_ARRAY_BUFFER_BINDING);
        for(int j=0;j<4;j++)if(inputs&(8u<<j))uv[j]=checked_array(query_texcoord_array(j,false));
    }
    demand(pos.enabled,"vertex array disabled");
    ReadableRegion local;
    auto validate=[&](const Array&a,int attribute){if(a.enabled)demand(readable(a.p,size_t(maxid)*a.stride+a.size*(a.type==GL_FLOAT?4:1),regions?&regions->arrays[attribute]:&local),"vertex memory invalid");};
    validate(pos,0);validate(color,1);validate(normal,2);for(int j=0;j<4;++j)validate(uv[j],3+j);
    float constant_color[4]={1,1,1,1},constant_normal[3]={0,0,1};
    if((inputs&4)&&!color.enabled)glGetFloatv(GL_CURRENT_COLOR,constant_color);
    if((inputs&2)&&!normal.enabled)glGetFloatv(GL_CURRENT_NORMAL,constant_normal);
    GLfloat constant_uv[4][4]={};
    GLint active=-1;
    for(int j=0;j<4;j++){
        constant_uv[j][3]=1;
        if(!(inputs&(8u<<j))||uv[j].enabled)continue;
        if(active<0)glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        pActiveTexture(GL_TEXTURE0+j);
        glGetFloatv(GL_CURRENT_TEXTURE_COORDS,constant_uv[j]);
    }
    if(active>=0)pActiveTexture(active);
    static std::vector<int> spoiled;spoiled.clear();const char* other=nullptr;
#ifdef GEO_QA_FULL
    const int spoil=nonfinite_test();
#endif
    visit_draw_indices(type,indices,count,[&](int i,unsigned id){
        auto&v=op.vertices[i];v.p[1]=v.p[2]=0;v.p[3]=1;unsigned bad=read_array(pos,id,v.p,false);
        // Only the fourth value: a program that places the vertex by the other three still draws it.
        if(bad==8){v.p[3]=1;other="position's fourth value";bad=0;}
#ifdef GEO_QA_FULL
        if(spoil&&i%97==5){demand(spoil!=2,"nonfinite vertex data");bad=1;v.p[0]=0;}
#endif
        if(bad)spoiled.push_back(i);
        memcpy(v.c,constant_color,sizeof(v.c));if(color.enabled){v.c[3]=1;if(read_array(color,id,v.c,true))other="colour";}
        memcpy(v.n,constant_normal,sizeof(v.n));if(normal.enabled&&read_array(normal,id,v.n,false))other="normal";
        for(int j=0;j<4;j++){memcpy(v.uv[j],constant_uv[j],sizeof(v.uv[j]));if(uv[j].enabled&&read_array(uv[j],id,v.uv[j],false))other="texture coordinate";}
    });
    for(const int i:spoiled)drop_piece(op.vertices,count,i,op.mode);
    if(!spoiled.empty())report_nonfinite("position",op.mode,count);
    if(other)report_nonfinite(other,op.mode,count);
}
static void recognize_native_field_target(const Op&);
static bool field_draw_is_native(GLuint target){
    if(!target||target!=building.native_field_target||building.vertex_count<144)return false;
    building.field_layout_only=true;
    // Preserve the order of target changes, including a scene that ends
    // offscreen. The stock draw itself still renders the complete geometry.
    if(building.ops.back().target!=target)building.ops.emplace_back().target=target;
    return true;
}
// Where the CPU time of a captured draw goes, reported with the statistics.
static struct CaptureSplit {double target=0,state=0,vertices=0,textures=0;unsigned draws=0;} capture_split;
// Diagnostic: driver queries made by the mod itself. With the slow-query
// marker each one also waits, to emulate a driver that serializes queries.
static bool slow_query_test=false,in_capture_draw=false;
// Diagnostic: the game leaves a GL_INVALID_ENUM pending at every draw, as a
// player's driver did in a reported black screen.
static bool foreign_error_test=false;
// Some drivers report errors from the game's own calls (one player's driver
// left GL_INVALID_ENUM pending at every frame). The game never reads them,
// so clear them before the mod's own checks instead of rejecting the frame.
// Report the first few, with where they were found.
static unsigned foreign_errors=0;
static void clear_foreign_errors(const char* where){
    for(int i=0;i<16;++i){
        const GLenum error=glGetError();
        if(error==GL_NO_ERROR)return;
        if(++foreign_errors<=4){
            char line[160];
            snprintf(line,sizeof(line),"GL error 0x%x left by the game or driver before %s; cleared\n",error,where);
            log(line);
        }
    }
}
static double slow_query_seconds=.00002;
static unsigned capture_queries=0,other_queries=0;
static std::unordered_map<unsigned,unsigned> outside_query_names;
static void diagnostic_query(unsigned name=0){
    ++(in_capture_draw?capture_queries:other_queries);
    ++outside_query_names[in_capture_draw?(name|0x80000000u):name];
    if(slow_query_test){const double began=now();while(now()-began<slow_query_seconds){}}
}
static void (APIENTRY *real_get_integerv)(GLenum,GLint*)=glGetIntegerv;
static void (APIENTRY *real_get_floatv)(GLenum,GLfloat*)=glGetFloatv;
static void (APIENTRY *real_get_booleanv)(GLenum,GLboolean*)=glGetBooleanv;
static GLboolean (APIENTRY *real_is_enabled)(GLenum)=glIsEnabled;
static void (APIENTRY *real_get_pointerv)(GLenum,void**)=glGetPointerv;
static void (APIENTRY *real_get_tex_parameteriv)(GLenum,GLenum,GLint*)=glGetTexParameteriv;
static void APIENTRY diagnostic_get_integerv(GLenum a,GLint* b){diagnostic_query(a);real_get_integerv(a,b);}
static void APIENTRY diagnostic_get_floatv(GLenum a,GLfloat* b){diagnostic_query(a);real_get_floatv(a,b);}
static void APIENTRY diagnostic_get_booleanv(GLenum a,GLboolean* b){diagnostic_query(a);real_get_booleanv(a,b);}
static GLboolean APIENTRY diagnostic_is_enabled(GLenum a){diagnostic_query(0x10000u|a);return real_is_enabled(a);}
static void APIENTRY diagnostic_get_pointerv(GLenum a,void** b){diagnostic_query(0x20000u|a);real_get_pointerv(a,b);}
static void APIENTRY diagnostic_get_tex_parameteriv(GLenum a,GLenum b,GLint* c){diagnostic_query(0x40000u|b);real_get_tex_parameteriv(a,b,c);}
static void record_draw(GLenum mode,GLsizei count,GLenum type,const void*indices) {
    const double split_start=now();
    struct InCapture{InCapture(){in_capture_draw=true;}~InCapture(){in_capture_draw=false;}} in_capture;
    if(!capture_start())return;
    double split_mark=now();capture_split.target+=split_mark-split_start;++capture_split.draws;
    auto split=[&](double& slot){const double t=now();slot+=t-split_mark;split_mark=t;};
    if(deck_renderer&&field_draw_is_native(capture_target))return;
    demand(count>0&&unsigned(count)<=MAX_VERTICES&&building.vertex_count+count<=MAX_VERTICES,"vertex budget exceeded");
    demand(mode==GL_TRIANGLES||mode==GL_TRIANGLE_STRIP||mode==GL_TRIANGLE_FAN||mode==GL_LINES||mode==GL_POINTS||mode==GL_QUADS,"primitive mode unsupported");
    const bool battle=deck_battle_capture();
    const bool pooled=deck_pooled_capture();
    const bool compact_draw=deck_renderer&&mode==GL_TRIANGLES&&
        (pooled||(display_settings.wide&&current.mode==2&&capture_target));
    unsigned inputs=127;Op op;op.mode=mode;op.target=capture_target;op.state=get_state(&op.raster,false,&inputs,compact_draw);
    split(capture_split.state);
    if(pooled)draw_storage.take(op,count);
    // An effect can come as more than a thousand draws in one frame: the memory each one reads is
    // asked about once per frame, not once per draw.
    read_draw_vertices(op,inputs,count,type,indices,battle||engine_battle_capture?&capture_regions:nullptr);
    split(capture_split.vertices);
    bool used_texture[4]={};
    for(int j=0;j<4;j++)used_texture[j]=!op.state.program&&op.state.texture[j].enabled;
    for(auto&u:op.state.uniforms)if(u.type==GL_SAMPLER_2D)used_texture[u.i[0]]=true;
    for(int j=0;j<4;j++)if(used_texture[j]&&op.state.texture[j].id){
        auto&t=op.state.texture[j];bool render_target=false;
        for(const auto&entry:building.targets)render_target|=entry.second.active&&entry.second.texture==(GLuint)t.id;
        for(const auto&entry:building.depth_texture_for_target)render_target|=entry.second==(GLuint)t.id;
        if(!render_target)t.copy=freeze_texture(t.id);
    }
    split(capture_split.textures);
#ifdef GEO_AUTOTEST
    // Full draw signatures are only consumed by diagnostic frame dumps.
    uint64_t key=hash(1469598103934665603ULL,&mode,sizeof(mode));
    key=hash(key,&count,sizeof(count));key=hash(key,&op.target,sizeof(op.target));key=hash(key,&op.state.program,sizeof(GLint));
    for(int j=0;j<4;j++)if(used_texture[j])key=hash(key,&op.state.texture[j].id,sizeof(GLint));
    for(const auto& v:op.vertices)for(int j=0;j<4;j++)if(used_texture[j])key=hash(key,v.uv[j],sizeof(v.uv[j]));
    op.key=key;
#endif
    building.vertex_count+=count;building.ops.push_back(std::move(op));
    if(deck_renderer&&!building.native_field_target)recognize_native_field_target(building.ops.back());
}
static int present_reason=0,previous_stage=0,gap_from=0,gap_to=0;
static double last_stage_time=0,maximum_gap=0;
static void qa_stage(int reason){
    if(!diagnostic_trace||GetCurrentThreadId()!=thread)return;
    double t=now(),gap=t-last_stage_time;
    if(last_stage_time&&gap>maximum_gap){maximum_gap=gap;gap_from=previous_stage;gap_to=reason;}
    previous_stage=reason;last_stage_time=t;
}
static void service_at(int,double earliest=next_output);
static bool present_during_wait(bool force_previous=false);
static void present_before_next_composed_frame(double start);
static void pump_due(double earliest=next_output);
static double world_capture_time=0;
static bool draw_native_atlas(GLenum,GLsizei,GLenum,const void*);
static bool native_atlas_possible();
static bool direct_world_frame();
static void direct_world_draw(GLenum,GLsizei,GLenum,const void*);
static void APIENTRY draw_hook(GLenum mode,GLsizei count,GLenum type,const void*indices){
    // A page the game samples itself, with no filter pass in between (the globe of the world map): its sharp copy for this draw.
    // Not for the full-screen map of the world map while the mod's own painting of it is on: that draw samples
    // the same page as the globe, and the painting is put in the place of the game's page, told by its size.
    texture_dump::DirectPage direct_page(mode==GL_TRIANGLES&&count==6&&enabled&&display_settings.atlas&&current.mode==2&&native_atlas_possible());
    texture_dump::bg::CanvasScale canvas_scale;
    if(native_deck_frame()){
        if(enabled&&display_settings.atlas&&draw_native_atlas(mode,count,type,indices))return;
        {texture_dump::FilterPass filter_pass;if(!filter_pass.skip){real_draw(mode,count,type,indices);filter_pass.finish([&]{real_draw(mode,count,type,indices);});}}return;
    }
    if(deck_renderer&&direct_world_frame()){texture_dump::FilterPass filter_pass;if(!filter_pass.skip){direct_world_draw(mode,count,type,indices);filter_pass.finish([&]{real_draw(mode,count,type,indices);});}return;}
    double began=loaded?now():0;
    if(foreign_error_test&&loaded&&!inside)glEnable(0x7fff);
    try{if(count>0)record_draw(mode,count,type,indices);}catch(const std::exception&e){fail_frame(e.what());}
    if(began&&!inside){
        // Diagnostic marker: reproduce a driver where every captured draw
        // costs about half a millisecond, as reported on a GTX 1060.
        if(slow_capture_test&&building.started)while(now()-began<.0005){}
        const double elapsed=now()-began;
        capture_seconds+=elapsed;capture_count++;
        if(deck_renderer&&current.mode==2&&display_settings.wide&&native_rate_for_mode(2))world_capture_time+=elapsed;
    }
    {texture_dump::FilterPass filter_pass;if(!filter_pass.skip){real_draw(mode,count,type,indices);filter_pass.finish([&]{real_draw(mode,count,type,indices);});}}
    service_at(1);
}
static void APIENTRY clear_hook(GLbitfield mask){
    texture_dump::bg::CanvasScale canvas_scale;
    if(native_deck_frame()||(deck_renderer&&direct_world_frame())){real_clear(mask);return;}
    try{Op op;op.clear=mask;if(capture_start(&op))building.ops.push_back(std::move(op));}
    catch(const std::exception&e){fail_frame(e.what());}real_clear(mask);service_at(2);
}

struct Guard {
    GLint r,d,program,active,client,matrix;float model[16],projection[16],texture[4][16];
    std::unordered_map<GLuint,std::vector<Uniform>> values;
    std::unordered_map<GLuint,TextureParameters> texture_values;
    std::unordered_map<GLuint,unsigned> vertex_inputs;
    Guard(const Frame&f,bool inspect_inputs=false){
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&r);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&d);glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE,&client);glGetIntegerv(GL_MATRIX_MODE,&matrix);
        glGetFloatv(GL_MODELVIEW_MATRIX,model);glGetFloatv(GL_PROJECTION_MATRIX,projection);
        for(const auto&op:f.ops)if(op.state.program&&!values.count(op.state.program)){
            unsigned inputs=127;
            values.emplace(op.state.program,uniforms(op.state.program,inspect_inputs?&inputs:nullptr,
                deck_fixed_rate()&&f.mode==3&&inspect_inputs));
            if(inspect_inputs)vertex_inputs.emplace(op.state.program,inputs);
        }
        for(int j=0;j<4;j++){pActiveTexture(GL_TEXTURE0+j);glGetFloatv(GL_TEXTURE_MATRIX,texture[j]);}pActiveTexture(active);
        glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);inside=true;
        // A frozen texture redirects every sampler mutation to our own copy.
        for(const auto&op:f.ops)for(const auto&t:op.state.texture)if(t.id&&!t.copy&&!texture_values.count(t.id)&&glIsTexture(t.id)){
            glBindTexture(GL_TEXTURE_2D,t.id);texture_values.emplace(t.id,bound_texture_parameters(GLuint(t.id)));}
    }
    ~Guard(){
        for(const auto&entry:texture_values){glBindTexture(GL_TEXTURE_2D,entry.first);apply_texture_parameters(entry.second);}
        for(auto&v:values)apply_uniforms(v.first,v.second);pUseProgram(program);
        glMatrixMode(GL_MODELVIEW);glLoadMatrixf(model);glMatrixMode(GL_PROJECTION);glLoadMatrixf(projection);
        for(int j=0;j<4;j++){pActiveTexture(GL_TEXTURE0+j);glMatrixMode(GL_TEXTURE);glLoadMatrixf(texture[j]);}
        pBindFramebuffer(GL_READ_FRAMEBUFFER,r);pBindFramebuffer(GL_DRAW_FRAMEBUFFER,d);
        glPopClientAttrib();glPopAttrib();pActiveTexture(active);pClientActiveTexture(client);glMatrixMode(matrix);inside=false;
    }
    void protect(const State&s){
        if(s.program&&!values.count(s.program))values.emplace(s.program,uniforms(s.program));
        for(const auto&t:s.texture)if(t.id&&!t.copy&&!texture_values.count(t.id)&&glIsTexture(t.id)){
            glBindTexture(GL_TEXTURE_2D,t.id);texture_values.emplace(t.id,bound_texture_parameters(GLuint(t.id)));}
    }
};
static void transform(const float*m,const float*p,double*out){for(int r=0;r<4;r++){out[r]=0;for(int c=0;c<4;c++)out[r]+=double(m[c*4+r])*p[c];}}
static bool invert_matrix(const float*m,float*out){
    double a[4][8]{};for(int r=0;r<4;r++)for(int c=0;c<4;c++){a[r][c]=m[c*4+r];a[r][c+4]=r==c;}
    for(int c=0;c<4;c++){int pivot=c;for(int r=c+1;r<4;r++)if(fabs(a[r][c])>fabs(a[pivot][c]))pivot=r;
        if(fabs(a[pivot][c])<1e-12)return false;for(int j=0;j<8;j++)std::swap(a[c][j],a[pivot][j]);
        double d=a[c][c];for(int j=0;j<8;j++)a[c][j]/=d;
        for(int r=0;r<4;r++)if(r!=c){d=a[r][c];for(int j=0;j<8;j++)a[r][j]-=d*a[c][j];}}
    for(int r=0;r<4;r++)for(int c=0;c<4;c++)out[c*4+r]=(float)a[r][c+4];return true;
}
#include "wide_view.h"
#include "triangle_motion.h"
#include "menu_motion.h"
#ifdef GEO_NATIVE_CAPTURE
#include "native_capture.h"
#endif
#include "world_map_detail.h"
#include "deck_world_pass.h"
static void initialize_deck_bindings(){
    world_bindings::install();
    world_state::install_buffers();
    deck_programs::install();
}
// GLEW fills its entries after the first hooked call on Windows. Retry on
// each swap until both observers hold their verified entries.
static unsigned observer_attempts=0;
static void initialize_capture_observers(){
    if(capture_cache_off||!engine)return;
    world_bindings::assign_on_bind=true;
    // A new context can make GLEW rewrite its entries over the observers.
    if(world_bindings::installed&&!world_bindings::slot_is(engine_layout->framebuffer_bind,world_bindings::bind))
        world_bindings::installed=false;
    deck_programs::available();
    glew_state::intact();
    const bool before=world_bindings::installed&&deck_programs::installed&&glew_state::installed;
    if(!world_bindings::installed)world_bindings::install();
    if(!deck_programs::installed)deck_programs::install();
    if(!glew_state::installed&&!glew_state_disabled&&world_bindings::installed){
        glew_state::blend_equation_changed=[](GLenum rgb,GLenum alpha){if(fixed_cache_valid){fixed_cache.eq_rgb=GLint(rgb);fixed_cache.eq_alpha=GLint(alpha);}};
        glew_state::blend_func_changed=[](GLenum a,GLenum b,GLenum c,GLenum d){
            if(fixed_cache_valid){fixed_cache.src_rgb=GLint(a);fixed_cache.dst_rgb=GLint(b);fixed_cache.src_alpha=GLint(c);fixed_cache.dst_alpha=GLint(d);}};
        glew_state::blend_color_changed=[]{++fixed_forgets[5];fixed_cache_valid=false;};
        glew_state::vertex_array_changed=[]{array_shadow.valid=false;};
        glew_state::texture_names_changed=[](GLsizei count,const GLuint* ids){forget_texture_names(count,ids);};
        glew_state::stencil_changed=[]{stencil_cache.known=false;};
        glew_state::texture_binding_changed=[]{forget_bindings();};
        glew_state::install();
    }
    const bool ready=world_bindings::installed&&deck_programs::installed&&glew_state::installed;
    ++observer_attempts;
    if(ready==before&&(ready||observer_attempts!=600))return;
    char observed[320];
    snprintf(observed,sizeof(observed),"capture state observers | framebuffer binds %d | shader layouts %d | GLEW state %d (%u entries%s%s) | attempt %u\n",
        int(world_bindings::installed),int(deck_programs::installed),int(glew_state::installed),unsigned(glew_state::patches.size()),
        glew_state::failure[0]?", ":"",glew_state::failure,observer_attempts);
    log(observed);
}
#include "infirmary/presentation.h"
static int current_field_id(){return infirmary::field_id();}
static bool current_scene_is_field(){return current.mode==1;}
#include "field_blur.h"
static void recognize_native_field_target(const Op& op){
#ifndef GEO_AUTOTEST
    // A moving camera, NPCs and masks share the native field target. After
    // confirming an actual gameplay tile on this tick, an already established
    // native field needs only its completed image and final layout metadata.
    if(!deck_renderer||display_settings.fps!=30||!enabled||!display_settings.wide||!field_blur::preferred||
       current.mode!=1||current.layout()!=1||current.menu_edge||!current.reactive_sides||
       !scenery_draw(op))return;
    const auto& s=op.state;
    if(s.viewport[2]<=0||s.viewport[3]<=0||std::abs(3*s.viewport[2]-4*s.viewport[3])>4||
       !field_blur::tile(op,s.viewport[2],s.viewport[3]))return;
    const auto found=building.targets.find(op.target);
    if(found==building.targets.end()||found->second.w!=s.viewport[2]||found->second.h!=s.viewport[3])return;
    if(deck_draw_mode==unknown_draw_mode)deck_draw_mode=game_mode();
    if(deck_draw_mode==1)building.native_field_target=op.target;
#endif
}
#include "stride_trace.h"
#include "replay_seed.h"
#include "field_prefix.h"
static FieldPrefixCache field_prefix;
#include "vertex_stream_policy.h"
static VertexStreamPolicy vertex_policy;
static GLuint vertex_stream=0;
struct EncounterReplay {
    GLuint feedback;
    const Surface* start;
    int lines;
};
static int battle_phase_seen=0;
static std::vector<std::string> ring_notes;static std::string ring_world_note;
static std::vector<Op> battle_layer_ahead,battle_layer_behind;static size_t battle_layer_first=0,battle_layer_last=0;
// A battle tick the engine presents without drawing a scene (the black second while a battle
// loads): the same picture is shown again on the display's other three frames.
static Surface idle_copy;static HDC idle_dc=nullptr;static bool idle_frame=false,idle_valid=false;static unsigned idle_repeats=0;
static bool repeat_idle_frame(){
    if(!idle_valid||!idle_dc||!idle_copy.fbo)return false;
    blit(idle_copy.fbo,0,idle_copy.w,idle_copy.h,idle_copy.w,idle_copy.h,GL_COLOR_BUFFER_BIT);
    const BOOL shown=real_swap(idle_dc);
    if(shown&&display_settings.fps_counter)fps_counter::presented(now());
    ++idle_repeats;
    return shown!=FALSE;
}
// Corners of spell-effect pieces to be placed between two ticks (battle_fx, further down), applied
// once the frame has been checked against the game's own picture.
namespace battle_fx {
struct Corner {float p[4],c[4];};
struct Move {uint32_t op,vertex;Corner to;};
static std::vector<Move> moves;
static void apply(std::vector<Op>& ops){
    for(const Move& m:moves){
        if(m.op>=ops.size()||m.vertex>=ops[m.op].vertices.size())continue;
        Vertex& v=ops[m.op].vertices[m.vertex];memcpy(v.p,m.to.p,16);memcpy(v.c,m.to.c,16);
    }
    moves.clear();
}
}
static void add_battle_layer(){
    auto& ops=current.ops;
    battle_fx::apply(ops);
    // The console's rasterizer refused any face wider than 1023 or taller
    // than 511 of its pixels, and the game leans on that: ground faces that
    // pass behind the eye come out thousands of pixels across. The canvas
    // here is twice the console's.
    if(battle_phase_seen){
        static unsigned dropped=0,frames=0;
        for(auto& op:ops){
            if(op.clear||!op.target||op.mode!=GL_TRIANGLES||op.vertices.size()<3||std::abs(op.state.projection[0]-2.f/640)>.00001f)continue;
            if(WideView::hud_vertex(op.vertices[0]))continue;
            for(size_t t=0;t+2<op.vertices.size();t+=3){
                Vertex* v=&op.vertices[t];
                const float wide=std::max({v[0].p[0],v[1].p[0],v[2].p[0]})-std::min({v[0].p[0],v[1].p[0],v[2].p[0]});
                const float tall=std::max({v[0].p[1],v[1].p[1],v[2].p[1]})-std::min({v[0].p[1],v[1].p[1],v[2].p[1]});
                if(wide<=2046&&tall<=1022)continue;
                ++dropped;v[1]=v[0];v[2]=v[0];
            }
        }
        if(++frames%600==0)dropped=0;
    }
    // battle_layer_first: where the engine's pass draws its first solid piece; battle_layer_last: where it ends.
    if(battle_layer_last<=ops.size()&&battle_layer_first<=battle_layer_last){
        if(!battle_layer_behind.empty())ops.insert(ops.begin()+battle_layer_last,battle_layer_behind.begin(),battle_layer_behind.end());
        if(!battle_layer_ahead.empty())ops.insert(ops.begin()+battle_layer_first,battle_layer_ahead.begin(),battle_layer_ahead.end());
    }
    battle_layer_ahead.clear();battle_layer_behind.clear();
}
static float replay(GLuint target,float alpha,bool widescreen=false,bool motion=false,
                    const EncounterReplay* encounter=nullptr){
    if(current.camera_cut)alpha=1;
    if(alpha<1&&widescreen&&display_settings.wide&&current.layout()==2&&current.mode==2)
        alpha=current.border_repair.world_phase(alpha);
    WideView view(current,widescreen);
    if(view.full_map)alpha=1; // Keep every map label and the pointer on the same native tick.
    if(!display_settings.wide){view.outer_width=0;view.horizontal=1;}
    double began=now();
    // A linked program consumes the same attributes at every interpolation
    // phase. Reflect the inputs once per replay, including on intermediate poses.
    const bool gameplay=current.layout()==current.mode&&current.mode>=1&&current.mode<=3;
    const bool deck_gameplay=deck_renderer&&gameplay&&
        (deck_recovery_scene(current.mode)||(current.mode==2&&alpha==1));
    Guard guard(current,deck_gameplay);
    if(alpha<1)for(const auto&draw:outgoing_draws)guard.protect(draw.op.state);
    const ReplaySeedPlan seed_plan(alpha);
    field_prefix.prepare(current,alpha,widescreen&&display_settings.wide);
    bool restore_prefix=field_prefix.ready;
    replay_textures.clear();
    for(auto it=replay_depth.begin();it!=replay_depth.end();){
        if(!current.depth_texture_for_target.count(it->first)){
            auto target_it=replay_targets.find(it->first);
            if(target_it!=replay_targets.end()){
                pBindFramebuffer(GL_FRAMEBUFFER,target_it->second.fbo);
                pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,target_it->second.depth);
                pFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,target_it->second.has_stencil?target_it->second.depth:0);
            }
            glDeleteTextures(1,&it->second.texture);it=replay_depth.erase(it);
        }else ++it;
    }
    for(auto it=replay_targets.begin();it!=replay_targets.end();){
        auto existing=current.targets.find(it->first);
        if(existing==current.targets.end()||!existing->second.active){release(it->second);it=replay_targets.erase(it);}else ++it;}
    for(auto&entry:current.targets){auto&t=entry.second;if(!t.active)continue;GLuint dest=target;
        bool new_target=false;
        if(entry.first){auto&copy=replay_targets[entry.first];
            const bool resized=resize(copy,t.w,t.h,t.depth,true,t.format,t.stencil);
            new_target=resized;
            dest=copy.fbo;
            auto depth=current.depth_texture_for_target.find(entry.first);
            attach_replay_depth(entry.first,copy,t,depth==current.depth_texture_for_target.end()?0:depth->second,resized);
            replay_textures[t.texture]=copy.color;glBindTexture(GL_TEXTURE_2D,copy.color);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,t.min_filter);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,t.mag_filter);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,t.wrap_s);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,t.wrap_t);}
        if(restore_prefix&&entry.first==field_prefix.plan.target){
            if(field_prefix.restore(dest,t))continue;
            restore_prefix=false;
        }
        GLbitfield seed=seed_plan.required(current,entry.first,t);
        if(encounter&&entry.first==encounter->feedback){
            if(encounter->start){
                const auto& background=*encounter->start;
                const int inner=int(std::lround(t.h*encounter->lines/480.));
                blit(background.fbo,dest,background.w,background.h,t.w,inner,GL_COLOR_BUFFER_BIT,0,0,(t.h-inner)/2);
            }else demand(!new_target,"encounter feedback reset");
            // The original flash and sweep modify last tick's color in place.
            // Keep the widescreen feedback within the private replay target.
            seed&=~GL_COLOR_BUFFER_BIT;
        }
        const auto stored=current.captured_seed_planes.find(entry.first);
        if(stored!=current.captured_seed_planes.end())seed&=stored->second;
        if(seed)blit(t.seed.fbo,dest,t.w,t.h,t.w,t.h,seed);
    }
    pBindBuffer(GL_ARRAY_BUFFER,0);pBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    const auto& follow=current.stride_follow;
    const float actor_shift=widescreen?follow.start+(follow.end-follow.start)*alpha:0;
    const bool tracing=stride_trace::enabled&&target==0&&widescreen&&current.mode==2;
    if(tracing)stride_trace::begin(actor_shift);
    const Op* last_draw=nullptr;
    auto prepare=[&](const Op&op,GLsizei& vertex_count){
        const Vertex* vertices=op.vertices.data();
        if(!op.clear&&op.match>=0&&alpha<1){scratch=op.vertices;
            const bool camera_projection=(current.mode==3||current.world_camera_projection)&&projected_geometry(op);
            for(size_t i=0;i<scratch.size();i++)if(op.motion_valid[i]){
                const auto& before=op.prior_positions[i];const auto* point=op.vertices[i].p;
                if(camera_projection)interpolate_projected_point(before.data(),point,alpha,scratch[i].p);
                else for(int k=0;k<4;k++)scratch[i].p[k]=before[k]+alpha*(point[k]-before[k]);
            }
            for(size_t i=0;i<op.color_valid.size();i++)if(op.color_valid[i])for(int k=0;k<4;k++)
                scratch[i].c[k]=op.prior_colors[i][k]+alpha*(op.vertices[i].c[k]-op.prior_colors[i][k]);
            for(size_t i=0;i<op.actor_mid.size();i++)if(op.actor_mid[i].position[3]>0)
                op.actor_mid[i].sample(op.prior_positions[i].data(),op.vertices[i].p,alpha,scratch[i].p);
            interpolate_depth(op,scratch,alpha);suppress_backfaces(op,scratch);
            vertices=scratch.data();}
        if(actor_shift!=0&&!op.actor_mid.empty()){
            if(vertices==op.vertices.data())scratch=op.vertices;
            for(size_t i=0;i<op.actor_mid.size();i++)if(op.actor_mid[i].player)scratch[i].p[0]+=actor_shift;
            vertices=scratch.data();
        }
        vertices=view.position_hud(op,vertices,scratch);
        {static std::vector<Vertex> menu_vertices;vertices=view.menu_layout(op,vertices,menu_vertices);}
        if(widescreen&&current.mode==3)vertices=WideView::gauge_atlas(op,vertices,scratch);
        vertex_count=(GLsizei)op.vertices.size();
        static std::vector<Vertex> layer_vertices;
        vertices=view.screen_layers(op,vertices,layer_vertices,vertex_count);
        if(tracing&&!op.actor_mid.empty()&&vertex_count==(GLsizei)op.vertices.size())stride_trace::observe(op,vertices);
        return vertices;
    };
    // Preserve each draw boundary, vertex index and all native raster state.
    // Upload the prepared vertices together instead of making the driver
    // stage seven host-memory arrays at every small draw.
    struct Span { size_t offset; GLsizei count; };
    static std::vector<Vertex> packed;
    static std::vector<Span> spans;
    spans.clear();packed.clear();
    const auto stream_choice=vertex_policy.choose(current.mode,current.ops.size(),current.vertex_count,widescreen,alpha>=1,current.camera_cut);
    const bool stream=stream_choice.stream;
    const double submit_begin=stream_choice.timing?now():0;
    const size_t departures=alpha<1?outgoing_draws.size():0;
    if(departures>1){
        // Camera turns and attacks can leave many departing batches. Preserve
        // their original blend order at each insertion point on both passes.
        auto by_anchor=[](const OutgoingDraw& a,const OutgoingDraw& b){return a.after<b.after;};
        if(!std::is_sorted(outgoing_draws.begin(),outgoing_draws.end(),by_anchor))
            std::stable_sort(outgoing_draws.begin(),outgoing_draws.end(),by_anchor);
    }
    auto visit=[&](auto&& fn){
        size_t next_departure=0;
        for(unsigned i=0;i<current.ops.size();i++){
            if(!restore_prefix||i>field_prefix.plan.last||current.ops[i].target!=field_prefix.plan.target)fn(current.ops[i]);
            while(next_departure<departures&&outgoing_draws[next_departure].after==i)
                fn(outgoing_draws[next_departure++].op);
        }
    };
    bool uploaded=false;
    if(stream){
        visit([&](const Op& op){
            GLsizei count=0;
            const Vertex* vertices=prepare(op,count);
            spans.push_back({packed.size()*sizeof(Vertex),count});
            if(count)packed.insert(packed.end(),vertices,vertices+count);
        });
        if(!packed.empty()){
            demand(glGetError()==GL_NO_ERROR,"GL error before vertex stream upload");
            if(!vertex_stream)pGenBuffers(1,&vertex_stream);
            if(vertex_stream){
                pBindBuffer(GL_ARRAY_BUFFER,vertex_stream);
                const GLsizeiptr bytes=GLsizeiptr(packed.size()*sizeof(Vertex));
                pBufferData(GL_ARRAY_BUFFER,bytes,packed.data(),GL_STREAM_DRAW);
                GLint stored=0;pGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&stored);
                const GLenum upload_error=glGetError();
                uploaded=upload_error==GL_NO_ERROR&&stored==bytes;
            }else{
                glGetError();
            }
            if(!uploaded){
                pBindBuffer(GL_ARRAY_BUFFER,0);
                vertex_policy.upload_failed(stream_choice);
            }
        }
    }
    // The native client attributes are saved by Guard. Clears, texture
    // uploads and atlas transitions only change data pointers inside this loop.
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    for(int unit=0;unit<4;++unit){
        pClientActiveTexture(GL_TEXTURE0+unit);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    size_t span_index=0;
    bool packed_arrays_bound=false;
    unsigned enabled_inputs=127;
    // Only the renderer can change GL state between these calls. Forget the
    // cache before the game resumes or a custom atlas touches the bindings.
    // At 120 Hz in Windows battles the original submission path leaves more
    // time for the 15 Hz simulation, even when a cached replay alone is cheaper.
    const bool common_draw_cache=gameplay&&!current.menu_edge&&current.travel!=Frame::Travel::fade&&
        (current.mode!=3||display_settings.fps!=120);
    // A battle the engine draws four times per tick is replayed as often as the 60 FPS setting was.
    const bool engine_battle=engine_battle_capture&&current.mode==3;
    const bool reuse_draw_state=!view.full_map&&(deck_renderer?
        deck_gameplay||((display_settings.fps==60||engine_battle)&&common_draw_cache):common_draw_cache);
    const Op* atlas_draw=display_settings.atlas?view.full_map:nullptr;
    SamplerState replay_samplers;
    auto draw_op=[&](const Op&op){
        if(!last_draw||op.target!=last_draw->target){
            GLuint dest=op.target?replay_targets.at(op.target).fbo:target;
            pBindFramebuffer(GL_FRAMEBUFFER,dest);glDrawBuffer(dest?GL_COLOR_ATTACHMENT0:GL_BACK);
        }
        const Vertex* vertices=nullptr;
        GLsizei vertex_count=0;
        uintptr_t base=0;
        if(stream&&!packed.empty()){
            const Span& span=spans[span_index++];
            vertex_count=span.count;
            vertices=packed.data()+span.offset/sizeof(Vertex);
            base=uploaded?span.offset:reinterpret_cast<uintptr_t>(vertices);
        }else{
            vertices=prepare(op,vertex_count);
            base=reinterpret_cast<uintptr_t>(vertices);
        }
        const bool same_scene_view=reuse_draw_state&&view.outer_width&&last_draw&&
            op.target&&op.target==last_draw->target&&!op.clear&&!last_draw->clear&&
            op.state.scissor_on==last_draw->state.scissor_on&&
            !memcmp(op.state.viewport,last_draw->state.viewport,sizeof(op.state.viewport))&&
            !memcmp(op.state.scissor,last_draw->state.scissor,sizeof(op.state.scissor))&&
            !memcmp(op.state.projection,last_draw->state.projection,sizeof(op.state.projection))&&
            view.world_map_draw(op)==view.world_map_draw(*last_draw)&&
            view.tiled_plane_shift(op)==view.tiled_plane_shift(*last_draw)&&
            (!view.corner_hud||view.clipped_hud_side(op)==view.clipped_hud_side(*last_draw));
        set_state(op.state,last_draw?&last_draw->state:nullptr,view.outer_width&&!same_scene_view,reuse_draw_state?&replay_samplers:nullptr);
        if(!last_draw||memcmp(&op.raster,&last_draw->raster,sizeof(op.raster)))apply_extra(op.raster);
        last_draw=&op;
        if(!same_scene_view)view.apply(op);
        if(encounter&&!op.target&&!op.clear){
            const int canvas_h=int(std::lround(height*480./encounter->lines));
            glViewport(0,(height-canvas_h)/2,width,canvas_h);
        }
        if(atlas_draw==&op){bind_world_map_detail(op.state.texture[0]);last_draw=nullptr;replay_samplers.clear();}
        if(op.clear){real_clear(op.clear);return;}
        // Card transitions intentionally switch between client arrays. Use
        // the packed CPU vertices for that draw and rebind the stream after it.
        const bool card=!op.card_before.empty()&&alpha<1;
        if(uploaded&&card){pBindBuffer(GL_ARRAY_BUFFER,0);base=reinterpret_cast<uintptr_t>(vertices);}
        struct Rebind {bool active; ~Rebind(){if(active)pBindBuffer(GL_ARRAY_BUFFER,vertex_stream);}} rebind{uploaded&&card};
        // A shader can read gl_VertexID. Keep its original first vertex.
        const bool shared=deck_renderer&&stream&&!packed.empty()&&!card&&!op.state.program;
        // Guard reflected these linked programs in this replay. Keep first=0
        // for shaders, and submit only the arrays their executable reads.
        // Departing geometry can refer to a program absent from the current
        // frame. Its original full set of arrays remains a valid fallback.
        unsigned inputs=127;
        if(deck_gameplay&&op.state.program){
            auto active=guard.vertex_inputs.find(op.state.program);
            if(active!=guard.vertex_inputs.end())inputs=active->second;
        }
        if(inputs!=enabled_inputs){
            auto toggle=[&](unsigned bit,GLenum array){
                if(inputs&bit)glEnableClientState(array);else glDisableClientState(array);
            };
            const unsigned changed=inputs^enabled_inputs;
            if(changed&2)toggle(2,GL_NORMAL_ARRAY);
            if(changed&4)toggle(4,GL_COLOR_ARRAY);
            for(int unit=0;unit<4;++unit)if(changed&(8u<<unit)){
                pClientActiveTexture(GL_TEXTURE0+unit);toggle(8u<<unit,GL_TEXTURE_COORD_ARRAY);
            }
            enabled_inputs=inputs;
        }
        GLint first=0;
        if(shared){
            first=GLint(spans[span_index-1].offset/sizeof(Vertex));
            base=uploaded?0:reinterpret_cast<uintptr_t>(packed.data());
        }
        if(!shared||!packed_arrays_bound){
            auto address=[&](size_t offset){return reinterpret_cast<const void*>(base+offset);};
            glVertexPointer(4,GL_FLOAT,sizeof(Vertex),address(offsetof(Vertex,p)));
            if(inputs&4)glColorPointer(4,GL_FLOAT,sizeof(Vertex),address(offsetof(Vertex,c)));
            if(inputs&2)glNormalPointer(GL_FLOAT,sizeof(Vertex),address(offsetof(Vertex,n)));
            for(int j=0;j<4;j++)if(inputs&(8u<<j)){pClientActiveTexture(GL_TEXTURE0+j);
                glTexCoordPointer(4,GL_FLOAT,sizeof(Vertex),address(offsetof(Vertex,uv)+j*sizeof(vertices[0].uv[0])));}
        }
        packed_arrays_bound=shared;
        if(card){
            last_draw=nullptr;
            // Positions stay fixed across the two draws: there is no ghost of
            // the character or its background. Only the atlas image changes.
            const Vertex*old=op.card_before.data();
            pClientActiveTexture(GL_TEXTURE0);glTexCoordPointer(4,GL_FLOAT,sizeof(Vertex),old[0].uv[0]);glColorPointer(4,GL_FLOAT,sizeof(Vertex),old[0].c);
            if(alpha<=0){glDrawArrays(op.mode,0,(GLsizei)op.vertices.size());return;}
            const auto&s=op.state;const bool alpha_linear=s.src_alpha==GL_ONE&&s.dst_alpha==GL_ONE&&(s.eq_alpha==GL_FUNC_ADD||s.eq_alpha==GL_FUNC_REVERSE_SUBTRACT);
            if(!alpha_linear)glColorMask(s.mask[0],s.mask[1],s.mask[2],GL_FALSE);
            pBlendFuncSeparate(GL_CONSTANT_COLOR,GL_ONE,GL_CONSTANT_ALPHA,GL_ONE);
            float w=1-alpha;pBlendColor(w,w,w,w);glDrawArrays(op.mode,0,(GLsizei)op.vertices.size());
            glTexCoordPointer(4,GL_FLOAT,sizeof(Vertex),vertices[0].uv[0]);glColorPointer(4,GL_FLOAT,sizeof(Vertex),vertices[0].c);
            pBlendColor(alpha,alpha,alpha,alpha);glDrawArrays(op.mode,0,(GLsizei)op.vertices.size());
            if(!alpha_linear&&s.mask[3]){glColorMask(0,0,0,1);pBlendFuncSeparate(s.src_rgb,s.dst_rgb,s.src_alpha,s.dst_alpha);
                if(alpha<.5f){glTexCoordPointer(4,GL_FLOAT,sizeof(Vertex),old[0].uv[0]);glColorPointer(4,GL_FLOAT,sizeof(Vertex),old[0].c);}
                glDrawArrays(op.mode,0,(GLsizei)op.vertices.size());}
            return;
        }
        glDrawArrays(op.mode,first,vertex_count);
    };
    visit([&](const Op& op){
        draw_op(op);
        if(!restore_prefix&&field_prefix.plan.target && &op==&current.ops[field_prefix.plan.last]){
            const GLuint key=field_prefix.plan.target;
            field_prefix.save(replay_targets.at(key).fbo,current.targets.at(key));
        }
    });
    if(widescreen&&display_settings.wide&&display_settings.field_sides&&current.layout()==1)draw_field_sides(current,target,view);
    if(widescreen&&display_settings.wide&&display_settings.field_sides&&view.full_map)field_blur::draw_margins(current,target,view.atlas_width);
    const double finished=now();
    if(stream_choice.timing&&(!stream||uploaded))VertexStreamPolicy::measured(stream_choice,finished-submit_begin);
    replay_seconds+=finished-began;replay_count++;
    return alpha;
}
static int game_mode();
static int texture_dump::game_mode_now(){return game_mode();}
static int presentation_mode=-1;
static Surface composed_screen;
static Surface encounter_previous_screen;
static Surface scene_edge_sample;
static bool composed_presenting=false;
static bool encounter_blending=false;
static void fill_scene_edges(GLuint target,float alpha){
    if(current.mode!=3||deck_renderer||alpha>=1||!display_settings.wide||height<16)return;
    const auto masks=current.border_repair.mask(alpha);
    if(!masks.first&&!masks.second)return;
    const int band=std::clamp(int(std::ceil(height*8./(current.mode==3?432:448))),1,height/4);
    resize(scene_edge_sample,width,1,false);
    Guard guard(Frame{});
    glDisable(GL_SCISSOR_TEST);
    auto extend=[&](uint64_t columns,bool top){
        if(!columns)return;
        const int source_row=top?height-band-1:band;
        pBindFramebuffer(GL_READ_FRAMEBUFFER,target);glReadBuffer(target?GL_COLOR_ATTACHMENT0:GL_BACK);
        pBindFramebuffer(GL_DRAW_FRAMEBUFFER,scene_edge_sample.fbo);glDrawBuffer(GL_COLOR_ATTACHMENT0);
        pBlitFramebuffer(0,source_row,width,source_row+1,0,0,width,1,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        pBindFramebuffer(GL_READ_FRAMEBUFFER,scene_edge_sample.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);
        pBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);glDrawBuffer(target?GL_COLOR_ATTACHMENT0:GL_BACK);
        for(unsigned i=0;i<64;){
            if(!(columns&(uint64_t{1}<<i))){++i;continue;}
            const unsigned start=i++;
            while(i<64&&(columns&(uint64_t{1}<<i)))++i;
            const int left=width*start/64,right=width*i/64;
            const int y=top?height-band:0;
            pBlitFramebuffer(left,0,right,1,left,y,right,y+band,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        }
    };
    extend(masks.first,true);
    extend(masks.second,false);
}
static void draw_encounter_blend(GLuint target,float alpha){
    if(alpha>=1||!encounter_previous_screen.fbo)return;
    Guard guard(Frame{});
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
    glDrawBuffer(target?GL_COLOR_ATTACHMENT0:GL_BACK);
    glViewport(0,0,width,height);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);
    glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_FOG);
    glColorMask(1,1,1,1);pUseProgram(0);
    for(int i=1;i<4;++i){pActiveTexture(GL_TEXTURE0+i);glDisable(GL_TEXTURE_2D);}
    pActiveTexture(GL_TEXTURE0);glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,encounter_previous_screen.color);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glMatrixMode(GL_TEXTURE);glLoadIdentity();
    glMatrixMode(GL_PROJECTION);glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glEnable(GL_BLEND);pBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    pBlendColor(0,0,0,1-alpha);
    pBlendFuncSeparate(GL_CONSTANT_ALPHA,GL_ONE_MINUS_CONSTANT_ALPHA,GL_ZERO,GL_ONE);
    glBegin(GL_QUADS);
    glTexCoord2f(0,0);glVertex2f(-1,-1);
    glTexCoord2f(1,0);glVertex2f(1,-1);
    glTexCoord2f(1,1);glVertex2f(1,1);
    glTexCoord2f(0,1);glVertex2f(-1,1);
    glEnd();
}
static std::vector<OutgoingDraw> checkpoint_outgoing;
#include "presentation_clock.h"
static double output_period(){
    const double requested=1./std::max(display_settings.fps,1);
    return deck_renderer?std::max(requested,presentation_clock.refresh_period):requested;
}
static bool deck_native_layout_wait=false;
static void track_source_budget(int mode,double interval,bool continuous){
    // Windows uses the same budget: while the engine runs late, intermediate
    // frames are drawn only inside the game's own idle waits, never between
    // its draw calls, so presentation cannot delay the next engine tick.
    if(!continuous){deck_source_budget={};return;}
    const double native_period=mode==3?1./15.:mode==6?1./60.:1./30.;
    deck_source_budget.observe(interval,native_period);
}
static double previous_origin=0,previous_period=1./30.;
static bool prepared_previous=false;
static bool deck_needs_native_swap=false;
static unsigned displayed_source=0;
static float replay_presentation(GLuint target,bool force_previous=false){
    double t=now();
    const bool paced_pose=deck_renderer&&display_settings.fps==60&&prepared_previous&&
        !composed_presenting&&(presentation_mode==1||presentation_mode==2);
    const double sample=paced_pose?presentation_clock.pose_time(t,next_output,output_period()):t;
    bool old=force_previous||(prepared_previous&&sample<origin);
    presentation_clock.draw_started=t;
    if(composed_presenting){
        blit(composed_screen.fbo,target,width,height,width,height,GL_COLOR_BUFFER_BIT);
        displayed_source=sources;
        const float phase=encounter_blending?float(std::clamp((t-origin)/period,0.,1.)):1.f;
        if(encounter_blending)draw_encounter_blend(target,phase);
        return phase;
    }
    if(field_prefix.active){
        const double same_pair_end=old?std::min(origin,previous_origin+previous_period):origin+period;
        field_prefix.next(same_pair_end,output_period(),presentation_clock.replay_cost);
    }
    float alpha=(float)std::clamp((sample-(old?previous_origin:origin))/(old?previous_period:period),0.,1.);
    if(old){std::swap(current,previous);std::swap(outgoing_draws,checkpoint_outgoing);}
    try{alpha=replay(target,alpha,true,true);fill_scene_edges(target,alpha);}
    catch(...){if(old){std::swap(outgoing_draws,checkpoint_outgoing);std::swap(current,previous);}throw;}
    if(old){std::swap(outgoing_draws,checkpoint_outgoing);std::swap(current,previous);}
    displayed_source=sources-(old&&sources?1:0);return alpha;
}
static void finish_generated_output(){
    ++outputs;
    next_output=presentation_clock.next_slot(next_output,now(),output_period());
}
static double checkpoint_seconds=0; // presentations made during matching
static void matching_pump(){
    if(deck_source_budget.busy||deck_needs_native_swap)return;
    present_reason=6;qa_stage(6);
    // Publish is pending: previous still contains the fully prepared pair
    // shown on the preceding tick. Temporarily replay it at CPU checkpoints.
    double t=now();if(t<next_output||t-origin>period*1.5)return;
    present_during_wait(true);
    checkpoint_seconds+=now()-t;
}
static bool test_capture_requested=false;
#include "test_input.h"
#ifdef GEO_AUTOTEST
static bool test_fast_motion(int mode){
    // Bounded unattended evidence: manual capture often arrives after a fast
    // attack has ended. Observe existing geometry only; never drive inputs.
    static unsigned captures=0;static double last=0;
    if(mode!=3||captures>=6||now()-last<4)return false;
    unsigned moving=0;double maximum=0;
    for(const auto&op:current.ops)if(projected_geometry(op))for(unsigned i=0;i<op.vertices.size();i++)
        if(op.motion_valid[i]&&op.vertices[i].p[3]>0&&op.vertices[i].p[3]<.1f){
            double delta=std::hypot(double(op.vertices[i].p[0])-op.prior_positions[i][0],double(op.vertices[i].p[1])-op.prior_positions[i][1]);
            moving+=delta>8;maximum=std::max(maximum,delta);}
    if(moving<150||maximum<28)return false;
    captures++;last=now();char line[160];snprintf(line,sizeof(line),"automatic fast-motion comparison %u: moving references %u max displacement %.3f\n",captures,moving,maximum);log(line);return true;
}
static void test_timeline(double arrival,double interval,bool continuous){
    static FILE*f=nullptr;static unsigned count=0;if(count>=20000)return;
    if(!f){f=fopen("FF8_geometry_timeline.csv","w");if(f)fputs("source,mode,arrival,interval,continuous,origin,period,nominal\n",f);}
    if(f){fprintf(f,"%u,%d,%.9f,%.9f,%d,%.9f,%.9f,%.9f\n",sources,game_mode(),arrival,interval,continuous,origin,period,presentation_clock.nominal);if(++count%60==0)fflush(f);}
}
static void test_cadence(double time,float alpha){
    static FILE*f=nullptr;static unsigned count=0;if(count>=40000)return;
    if(!f){f=fopen("FF8_geometry_cadence.csv","w");if(f)fputs("time,source,mode,alpha,period\n",f);}
    if(f){fprintf(f,"%.9f,%u,%d,%.6f,%.9f\n",time,alpha<0?sources:displayed_source,game_mode(),alpha,period);if(++count%120==0)fflush(f);}
}
#endif
#ifndef GEO_AUTOTEST
static void qa_native_image(int,int);
#endif
#include "deck_cadence.h"
#include "deck_output_audit.h"
static void track_display_refresh(HDC handle,double time){
    static double next_check=0;
    static unsigned last_hz=UINT_MAX;
    if(time<next_check)return;
    next_check=time+2.;
    MONITORINFOEXW monitor{};monitor.cbSize=sizeof(monitor);
    HMONITOR nearest=MonitorFromWindow(WindowFromDC(handle),MONITOR_DEFAULTTONEAREST);
    DEVMODEW mode{};mode.dmSize=sizeof(mode);
    const unsigned hz=GetMonitorInfoW(nearest,&monitor)&&EnumDisplaySettingsW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&mode)?
        mode.dmDisplayFrequency:0;
    presentation_clock.refresh_period=hz>1?1./hz:0;
    display_settings.monitor_refresh(hz);
    if(hz!=last_hz){
        last_hz=hz;
        char entry[96];
        snprintf(entry,sizeof(entry),"Windows display refresh: %u Hz | native swap interval %d\n",hz,saved_interval);
        log(entry);
    }
}
static bool begin_retro_frame(HDC handle,int& w,int& h,unsigned* drawn_notice=nullptr,bool outer_restores=false){
    if(drawn_notice)*drawn_notice=0;
    const bool panel=retro_panel::is_open();
    const int counter=display_settings.fps_counter;
    unsigned offered=0;
#ifdef GEO_NATIVE_CAPTURE
    mod_update::on_first_present();
    texture_pack::on_first_present();
    offered=mod_update::available_build();
#endif
    auto& history=retro_display::motion_history;
    const int blur=enabled&&display_settings.retro.filter_enabled()?display_settings.retro.motion_blur:0;
    if(!blur)history.reset();
    if(!counter)fps_counter::reset_meter();
    const float notice_alpha=offered&&!panel?update_notice::lifetime.opacity(offered,now()):0.f;
    auto& quick=retro_panel::quick_notice;
    const float quick_alpha=!panel&&quick.profile>=0?quick.opacity(GetTickCount64()):0.f;
    if(!panel&&!counter&&!blur&&notice_alpha<=0&&quick_alpha<=0&&(!enabled||!display_settings.retro.active())&&!retro_display::valid_front)return false;
    RECT rect{};
    if(!GetClientRect(WindowFromDC(handle),&rect)){retro_display::valid_front=false;history.previous_time=0;return false;}
    w=rect.right;h=rect.bottom;
    if(blur){
        const int mode=current.mode;
        const bool gameplay=mode>=1&&mode<=3&&current.layout()==mode&&!current.menu_edge&&
            !current.camera_cut&&current.travel!=Frame::Travel::fade&&(mode!=2||!native_atlas_possible());
        int scene=gameplay?mode:-1;
        if(scene==1)scene=5+infirmary::field_id();
        history.begin(blur,scene,handle,w,h,now());
    }
    RetroSettings filter=enabled?display_settings.retro:RetroSettings{};
    filter.lines=filter.visible_lines(current.raster_rows,w,h,retro_panel::base_profile());
    const int scale=fps_counter::scale(counter,w,h);
    const int counter_h=fps_counter::tile_h*scale;
    const auto notice=notice_alpha>0?update_notice::place(w,h,counter_h):update_notice::Placement{};
    const int occupied=notice.h?h-notice.y:counter_h;
    const auto feedback=quick_alpha>0?filter_notice::place(w,h,occupied,quick.profile):update_notice::Placement{};
    const int overlay_w=panel?w:std::max({fps_counter::tile_w*scale,notice.x+notice.w,feedback.x+feedback.w});
    const int overlay_h=panel?h:feedback.h?h-feedback.y:occupied;
    if(!retro_display::begin_window(filter,handle,w,h,panel||scale||notice.h||feedback.h,overlay_w,overlay_h,outer_restores))return false;
    if(scale&&!retro_display::retiring_front)fps_counter::draw(w,h,scale);
    if(notice_alpha>0&&!retro_display::retiring_front&&update_notice::draw(0,notice,notice_alpha)&&drawn_notice)
        *drawn_notice=offered;
    if(feedback.h&&!retro_display::retiring_front)filter_notice::draw(0,feedback,quick.profile,quick_alpha);
    if(panel&&!retro_display::retiring_front)
        retro_panel_draw::draw(display_settings.retro,retro_panel::selected(),0,w,h,!enabled);
    return true;
}
static BOOL timed_swap(HDC handle,float alpha=-1,bool outer_restores=false,double* filter_seconds=nullptr,bool native_replayed=false){double began=now();
    if(stride_trace::enabled&&game_mode()==2)stride_trace::present(began,alpha<0?sources:displayed_source,alpha);
    int retro_w=0,retro_h=0;
    const double filter_start=filter_seconds?now():0;
    unsigned drawn_notice=0;
    const bool filtered=begin_retro_frame(handle,retro_w,retro_h,&drawn_notice,outer_restores);
    if(filtered&&filter_seconds)*filter_seconds=now()-filter_start;
#ifndef GEO_AUTOTEST
    if(accessibility_test&&test_capture_requested)qa_native_image(width,height);
#endif
    if(diagnostic_trace&&presentation_mode==3&&alpha>=0){static FILE*f=nullptr;static unsigned rows=0;
        if(!rows&&!f){f=fopen("FF8_geometry_QA_pacing.csv","w");if(f)fputs("time,source,reason,alpha,lateness,gap,from,to\n",f);}
        if(f){fprintf(f,"%.9f,%u,%d,%.6f,%.6f,%.6f,%d,%d\n",began,sources,present_reason,alpha,began-next_output,maximum_gap,gap_from,gap_to);
            if(++rows%120==0)fflush(f);if(rows==9000){fclose(f);f=nullptr;}}}
    maximum_gap=0;qa_stage(12);
    const bool probed=deck_recovery_scene(current.mode)&&deck_output_diagnostics&&
        deck_output.before_swap(alpha,began,outer_restores,native_replayed);
    const double swap_start=(deck_fixed_rate()||alpha>=0)?now():0;
#ifdef GEO_NATIVE_CAPTURE
#endif
    {   // Diagnostic: the last presented frames, written out on request or when a battle ends.
        static int wanted=-1;static std::vector<unsigned char> ring,full;static unsigned head=0,count=0,files=0,polls=0;static int ring_mode=-1;
        static std::vector<std::pair<double,int>> stamps;
        constexpr unsigned slots=420,rw=320,rh=180;
        if(wanted<0){wanted=GetFileAttributesA("FF8_geometry_ring.enabled")!=INVALID_FILE_ATTRIBUTES;if(wanted){ring.resize(size_t(slots)*rw*rh*3);stamps.resize(slots);}}
        if(wanted&&current.w>0&&current.h>0){
            const int w=current.w,h=current.h;full.resize(size_t(w)*h*4);
            GLint read=0,pack=0,align=4;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glGetIntegerv(GL_PACK_ALIGNMENT,&align);
            pBindFramebuffer(GL_READ_FRAMEBUFFER,0);glReadBuffer(GL_BACK);if(pack)pBindBuffer(GL_PIXEL_PACK_BUFFER,0);glPixelStorei(GL_PACK_ALIGNMENT,1);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,full.data());
            glPixelStorei(GL_PACK_ALIGNMENT,align);if(pack)pBindBuffer(GL_PIXEL_PACK_BUFFER,pack);pBindFramebuffer(GL_READ_FRAMEBUFFER,read);
            unsigned char* to=ring.data()+size_t(head)*rw*rh*3;
            for(unsigned y=0;y<rh;y++)for(unsigned x=0;x<rw;x++){
                const unsigned char* from=full.data()+(size_t(h-1-y*h/rh)*w+x*w/rw)*4;
                *to++=from[0];*to++=from[1];*to++=from[2];
            }
            const int mode_now=game_mode();
            {static std::string note;note.clear();char line[260];
                if(ring_notes.size()!=slots)ring_notes.resize(slots);
                if(mode_now==3||mode_now==2)for(size_t n=0;n<current.ops.size();n++){
                    const Op& op=current.ops[n];
                    if(op.clear||op.vertices.size()<3||op.mode!=GL_TRIANGLES)continue;
                    const bool plain=!op.state.texture[0].id;
                    float l=1e9f,r=-1e9f,t=1e9f,b=-1e9f,w0=1e9f,w1=-1e9f;
                    for(const auto& v:op.vertices){l=std::min(l,v.p[0]);r=std::max(r,v.p[0]);t=std::min(t,v.p[1]);b=std::max(b,v.p[1]);w0=std::min(w0,v.p[3]);w1=std::max(w1,v.p[3]);}
                    if(plain&&std::abs(w0-1)>.01f){snprintf(line,sizeof(line)," op %zu t%u plain v %zu col %.2f %.2f %.2f %.2f x %.0f..%.0f y %.0f..%.0f w %.6f..%.6f p0 %.5f\n",n,op.target,op.vertices.size(),op.vertices[0].c[0],op.vertices[0].c[1],op.vertices[0].c[2],op.vertices[0].c[3],l,r,t,b,w0,w1,op.state.projection[0]);note+=line;}
                    if(std::abs(w0-1)<=.01f)continue;
                    unsigned listed=0;
                    for(size_t k=0;k+2<op.vertices.size()&&listed<6;k+=3){
                        const Vertex* v=&op.vertices[k];float edge=0;bool edgey=false;
                        for(int q=0;q<3;q++){const float dx=v[q].p[0]-v[(q+1)%3].p[0],dy=v[q].p[1]-v[(q+1)%3].p[1];edge=std::max(edge,std::sqrt(dx*dx+dy*dy));edgey|=std::abs(v[q].p[0])>=2040||std::abs(v[q].p[1])>=2040;}
                        if(!(plain&&edge>250)&&!edgey)continue;
                        ++listed;snprintf(line,sizeof(line),"  tri op %zu tex %u edge %.0f | %.0f,%.0f w %.6f | %.0f,%.0f w %.6f | %.0f,%.0f w %.6f\n",n,op.state.texture[0].id,edge,v[0].p[0],v[0].p[1],v[0].p[3],v[1].p[0],v[1].p[1],v[1].p[3],v[2].p[0],v[2].p[1],v[2].p[3]);note+=line;
                    }
                }
                if(mode_now==2){
                    std::map<GLuint,unsigned> textures;size_t vertices=0;unsigned huge=0;float hi=0;
                    for(const Op& op:current.ops){
                        if(op.clear)continue;
                        vertices+=op.vertices.size();textures[op.state.texture[0].id]+=(unsigned)op.vertices.size();
                        if(op.mode==GL_TRIANGLES)for(size_t k=0;k+2<op.vertices.size();k+=3){
                            const Vertex* v=&op.vertices[k];
                            const float wide=std::max({v[0].p[0],v[1].p[0],v[2].p[0]})-std::min({v[0].p[0],v[1].p[0],v[2].p[0]});
                            const float tall=std::max({v[0].p[1],v[1].p[1],v[2].p[1]})-std::min({v[0].p[1],v[1].p[1],v[2].p[1]});
                            if(std::abs(v[0].p[3]-1)>.01f){huge+=wide>2046||tall>1022;hi=std::max(hi,std::max(wide,tall));}
                        }
                    }
                    snprintf(line,sizeof(line)," world ops %zu vertices %zu oversized %u largest %.0f p0 %.5f valid %d presenting %d textures",current.ops.size(),vertices,huge,hi,current.ops.empty()?0.f:current.ops.back().state.projection[0],(int)current.valid,(int)can_present);note+=line;
                    for(const auto& t:textures){snprintf(line,sizeof(line)," %u:%u",t.first,t.second);note+=line;}
                    note+="\n values"+ring_world_note+"\n";
                }
                ring_notes[head]=note;}
            stamps[head]={now(),mode_now|(mode_now==3?battle_phase_seen<<16:0)};head=(head+1)%slots;count=std::min(count+1,slots);
            bool write=ring_mode==3&&mode_now!=3&&mode_now!=3003;ring_mode=mode_now;
            if(++polls%30==0&&GetFileAttributesA("FF8_ring_dump")!=INVALID_FILE_ATTRIBUTES){DeleteFileA("FF8_ring_dump");write=true;}
            if(write&&files<12){
                char name[64];snprintf(name,sizeof(name),"FF8_ringops_%u.txt",files);
                if(FILE* text=fopen(name,"w")){
                    for(unsigned i=0;i<count;i++){const unsigned at=(head+slots-count+i)%slots;fprintf(text,"frame %u mode %d phase %d\n%s",i,stamps[at].second&0xffff,stamps[at].second>>16,ring_notes[at].c_str());}
                    fclose(text);
                }
                snprintf(name,sizeof(name),"FF8_ring_%u.bin",files++);
                if(FILE* out=fopen(name,"wb")){
                    unsigned header[3]={count,rw,rh};fwrite(header,4,3,out);
                    for(unsigned i=0;i<count;i++){
                        const unsigned slot=(head+slots-count+i)%slots;
                        fwrite(&stamps[slot].first,8,1,out);fwrite(&stamps[slot].second,4,1,out);
                        fwrite(ring.data()+size_t(slot)*rw*rh*3,1,rw*rh*3,out);
                    }
                    fclose(out);
                }
            }
        }
    }
    idle_valid=false;
    if(idle_frame){
        RECT box;HWND window=WindowFromDC(handle);
        if(window&&GetClientRect(window,&box)&&box.right>0&&box.bottom>0){
            resize(idle_copy,box.right,box.bottom,false);
            blit(0,idle_copy.fbo,box.right,box.bottom,box.right,box.bottom,GL_COLOR_BUFFER_BIT);
            idle_dc=handle;idle_valid=true;
        }
        idle_frame=false;
    }
    const double swap_began=now();
    BOOL result=real_swap(handle);
    real_swap_seconds+=now()-swap_began;
#ifdef GEO_NATIVE_CAPTURE
#endif
    array_shadow.valid=false;forget_fixed_state();forget_bindings();
    update_notice::after_swap(drawn_notice,result!=FALSE);
    if(result&&alpha>=0)presentation_clock.submitted(swap_start);
    if(!result&&alpha>=0)can_present=false;
    if(deck_fixed_rate()&&!result){
        // The submitted image did not become visible. A new native endpoint
        // must reach the screen before another synthetic frame gets a slot.
        deck_needs_native_swap=true;
        can_present=false;prepared_previous=false;next_output=0;
        presentation_clock={};deck_wait_recovery={};
    }else if(result&&alpha<0)deck_needs_native_swap=false;
    if(probed&&!result)--deck_output.count;
    if(deck_renderer){
        if(result&&swap_start){
            const double finished=now();
            deck_cadence.present(current.mode,finished,alpha,sources,finished-swap_start,
                presentation_clock.replay_cost,deck_source_budget.busy);
        }
        else deck_cadence.last_mode=0;
    }
    if(result&&display_settings.fps_counter)fps_counter::presented(now());
    if(filtered){
        const double restore_start=filter_seconds?now():0;
        retro_display::end_window(result!=FALSE,outer_restores,retro_w,retro_h);
        if(filter_seconds)*filter_seconds+=now()-restore_start;
    }
    presentation_seconds+=now()-began;presentation_count++;
#ifdef GEO_AUTOTEST
    test_cadence(now(),alpha);
#else
    (void)alpha;
#endif
    return result;}
static void correspondence_audit(const char*name="FF8_geometry_correspondence.bin"){
    FILE*f=fopen(name,"wb");if(!f)return;
    uint32_t magic=0x3847454f,version=2;fwrite(&magic,4,1,f);fwrite(&version,4,1,f);
    for(const Frame*frame:{&previous,&current}){uint32_t count=(uint32_t)frame->ops.size();fwrite(&count,4,1,f);
        for(const auto&op:frame->ops){uint32_t fields[]={op.clear,op.mode,op.target,(uint32_t)op.state.program,(uint32_t)op.vertices.size(),(uint32_t)op.match};
            fwrite(fields,sizeof(fields),1,f);fwrite(&op.key,8,1,f);fwrite(op.state.model,sizeof(op.state.model),1,f);fwrite(op.state.projection,sizeof(op.state.projection),1,f);
            GLint ids[4];uint32_t used=0;for(int j=0;j<4;j++){ids[j]=op.state.texture[j].id;if(!op.state.program&&op.state.texture[j].enabled)used|=1u<<j;}
            for(const auto&u:op.state.uniforms)if(u.type==GL_SAMPLER_2D)used|=1u<<u.i[0];
            fwrite(ids,sizeof(ids),1,f);fwrite(&used,4,1,f);uint32_t state[]={uint32_t(op.state.blend),uint32_t(op.state.src_rgb),uint32_t(op.state.dst_rgb)};
            fwrite(state,sizeof(state),1,f);fwrite(op.state.viewport,sizeof(op.state.viewport),1,f);
            for(const auto&v:op.vertices){fwrite(v.p,sizeof(v.p),1,f);fwrite(v.uv,sizeof(v.uv),1,f);}}}
    fclose(f);log("bounded correspondence audit saved: ");log(name);log("\n");
}
static void comparison_image(const BYTE* a,const BYTE* b,int mode,unsigned serial,int sw=160,int sh=90){
    const int w=3*sw,h=sh;std::vector<BYTE> pixels(w*h*3);
    for(int y=0;y<h;y++)for(int x=0;x<sw;x++)for(int ch=0;ch<3;ch++){
        int at=4*(y*sw+x)+2-ch;pixels[3*(y*w+x)+ch]=a[at];pixels[3*(y*w+x+sw)+ch]=b[at];
        pixels[3*(y*w+x+2*sw)+ch]=(BYTE)std::min(255,8*abs(int(a[at])-int(b[at])));}
    BITMAPFILEHEADER header{};BITMAPINFOHEADER info{};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info);header.bfSize=header.bfOffBits+(DWORD)pixels.size();
    info.biSize=sizeof(info);info.biWidth=w;info.biHeight=h;info.biPlanes=1;info.biBitCount=24;info.biCompression=BI_RGB;
    char name[100];snprintf(name,sizeof(name),"FF8_geometry_compare_mode%d_%u.bmp",mode,serial);FILE*f=fopen(name,"wb");
    if(f){fwrite(&header,sizeof(header),1,f);fwrite(&info,sizeof(info),1,f);fwrite(pixels.data(),pixels.size(),1,f);fclose(f);}
    char line[240];snprintf(line,sizeof(line),"comparison %s: left native, center replay, right difference x8\n",name);log(line);
    for(auto&entry:current.targets)if(entry.second.active){auto&t=entry.second;
        snprintf(line,sizeof(line)," target %u texture %u extent %dx%d depth %d format 0x%x\n",entry.first,t.texture,t.w,t.h,t.depth,t.format);log(line);}
}
static void target_comparisons(int mode){
    // Bounded, once per mode: compare each render stage to locate the first
    // divergence, instead of repeatedly asking for subjective screenshots.
    Guard guard(current);Surface a,b;const int w=640,h=480;
    resize(a,w,h,false);resize(b,w,h,false);
    pBindBuffer(GL_PIXEL_PACK_BUFFER,0);glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
    glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    std::vector<BYTE> left(w*h*4),right(left.size());
    for(const auto&entry:current.targets){auto&t=entry.second;if(!t.active)continue;
        GLuint reconstructed=entry.first?replay_targets.at(entry.first).fbo:test_target.fbo;
        GLuint original=current.framebuffer_for_target.at(entry.first);
        if(original){GLint old=0,attachment=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&old);pBindFramebuffer(GL_READ_FRAMEBUFFER,original);
            pGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&attachment);
            pBindFramebuffer(GL_READ_FRAMEBUFFER,old);if((GLuint)attachment!=t.texture)continue;}
        blit(original,a.fbo,t.w,t.h,w,h,GL_COLOR_BUFFER_BIT);blit(reconstructed,b.fbo,t.w,t.h,w,h,GL_COLOR_BUFFER_BIT);
        pBindFramebuffer(GL_READ_FRAMEBUFFER,a.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,left.data());
        pBindFramebuffer(GL_READ_FRAMEBUFFER,b.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,right.data());
        comparison_image(left.data(),right.data(),mode,1000+entry.first,w,h);
        double error=0;unsigned bad=0;for(size_t i=0;i<left.size();i++)if(i%4!=3){int delta=abs(int(left[i])-int(right[i]));error+=delta;bad+=delta>8;}
        char line[160];snprintf(line,sizeof(line),"stage %u mean %.5f bad %u of %d\n",entry.first,error/(w*h*3),bad,w*h*3);log(line);
    }
    release(a);release(b);
    char name[100];snprintf(name,sizeof(name),"FF8_geometry_draws_mode%d.txt",mode);FILE*f=fopen(name,"w");
    if(f){unsigned n=0;for(const auto&op:current.ops){
        fprintf(f,"%u target=%u clear=%x mode=%x vertices=%zu shader=%d depth=%d/%x blend=%d/%x/%x viewport=%d,%d,%d,%d\n",n++,op.target,op.clear,op.mode,op.vertices.size(),op.state.program,op.state.depth,op.state.depth_func,op.state.blend,op.state.src_rgb,op.state.dst_rgb,op.state.viewport[0],op.state.viewport[1],op.state.viewport[2],op.state.viewport[3]);
        for(int j=0;j<4;j++){auto&t=op.state.texture[j];if(t.id)fprintf(f," unit%d id=%d snapshot=%u enable=%d filter=%x/%x wrap=%x/%x\n",j,t.id,t.copy?t.copy->id:0,t.enabled,t.parameters.min_filter,t.parameters.mag_filter,t.parameters.wrap_s,t.parameters.wrap_t);}
    }fclose(f);}
}
#ifndef GEO_AUTOTEST
static Surface qa_tiny;
static void qa_native_image(int w,int h){
    if(!test_capture_requested||w<1||h<1)return;
#ifdef GEO_QA_FULL
    // A test build's picture at the size of the frame itself, to judge sharpness.
    const int qw=std::min(w,3840),qh=std::min(h,2160);
#else
    const int qw=640,qh=360;
#endif
    test_capture_requested=false;auto&tiny=qa_tiny;resize(tiny,qw,qh,false);blit(0,tiny.fbo,w,h,qw,qh,GL_COLOR_BUFFER_BIT);
    GLint r,rb,pbo;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&r);glGetIntegerv(GL_READ_BUFFER,&rb);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pbo);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);pBindBuffer(GL_PIXEL_PACK_BUFFER,0);glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    pBindFramebuffer(GL_READ_FRAMEBUFFER,tiny.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);
    std::vector<BYTE> pixels(size_t(qw)*qh*3);glReadPixels(0,0,qw,qh,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
    pBindFramebuffer(GL_READ_FRAMEBUFFER,r);glReadBuffer(rb);glPopClientAttrib();pBindBuffer(GL_PIXEL_PACK_BUFFER,pbo);
    FILE*f=fopen("FF8_geometry_QA.ppm","wb");if(f){fprintf(f,"P6\n%d %d\n255\n",qw,qh);for(int y=qh-1;y>=0;y--)fwrite(pixels.data()+size_t(qw)*3*y,1,size_t(qw)*3,f);fclose(f);}
}
#endif
#include "world_readback.h"
struct WorldParityTimes {
    double replay=0, copy=0, samples=0, flush=0, collect=0;
    unsigned count=0;
};
static WorldParityTimes world_parity_times;
static void capture_native_reference(GLuint source){
    resize(reference_target,width,height,false);
    blit(source,reference_target.fbo,width,height,width,height,GL_COLOR_BUFFER_BIT);
}
static void submit_parity_samples(GLuint native_source=0,WorldParityTimes* times=nullptr,bool native_captured=false){
    const double begin=times?now():0;
    resize(test_target,width,height);
    resize(parity_samples,160,deck_renderer&&deck_output_diagnostics?180+DeckOutputAudit::rows:180,false);
    replay(test_target.fbo,1);
    const double drawn=times?now():0;
    // Normalize both sources to the same offscreen orientation before scaling.
    // At integral downscale ratios, default-FBO vs FBO nearest sampling can
    // pick adjacent source rows at texel-boundary ties on the NVIDIA driver.
    if(!native_captured)capture_native_reference(native_source);
    const double copied=times?now():0;
    blit(reference_target.fbo,parity_samples.fbo,width,height,160,90,GL_COLOR_BUFFER_BIT);
    blit(test_target.fbo,parity_samples.fbo,width,height,160,90,GL_COLOR_BUFFER_BIT,0,0,90);
    if(deck_renderer)deck_output.submit(parity_samples.fbo);
    if(times){
        times->replay+=drawn-begin;times->copy+=copied-drawn;times->samples+=now()-copied;
    }
}
// A lit endpoint reconstructed from this tick can disagree with an entirely
// black native backbuffer. Retain the last displayed image for at most one
// native tick, and only when the accepted scene still matches the new replay.
struct DeckBlackEndpoint {
    unsigned tick=0,held=0;
    int mode=0,w=0,h=0;
    BYTE thumbnail[12*8*3]{};
    bool suspect=false;
    void sample(bool ok,GLenum error,const BYTE* native,const BYTE* reconstructed){
        suspect=false;
        if(!deck_recovery_scene(current.mode)||current.field_movie||current.layout()!=current.mode||current.travel==Frame::Travel::fade||
           current.menu_edge||error){tick=0;return;}
        const bool consecutive=tick&&tick+1==sources&&mode==current.mode&&w==width&&h==height;
        if(!ok&&!consecutive){tick=0;return;}
        int changes[8][3]{};
        unsigned previous_lit=0,current_lit=0;
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<12;++x){
            const unsigned pixel=((5+11*y)*160+7+13*x)*4,i=(y*12+x)*3;
            for(unsigned c=0;c<3;++c){
                if(ok)thumbnail[i+c]=native[pixel+c];
                else changes[(y/4)*4+x/3][c]+=int(thumbnail[i+c])-reconstructed[pixel+c];
            }
            if(!ok){
                previous_lit+=std::max({thumbnail[i],thumbnail[i+1],thumbnail[i+2]})>16;
                current_lit+=std::max({reconstructed[pixel],reconstructed[pixel+1],reconstructed[pixel+2]})>16;
            }
        }
        if(ok){tick=sources;mode=current.mode;w=width;h=height;return;}
        tick=0;
        unsigned delta=0;
        for(const auto& block:changes)for(int component:block)delta+=std::abs(component);
        if(previous_lit<32||current_lit<32||delta>sizeof(thumbnail)*12)return;
        // Dark clear colors can sit above digital black. Require a dim
        // whole frame and a low mean; even a single lit patch disqualifies it.
        unsigned brightness=0;
        for(size_t i=0;i<parity_plane_bytes;i+=4){
            BYTE peak=std::max({native[i],native[i+1],native[i+2]});
            if(peak>16)return;
            brightness+=native[i]+native[i+1]+native[i+2];
        }
        if(brightness>size_t(parity_plane_bytes/4)*3*8)return;
        suspect=true;
    }
};
static DeckBlackEndpoint deck_black;
static bool collect_parity(GLenum submission_error=GL_NO_ERROR,bool queued=false){
    static std::vector<BYTE> samples(parity_storage_bytes);
    BYTE* a=samples.data();
    BYTE* b=a+parity_plane_bytes;
    bool copied=false;
    if(queued){
        const GLenum checkpoint_error=glGetError();
        if(!submission_error)submission_error=checkpoint_error;
        copied=world_readback.copy(a);
    }
    if(!copied){
        ParityReadState guard;
        pBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        ParityReadState::read(parity_samples.fbo,a,parity_read_rows());
    }
    unsigned difference=0,bad=0;
    for(size_t i=0;i<parity_plane_bytes;i+=4)for(unsigned c=0;c<3;++c){
        const int d=std::abs(int(a[i+c])-int(b[i+c]));
        difference+=d;
        bad+=d>8;
    }
    const double error=difference/(160.*90*3);
    GLenum error_code=glGetError();if(submission_error)error_code=submission_error;bool ok=!error_code&&error<0.75&&bad<160*90*3/100;
    if(deck_renderer){
        if(!error_code)deck_output.collect(b+parity_plane_bytes);
        deck_black.sample(ok,error_code,a,b);
    }
    current.infirmary_room=current.mode==1?infirmary::room_id():-1;
    current.infirmary_top=current.infirmary_room>=0?infirmary::camera_top(current.infirmary_room,samples):-1;
    field_blur::prepare(current);
    if(!ok){char line[180];snprintf(line,sizeof(line),"parity rejected: mean %.4f bad %u ops %zu vertices %u GL 0x%x\n",error,bad,current.ops.size(),current.vertex_count,error_code);
        if(parity_fail%30==0||(deck_renderer&&parity_fail<8)){
            log(line);
            if(deck_renderer){
                unsigned native_lit=0,replay_lit=0,native_peak=0,native_sum=0;
                for(size_t i=0;i<parity_plane_bytes;i+=4){
                    const unsigned peak=std::max({a[i],a[i+1],a[i+2]});
                    native_peak=std::max(native_peak,peak);native_sum+=a[i]+a[i+1]+a[i+2];
                    native_lit+=peak>16;
                    replay_lit+=std::max({b[i],b[i+1],b[i+2]})>16;
                }
                snprintf(line,sizeof(line),"Deck rejected endpoint | mode %d | game tick %u | lit pixels native %u replay %u of %zu | native peak %u mean %.2f\n",
                         current.mode,sources,native_lit,replay_lit,size_t(parity_plane_bytes/4),native_peak,native_sum/(160.*90*3));
                log(line);
            }
        }
        #ifdef GEO_AUTOTEST
        static unsigned captures[4]={};int mode=game_mode();
        if(mode>=1&&mode<=3&&current.vertex_count>(mode==3?10000:3000)){unsigned n=++captures[mode];if(n==1||n==30)comparison_image(a,b,mode,n);if(n==30)target_comparisons(mode);}
#endif
    }
    return ok;
}
static bool parity(bool native_captured=false,GLenum capture_error=GL_NO_ERROR){
    submit_parity_samples(0,nullptr,native_captured);
    return collect_parity(capture_error);
}
// The native samples and the wide candidate belong to this same game tick.
// Submit the candidate while the GPU transfers the samples. Only commit it
// after validation, so a rejected frame leaves the game's drawable intact.
static bool present_native_world(GLuint native=0,GLuint output=0){
    submit_parity_samples(native);
    const GLenum submitted=glGetError();
    if(submitted||!world_readback.available()||!world_readback.enqueue()){
        if(!collect_parity(submitted))return false;
        replay(output,1,true);
        return true;
    }
    replay(test_target.fbo,1,true);
    if(!collect_parity(GL_NO_ERROR,true))return false;
    blit(test_target.fbo,output,width,height,width,height,all_buffers());
    if(glGetError()!=GL_NO_ERROR){
        // Some pixel formats cannot receive a packed depth/stencil blit.
        // Present the validated scene directly on that drawable.
        world_readback.cooldown=600;
        replay(output,1,true);
    }
    return true;
}
static void reset_building(){
    building.native_field_target=0;building.field_layout_only=false;
    building.compact_card_view={};
    building.border_repair={};
    building.world_camera_projection=false;
    if(deck_renderer)draw_storage.retire(building,deck_recovery_scene(building.mode));
    building.match_input.reset();
    building.seed_clears.clear();
    building.captured_seed_planes.clear();
    building.depth_texture_for_target.clear();
    building.bones.clear();building.stride_velocity.clear();building.stride_follow={};building.ops.clear();building.framebuffer_for_target.clear();building.valid=true;building.started=false;building.vertex_count=0;building.camera_cut=false;
    for(auto it=building.targets.begin();it!=building.targets.end();){
        if(!it->second.active){release(it->second.seed);it=building.targets.erase(it);}else{it->second.active=false;++it;}}
}
#ifdef GEO_AUTOTEST
static Frame test_older;
#endif
static void publish(){
#ifdef GEO_AUTOTEST
    std::swap(previous,test_older);
#endif
    std::swap(previous,current);std::swap(current,building);reset_building();width=current.w;height=current.h;
}
static unsigned frame_waits=0;
static double requested_wait=0,reclaimed_wait=0;
struct WorldFrameStats {
    unsigned frames=0,draws=0;
    unsigned direct_frames=0,cached_targets=0,cached_arrays=0;
    double intervals=0,capture=0,layout=0,filter=0,swap=0;
};
static WorldFrameStats world_frame_stats;
static unsigned world_original_frames=0;
static double world_original_intervals=0;
static void stats(){static double last=0;static unsigned ps=0,po=0;
    double t=now();if(t-last<5)return;
    std::unique_ptr<FILE,decltype(&fclose)> stream(fopen("FF8_geometry.log","a"),fclose);
    auto write_stats=[&](const char* message){if(stream)fputs(message,stream.get());};
    char line[320];snprintf(line,sizeof(line),
        "source %.2f/s | geometry presents %.2f/s | moved draws %u | parity pass %u fail %u | waits %u | %s\n",
        (sources-ps)/(t-last),(outputs-po)/(t-last),moving_draws,parity_ok,parity_fail,waits,can_present?"geometry":"native");
    write_stats(line);ps=sources;po=outputs;last=t;
    {
        static unsigned reported_foreign=0;
        if(foreign_errors!=reported_foreign){
            snprintf(line,sizeof(line),"GL errors left by the game or driver, cleared: %u\n",foreign_errors);
            write_stats(line);reported_foreign=foreign_errors;
        }
    }
    if(deck_renderer){
        deck_cadence.report(write_stats);
        auto& budget=deck_wait_recovery;
        if(budget.missed_windows||budget.probes||budget.failed_probes){
            snprintf(line,sizeof(line),"Deck idle windows | %u blocked by estimated draw cost | %u lower estimates tested | %u exceeded\n",
                     budget.missed_windows,budget.probes,budget.failed_probes);
            write_stats(line);budget.missed_windows=budget.probes=budget.failed_probes=0;
        }
        deck_output.report(write_stats);
        if(deck_black.held){
            snprintf(line,sizeof(line),"Deck black endpoint | %u single presentations held after native/replay mismatch\n",deck_black.held);
            write_stats(line);deck_black.held=0;
        }
        if(deck_interval.held||deck_interval.changes||deck_interval.failures){
            snprintf(line,sizeof(line),"Deck swap interval | %u changes | %u transient native frames | %u driver failures\n",
                     deck_interval.changes,deck_interval.held,deck_interval.failures);write_stats(line);
            deck_interval.held=deck_interval.changes=deck_interval.failures=0;
        }
    }
    if(world_original_frames){
        snprintf(line,sizeof(line),"Deck world native 4:3 | %.1f FPS | %u travel frames\n",
            world_original_frames/world_original_intervals,world_original_frames);
        write_stats(line);world_original_frames=0;world_original_intervals=0;
    }
    if(world_frame_stats.frames){
        const auto& w=world_frame_stats;
        snprintf(line,sizeof(line),"Deck world native projection: %u of %u travel frames | cached target %u | cached arrays %u\n",
            w.direct_frames,w.frames,w.cached_targets,w.cached_arrays);write_stats(line);
        snprintf(line,sizeof(line),"Deck world native widescreen | %.1f FPS | %.0f commands/frame | capture or projection setup %.2f ms | validation and layout %.2f ms | filter CPU %.2f ms | swap and other %.2f ms | drawable %dx%d\n",
            w.frames/w.intervals,double(w.draws)/w.frames,1000*w.capture/w.frames,1000*w.layout/w.frames,1000*w.filter/w.frames,1000*w.swap/w.frames,width,height);
        write_stats(line);world_frame_stats={};
    }
    if(frame_waits){
        snprintf(line,sizeof(line),"frame limiter %u waits | requested %.3f ms | drawing credited %.3f ms per wait\n",
                 frame_waits,1000*requested_wait/frame_waits,1000*reclaimed_wait/frame_waits);write_stats(line);
        frame_waits=0;requested_wait=reclaimed_wait=0;
    }
      if(registered_after){snprintf(line,sizeof(line),"indexed native battle vertices, prior %u current %u\n",registered_before,registered_after);write_stats(line);}
    snprintf(line,sizeof(line),"native texture filter passes %u | clock deadline presents %u | sleep deadline presents %u\n",baked_passes,clock_presents,sleep_presents);write_stats(line);
    snprintf(line,sizeof(line),"texture content snapshots %u | changed versions %u | cached %zu | storage reused %u\n",texture_copies,texture_updates,texture_cache.size(),reused_storage);write_stats(line);
    snprintf(line,sizeof(line),"matched triangles %u | singular rejects %u | connected triangles held native %u | high resolution scheduler %d\n",matched_candidates,singular_rejects,incoherent_draws,output_timer!=nullptr);write_stats(line);
    snprintf(line,sizeof(line),"shared points %u | repaired conflicts %u | filled vertices %u | world camera %d confidence %.4f points %u | departing triangles %u\n",coherent_nodes,coherent_conflicts,coherent_filled,camera_motion.valid,camera_motion.confidence,camera_motion.points,outgoing_triangles);write_stats(line);
    snprintf(line,sizeof(line),"topology anchors %u | partial anchors %u | corrected references %u\n",topology_anchors,topology_partial,topology_corrected);write_stats(line);
    snprintf(line,sizeof(line),"CPU replay average %.3f ms | SwapBuffers average %.3f ms\n",replay_count?1000*replay_seconds/replay_count:0,presentation_count?1000*presentation_seconds/presentation_count:0);write_stats(line);
    snprintf(line,sizeof(line),"CPU capture/draw %.3f ms (%u draws) | match/frame %.3f ms | parity/frame %.3f ms (%u frames)\n",capture_count?1000*capture_seconds/capture_count:0,capture_count,matching_count?1000*matching_seconds/matching_count:0,matching_count?1000*parity_seconds/matching_count:0,matching_count);write_stats(line);
    if(matching_count){
        const double f=1000./matching_count;const double* m=match_stage_seconds;
        snprintf(line,sizeof(line),"match stages ms/frame | correspondence %.3f | positions %.3f | topology %.3f | coherence %.3f | connectivity %.3f | invalid %.3f | finish %.3f | presentations inside %.3f | prepared %u wait %.3f\n",
            m[0]*f,m[1]*f,m[2]*f,m[3]*f,m[4]*f,m[5]*f,m[6]*f,checkpoint_seconds*f,match_prepared_frames,match_take_seconds*f);
        write_stats(line);
    }
    memset(match_stage_seconds,0,sizeof(match_stage_seconds));checkpoint_seconds=0;match_take_seconds=0;match_prepared_frames=0;
    if(cache_check_stats.parameters||cache_check_stats.targets||cache_check_stats.arrays){
        snprintf(line,sizeof(line),"cache check | texture parameters %u mismatches %u | draw targets %u mismatches %u | client arrays %u mismatches %u | fixed state %u mismatches %u | bindings %u mismatches %u | stencil %u mismatches %u\n",
            cache_check_stats.parameters,cache_check_stats.parameter_mismatches,cache_check_stats.targets,cache_check_stats.target_mismatches,
            cache_check_stats.arrays,cache_check_stats.array_mismatches,cache_check_stats.fixed,cache_check_stats.fixed_mismatches,
            cache_check_stats.bindings,cache_check_stats.binding_mismatches,cache_check_stats.stencil,cache_check_stats.stencil_mismatches);
        write_stats(line);cache_check_stats={};
    }
    if(capture_split.draws){
        const double f=1000./capture_split.draws;
        snprintf(line,sizeof(line),"capture split ms/draw | target %.4f | state %.4f | vertices %.4f | textures %.4f | %u draws\n",
            capture_split.target*f,capture_split.state*f,capture_split.vertices*f,capture_split.textures*f,capture_split.draws);
        write_stats(line);
        if(capture_queries||other_queries){
            snprintf(line,sizeof(line),"driver queries | per captured draw %.1f | outside capture %u\n",
                double(capture_queries)/capture_split.draws,other_queries);
            write_stats(line);
            std::vector<std::pair<unsigned,unsigned>> top(outside_query_names.begin(),outside_query_names.end());
            std::sort(top.begin(),top.end(),[](const auto& x,const auto& y){return x.second>y.second;});
            std::string names="queries by name (8xxxxxxx = in capture) |";
            for(size_t i=0;i<top.size()&&i<28;++i){char item[40];snprintf(item,sizeof(item)," %x:%u",top[i].first,top[i].second);names+=item;}
            names+="\n";write_stats(names.c_str());
            const auto& e=parameter_events;
            snprintf(line,sizeof(line),"texture parameter cache | misses %u | engine restores %u | mod restores all %u / bound %u | frame clears %u | present clears %u | size %zu\n",
                e.misses,e.engine_pop,e.own_pop_all,e.own_pop_erase,e.frame,e.present,parameter_cache.size());
            write_stats(line);parameter_events={};
            std::string masks="engine attribute pushes |";
            for(const auto& m:engine_push_masks){char item[32];snprintf(item,sizeof(item)," %x:%u",m.first,m.second);masks+=item;}
            masks+="\n";write_stats(masks.c_str());engine_push_masks.clear();
            snprintf(line,sizeof(line),"fixed state | full reads %u | forgets %u | clear color %u | clear depth %u | depth range %u | line width %u | blend color %u\n",
                fixed_full_reads,fixed_forgets[0],fixed_forgets[1],fixed_forgets[2],fixed_forgets[3],fixed_forgets[4],fixed_forgets[5]);
            write_stats(line);fixed_full_reads=0;memset(fixed_forgets,0,sizeof(fixed_forgets));
        }
        outside_query_names.clear();
        capture_split={};capture_queries=other_queries=0;
    }
    capture_seconds=matching_seconds=parity_seconds=0;capture_count=matching_count=0;
    if(world_parity_times.count){
        const double factor=1000./world_parity_times.count;
        snprintf(line,sizeof(line),"world parity ms | replay %.3f | native blit %.3f | downsample %.3f | flush %.3f | collect %.3f | frames %u\n",
            world_parity_times.replay*factor,world_parity_times.copy*factor,world_parity_times.samples*factor,
            world_parity_times.flush*factor,world_parity_times.collect*factor,world_parity_times.count);
        write_stats(line);world_parity_times={};world_readback.report(write_stats);
    }
    replay_seconds=presentation_seconds=0;replay_count=presentation_count=0;
}
// The guest mode word is shared by the encounter effect and active combat.
// The installed main-loop callback (game object + B40) distinguishes them.
static int game_mode(){
    if(!engine)return -1;const unsigned guest=engine_layout->mode;
    auto entry=(const unsigned*)((BYTE*)engine+engine_layout->guest_pages+(guest>>12)*4);
    if(!readable(entry,4))return -1;const void*p=(const void*)(uintptr_t)(*entry+(guest&4095));
    if(!readable(p,2))return -1;unsigned short value;memcpy(&value,p,2);
#ifdef GEO_NATIVE_CAPTURE
    // The encounter effect shares guest mode 3 with combat even at 4:3.
    // Only that ambiguous word needs an extra lookup on the native 4:3 path.
    if(display_settings.wide||((display_settings.fps||display_settings.engine)&&value==3)){
        uint32_t obj=0,loop=0;
        if(native_pose::fetch(engine_layout->main_object,&obj,4)&&obj&&obj<0x10000000&&
           native_pose::fetch(obj+0xb40,&loop,4)&&loop==engine_layout->encounter_loop)return encounter_transition;
    }
#endif
    return value;
}
#ifdef GEO_NATIVE_CAPTURE
#include "engine_rate.h"
// What a spell's own code draws (flames, sparks, rings of light) is laid out once per tick of the
// battle, already in screen positions. The frames in between show each of those pieces part of the
// way from where the tick before left it. The pieces come from the engine's own draw list
// (engine_battle.h); the driver hands them on as triangles in an order of its own, so each is found
// again by its corners.
namespace battle_fx {
struct Unit {uint64_t sig=0,kind=0,hash=0;unsigned corners=0;float cx=0,cy=0,w=0,size=0;bool taken=false;Corner v[4];};
struct Piece {uint64_t sig=0,kind=0,hash=0;BYTE corners=0,count=0,corner[6]{};std::pair<uint32_t,uint32_t> at[6],lead[4];};
static std::vector<Unit> kept;static std::unordered_map<uint64_t,std::vector<uint32_t>> kept_by_sig,kept_by_kind;
static unsigned kept_serial=0,pairs_serial=0;static bool kept_valid=false;
static std::unordered_map<uint64_t,uint32_t> pairs;
static std::vector<Piece> pieces;
static unsigned stat_pieces=0,stat_paired=0,stat_loose=0,stat_lost=0,stat_frames=0,stat_held=0,stat_joined=0;
static inline uint64_t mix(uint64_t h,const void* data,size_t bytes){
    const uint32_t* w=(const uint32_t*)data;uint32_t a=(uint32_t)h,b=(uint32_t)(h>>32);
    for(size_t i=0;i<bytes/4;++i){a=(a^w[i])*0x9e3779b1u;a=(a<<13)|(a>>19);b=(b+w[i])*0x85ebca6bu;b=(b<<17)|(b>>15);}
    return (uint64_t(b^(a>>7))<<32)|(a^(b<<3));
}
static void reset(){kept.clear();kept_by_sig.clear();kept_by_kind.clear();pairs.clear();moves.clear();kept_valid=false;}
// A triangle's corners in the list's units, in a fixed order.
static uint64_t corners_key(const int32_t (*points)[2]){
    int32_t sorted[3][2];memcpy(sorted,points,sizeof(sorted));
    auto less=[](const int32_t* a,const int32_t* b){return a[0]<b[0]||(a[0]==b[0]&&a[1]<b[1]);};
    for(int i=0;i<2;++i)for(int j=0;j<2-i;++j)if(less(sorted[j+1],sorted[j])){std::swap(sorted[j][0],sorted[j+1][0]);std::swap(sorted[j][1],sorted[j+1][1]);}
    return mix(0x51ed270b3f6a11ull,sorted,sizeof(sorted))|1;
}
static bool fill(Unit& u,const Piece& piece,const std::vector<Op>& ops){
    u.sig=piece.sig;u.kind=piece.kind;u.hash=piece.hash;u.corners=piece.corners;u.cx=u.cy=u.w=0;u.taken=false;
    float l=1e30f,r=-1e30f,t=1e30f,b=-1e30f;
    for(unsigned q=0;q<piece.corners;++q){
        const Vertex& v=ops[piece.lead[q].first].vertices[piece.lead[q].second];
        memcpy(u.v[q].p,v.p,16);memcpy(u.v[q].c,v.c,16);u.cx+=v.p[0];u.cy+=v.p[1];u.w+=v.p[3];
        l=std::min(l,v.p[0]);r=std::max(r,v.p[0]);t=std::min(t,v.p[1]);b=std::max(b,v.p[1]);
        if(!(v.p[3]>0))return false;
    }
    u.cx/=piece.corners;u.cy/=piece.corners;u.w/=piece.corners;u.size=std::max(r-l,b-t);
    // The console refused faces this large; they are collapsed later and have no place in between.
    return r-l<=2046&&b-t<=1022;
}
static void move(const Piece& piece,const Unit& from,const std::vector<Op>& ops,float alpha){
    for(unsigned n=0;n<piece.count;++n){
        const unsigned q=piece.corner[n];
        const Vertex& v=ops[piece.lead[q].first].vertices[piece.lead[q].second];
        Move m{piece.at[n].first,piece.at[n].second,{}};
        for(int i=0;i<4;++i){m.to.p[i]=from.v[q].p[i]+(v.p[i]-from.v[q].p[i])*alpha;m.to.c[i]=from.v[q].c[i]+(v.c[i]-from.v[q].c[i])*alpha;}
        moves.push_back(m);
    }
}
// Pairs this tick's pieces with the last tick's: first those drawn from the same part of the same
// sheet, then what is left by sheet alone (a flame that moved on to its next drawing).
static void pair_up(const std::vector<Op>& ops){
    pairs.clear();
    static std::vector<Unit> now;static std::vector<BYTE> sound,done;
    now.resize(pieces.size());sound.resize(pieces.size());done.assign(pieces.size(),0);
    for(size_t n=0;n<pieces.size();++n)sound[n]=fill(now[n],pieces[n],ops);
    static std::unordered_map<uint64_t,std::vector<uint32_t>> groups;
    static std::vector<int> near_kept,near_now;static std::vector<float> reach;static std::vector<uint32_t> before;
    size_t budget=600000;
    for(int pass=0;pass<2;++pass){
        const auto& table=pass?kept_by_kind:kept_by_sig;
        for(auto& g:groups)g.second.clear();
        for(uint32_t n=0;n<pieces.size();++n)if(sound[n]&&!done[n]){const uint64_t key=pass?pieces[n].kind:pieces[n].sig;if(table.count(key))groups[key].push_back(n);}
        for(const auto& g:groups){
            if(g.second.empty())continue;
            const auto& after=g.second;
            before.clear();for(uint32_t a:table.find(g.first)->second)if(!kept[a].taken)before.push_back(a);
            if(before.empty())continue;
            if(before.size()*after.size()>budget)continue;
            budget-=before.size()*after.size();
            near_kept.assign(after.size(),-1);near_now.assign(before.size(),-1);reach.assign(before.size(),1e30f);
            for(size_t j=0;j<after.size();++j){
                const Unit& u=now[after[j]];float best=1e30f;
                for(size_t a=0;a<before.size();++a){
                    const Unit& k=kept[before[a]];
                    // Apart on screen, plus apart in depth: two flames of one cloud, one before the
                    // model and one behind it, are not the same flame.
                    const float depth=std::abs(k.w-u.w)/std::max(k.w,u.w);
                    const float d=std::max(std::abs(k.cx-u.cx),std::abs(k.cy-u.cy))+300.f*depth;
                    if(d<best){best=d;near_kept[j]=(int)a;}
                    if(d<reach[a]){reach[a]=d;near_now[a]=(int)j;}
                }
            }
            const float limit=pass?40.f:before.size()==1&&after.size()==1?160.f:64.f;
            for(size_t j=0;j<after.size();++j){
                const int a=near_kept[j];if(a<0||near_now[a]!=(int)j||reach[a]>limit)continue;
                Unit& k=kept[before[a]];const Unit& u=now[after[j]];
                if(k.corners!=u.corners||k.size>1.6f*u.size+4||u.size>1.6f*k.size+4)continue;
                bool same=true,good=true;
                for(unsigned q=0;q<u.corners&&good;++q){
                    if(memcmp(&k.v[q],&u.v[q],sizeof(Corner)))same=false;
                    if(std::abs(k.v[q].p[0]-u.v[q].p[0])>2*limit||std::abs(k.v[q].p[1]-u.v[q].p[1])>2*limit)good=false;
                    if(k.v[q].p[3]>1.5f*u.v[q].p[3]||u.v[q].p[3]>1.5f*k.v[q].p[3])good=false;
                }
                if(!good)continue;
                k.taken=true;done[after[j]]=1;
                if(same)continue;
                pairs[u.hash]=before[a];++(pass?stat_loose:stat_paired);
            }
        }
    }
    if(pairs.empty())return;
    // Pieces that share an edge are one surface: a wave, a sheet of ice, a fan of light. Every
    // corner of it must go to one place, or the surface opens along the seam. Each piece with a
    // pair says where the corner comes from; the pieces that disagree with their neighbours lose
    // their say, and they and the pieces with no pair (new in view this tick) are carried by the
    // rest. A surface too much in doubt keeps the engine's own step, whole. Pieces that only
    // touch at one corner are not a surface, and each goes its own way.
    struct Joint {uint64_t key;uint32_t piece,corner,root;};
    struct Edge {uint64_t a,b;uint32_t piece;};
    enum : BYTE {loose,paired,still,dropped};
    static std::vector<Joint> joints;static std::vector<Edge> edges;static std::vector<uint32_t> parent,out,tally;
    static std::vector<BYTE> state,hold,known;static std::vector<float> lean,drift,step,travel;static std::vector<int32_t> made;
    const uint32_t count=(uint32_t)pieces.size();
    auto corner_of=[&](uint32_t n,unsigned q)->const Vertex&{return ops[pieces[n].lead[q].first].vertices[pieces[n].lead[q].second];};
    auto root=[&](uint32_t n){while(parent[n]!=n)n=parent[n]=parent[parent[n]];return n;};
    joints.clear();edges.clear();out.clear();parent.resize(count);state.resize(count);
    for(uint32_t n=0;n<count;++n){
        parent[n]=n;
        // still: it stands where it stood, or cannot be placed in between.
        state[n]=pairs.count(pieces[n].hash)?paired:done[n]||!sound[n]?still:loose;
        const unsigned corners=std::min<unsigned>(pieces[n].corners,4);uint64_t key[4]{};
        for(unsigned q=0;q<corners;++q){
            const Vertex& v=corner_of(n,q);
            key[q]=(uint64_t(uint32_t(lroundf(v.p[0]*4)))<<32)|uint32_t(lroundf(v.p[1]*4));
            joints.push_back({key[q],n,q,0});
        }
        for(unsigned i=0;i<corners;++i)for(unsigned j=i+1;j<corners;++j)
            if(key[i]!=key[j])edges.push_back({std::min(key[i],key[j]),std::max(key[i],key[j]),n});
    }
    std::sort(edges.begin(),edges.end(),[](const Edge& x,const Edge& y){return x.a<y.a||(x.a==y.a&&x.b<y.b);});
    for(size_t e=1;e<edges.size();++e)if(edges[e].a==edges[e-1].a&&edges[e].b==edges[e-1].b)parent[root(edges[e].piece)]=root(edges[e-1].piece);
    for(Joint& j:joints)j.root=root(j.piece);
    std::sort(joints.begin(),joints.end(),[](const Joint& x,const Joint& y){return x.root<y.root||(x.root==y.root&&x.key<y.key);});
    auto each_corner=[&](auto&& body){
        for(size_t first=0;first<joints.size();){
            size_t last=first+1;while(last<joints.size()&&joints[last].root==joints[first].root&&joints[last].key==joints[first].key)++last;
            body(first,last);first=last;
        }
    };
    // How far back the corner was a tick ago, by this piece's account.
    auto vote=[&](const Joint& j,float* d){
        const uint32_t n=j.piece;
        if(state[n]==still){d[0]=d[1]=0;return true;}
        if(state[n]!=paired)return false;
        const float* at=corner_of(n,j.corner).p;
        const float* from=kept[pairs.find(pieces[n].hash)->second].v[j.corner].p;
        d[0]=from[0]-at[0];d[1]=from[1]-at[1];return true;
    };
    auto apart=[](const float* a,const float* b){return std::abs(a[0]-b[0])>.3f||std::abs(a[1]-b[1])>.3f;};
    each_corner([&](size_t first,size_t last){
        if(last-first<2)return;
        static std::vector<std::array<float,2>> said;static std::vector<uint32_t> who;said.clear();who.clear();
        for(size_t j=first;j<last;++j){std::array<float,2> d;if(vote(joints[j],d.data())){said.push_back(d);who.push_back(joints[j].piece);}}
        if(said.size()<2)return;
        size_t best=0,with=0;
        for(size_t i=0;i<said.size();++i){
            size_t agree=0;for(size_t k=0;k<said.size();++k)agree+=!apart(said[i].data(),said[k].data());
            if(agree>with){with=agree;best=i;}
        }
        if(with==said.size())return;
        const bool carried=with*2>said.size();
        for(size_t i=0;i<said.size();++i)if(!carried||apart(said[best].data(),said[i].data()))out.push_back(who[i]);
    });
    hold.assign(count,0);
    for(uint32_t n:out){if(sound[n])state[n]=dropped;else hold[root(n)]=1;}
    known.assign(joints.size(),0);step.assign(joints.size()*2,0);lean.assign(size_t(count)*3,0);drift.assign(size_t(count)*3,0);tally.assign(size_t(count)*2,0);
    each_corner([&](size_t first,size_t last){
        const uint32_t r=joints[first].root;++tally[size_t(r)*2+1];
        float d[2];bool have=false;
        for(size_t j=first;j<last&&!have;++j)have=vote(joints[j],d);
        if(!have)return;
        ++tally[size_t(r)*2];
        float* sum=&drift[size_t(r)*3];sum[0]+=d[0];sum[1]+=d[1];sum[2]+=1;
        for(size_t j=first;j<last;++j){
            known[j]=1;step[j*2]=d[0];step[j*2+1]=d[1];
            float* l=&lean[size_t(joints[j].piece)*3];l[0]+=d[0];l[1]+=d[1];l[2]+=1;
        }
    });
    // A corner nobody speaks for goes the way its own pieces' other corners go, or, with none, the way the surface goes.
    each_corner([&](size_t first,size_t last){
        const uint32_t r=joints[first].root;
        if(known[first]||hold[r])return;
        float d[3]{};
        for(size_t j=first;j<last;++j){const float* l=&lean[size_t(joints[j].piece)*3];if(l[2]>0){d[0]+=l[0]/l[2];d[1]+=l[1]/l[2];d[2]+=1;}}
        if(!(d[2]>0))memcpy(d,&drift[size_t(r)*3],sizeof(d));
        if(!(d[2]>0))return;
        for(size_t j=first;j<last;++j){step[j*2]=d[0]/d[2];step[j*2+1]=d[1]/d[2];}
    });
    for(uint32_t r=0;r<count;++r)if(tally[size_t(r)*2]*2<tally[size_t(r)*2+1])hold[r]=1;
    travel.assign(count,0);
    for(size_t j=0;j<joints.size();++j)travel[joints[j].piece]=std::max({travel[joints[j].piece],std::abs(step[j*2]),std::abs(step[j*2+1])});
    for(uint32_t n=0;n<count;++n){
        // What is dropped or held loses its pair; what is carried gets its place of a tick ago below.
        if((hold[root(n)]||state[n]==dropped)&&pairs.erase(pieces[n].hash)&&hold[root(n)])++stat_held;
    }
    made.assign(count,-1);
    for(size_t j=0;j<joints.size();++j){
        const uint32_t n=joints[j].piece;
        if((state[n]!=loose&&state[n]!=dropped)||hold[joints[j].root]||travel[n]<.01f)continue;
        if(made[n]<0){made[n]=(int32_t)kept.size();kept.push_back(now[n]);pairs[pieces[n].hash]=(uint32_t)made[n];++stat_joined;}
        Corner& c=kept[made[n]].v[joints[j].corner];c.p[0]+=step[j*2];c.p[1]+=step[j*2+1];
    }
}
template<class Canvas>
static void frame(const std::vector<Op>& ops,size_t begin,size_t end,int phase,bool first,unsigned serial,bool blending,Canvas canvas){
    moves.clear();pieces.clear();
    const auto& listed=engine_rate::battle::listed;
    const bool live=blending&&engine_rate::battle::listed_set&&!listed.empty();
    if(phase==4){kept.clear();kept_by_sig.clear();kept_by_kind.clear();kept_valid=live;kept_serial=serial;}
    if(!live){if(first)pairs.clear();return;}
    // Every triangle of the pass, by its corners. The list's units are a quarter of a canvas pixel,
    // from an origin the engine moves (24 rows down in most battles; a quake shifts it).
    static std::vector<std::pair<uint32_t,uint32_t>> triangles;static std::vector<uint64_t> keys;static std::vector<uint32_t> table;static std::vector<BYTE> used;
    static std::vector<std::array<int32_t,6>> corners;
    static int32_t origin[2]={0,96};
    triangles.clear();corners.clear();
    for(size_t i=begin;i<end;++i){
        const Op& op=ops[i];if(op.clear||op.mode!=GL_TRIANGLES||!canvas(op))continue;
        for(size_t t=0;t+2<op.vertices.size();t+=3){
            std::array<int32_t,6> points;
            for(int c=0;c<3;++c){points[c*2]=(int32_t)lroundf(op.vertices[t+c].p[0]*4);points[c*2+1]=(int32_t)lroundf(op.vertices[t+c].p[1]*4);}
            triangles.push_back({(uint32_t)i,(uint32_t)t});corners.push_back(points);
        }
    }
    size_t slots=64;while(slots<triangles.size()*2)slots*=2;
    keys.resize(triangles.size());
    auto find=[&](uint64_t key){
        for(size_t at=key&(slots-1);table[at];at=(at+1)&(slots-1)){const uint32_t n=table[at]-1;if(keys[n]==key&&!used[n]){used[n]=1;return (int)n;}}
        return -1;
    };
    unsigned lost=0;
    for(int attempt=0;attempt<2;++attempt){
        if(attempt){
            // Too few found: the origin moved. The shape of a triangle does not depend on it, so
            // the first pieces vote for where it is now.
            static std::vector<std::pair<std::array<int32_t,2>,unsigned>> votes;votes.clear();
            auto shape=[](const int32_t (*points)[2],int32_t* low){
                low[0]=std::min({points[0][0],points[1][0],points[2][0]});low[1]=std::min({points[0][1],points[1][1],points[2][1]});
                int32_t moved[3][2];for(int c=0;c<3;++c){moved[c][0]=points[c][0]-low[0];moved[c][1]=points[c][1]-low[1];}
                return corners_key(moved);
            };
            static std::vector<int32_t> lows;lows.resize(triangles.size()*2);
            for(uint32_t n=0;n<triangles.size();++n){
                int32_t points[3][2];for(int c=0;c<3;++c){points[c][0]=corners[n][c*2];points[c][1]=corners[n][c*2+1];}
                keys[n]=shape(points,&lows[n*2]);
            }
            table.assign(slots,0);
            for(uint32_t n=0;n<triangles.size();++n){size_t at=keys[n]&(slots-1);while(table[at])at=(at+1)&(slots-1);table[at]=n+1;}
            unsigned asked=0;
            for(const auto& l:listed){
                if(asked>=64)break;
                int32_t points[3][2],low[2];for(int c=0;c<3;++c){points[c][0]=l.xy[c][0];points[c][1]=l.xy[c][1];}
                if(points[0][0]==points[1][0]&&points[0][1]==points[1][1])continue;
                ++asked;
                const uint64_t key=shape(points,low);
                for(size_t at=key&(slots-1);table[at];at=(at+1)&(slots-1)){
                    const uint32_t n=table[at]-1;if(keys[n]!=key)continue;
                    const std::array<int32_t,2> offset={lows[n*2]-low[0],lows[n*2+1]-low[1]};
                    bool known=false;for(auto& v:votes)if(v.first==offset){++v.second;known=true;break;}
                    if(!known&&votes.size()<256)votes.push_back({offset,1});
                }
            }
            const std::pair<std::array<int32_t,2>,unsigned>* best=nullptr;
            for(const auto& v:votes)if(!best||v.second>best->second)best=&v;
            if(!best||best->second<3||best->second*3<asked||(best->first[0]==origin[0]&&best->first[1]==origin[1]))break;
            origin[0]=best->first[0];origin[1]=best->first[1];
        }
        for(uint32_t n=0;n<triangles.size();++n){
            int32_t points[3][2];for(int c=0;c<3;++c){points[c][0]=corners[n][c*2]-origin[0];points[c][1]=corners[n][c*2+1]-origin[1];}
            keys[n]=corners_key(points);
        }
        table.assign(slots,0);used.assign(triangles.size(),0);
        for(uint32_t n=0;n<triangles.size();++n){size_t at=keys[n]&(slots-1);while(table[at])at=(at+1)&(slots-1);table[at]=n+1;}
        pieces.clear();lost=0;
        for(const auto& l:listed){
            Piece piece;piece.corners=l.corners;bool whole=true;
            for(unsigned face=0;face+3<=l.corners&&whole;++face){
                int32_t points[3][2];for(int c=0;c<3;++c){points[c][0]=l.xy[face+c][0];points[c][1]=l.xy[face+c][1];}
                const int n=find(corners_key(points));
                if(n<0){whole=false;break;}
                for(int c=0;c<3;++c){
                    const int32_t x=corners[n][c*2]-origin[0],y=corners[n][c*2+1]-origin[1];
                    int corner=-1;for(unsigned q=face;q<face+3;++q)if(l.xy[q][0]==x&&l.xy[q][1]==y){corner=(int)q;break;}
                    if(corner<0){whole=false;break;}
                    piece.at[piece.count]={triangles[n].first,triangles[n].second+c};piece.corner[piece.count++]=(BYTE)corner;
                }
            }
            if(!whole){++lost;continue;}
            unsigned seen=0;
            for(unsigned n=0;n<piece.count;++n)if(!(seen&(1u<<piece.corner[n]))){seen|=1u<<piece.corner[n];piece.lead[piece.corner[n]]=piece.at[n];}
            if(seen!=(1u<<piece.corners)-1){++lost;continue;}
            const Op& op=ops[piece.at[0].first];
            if(WideView::hud_vertex(op.vertices[piece.at[0].second]))continue;
            const uint32_t key[5]={(uint32_t)op.state.texture[0].id,(uint32_t)op.state.blend,(uint32_t)op.state.src_rgb,(uint32_t)op.state.dst_rgb,(uint32_t)l.code};
            piece.kind=mix(0x9ae16a3b2f90404full,key,sizeof(key));
            uint64_t sig=piece.kind,hash;
            for(unsigned q=0;q<piece.corners;++q)sig=mix(sig,ops[piece.lead[q].first].vertices[piece.lead[q].second].uv[0],8);
            hash=sig;
            for(unsigned q=0;q<piece.corners;++q){const Vertex& v=ops[piece.lead[q].first].vertices[piece.lead[q].second];hash=mix(hash,v.p,16);hash=mix(hash,v.c,16);}
            piece.sig=sig;piece.hash=hash;pieces.push_back(piece);
        }
        if(lost*8<=listed.size())break;
    }
    stat_lost+=lost;
    // Corners that find no triangle mean the two do not line up here: leave the tick as it is.
    if(lost*8>listed.size()){pieces.clear();if(first)pairs.clear();if(phase==4)kept_valid=false;return;}
    if(first){
        ++stat_frames;stat_pieces+=(unsigned)pieces.size();
        pairs_serial=serial;
        if(kept_valid&&kept_serial+1==serial&&!kept.empty())pair_up(ops);else pairs.clear();
    }
    if(phase==4){
        for(const Piece& piece:pieces){
            Unit u;if(!fill(u,piece,ops))continue;
            kept_by_sig[u.sig].push_back((uint32_t)kept.size());kept_by_kind[u.kind].push_back((uint32_t)kept.size());kept.push_back(u);
        }
        return;
    }
    if(pairs_serial!=serial||pairs.empty())return;
    for(const Piece& piece:pieces){
        const auto found=pairs.find(piece.hash);
        if(found!=pairs.end())move(piece,kept[found->second],ops,phase/4.f);
    }
}
}
#endif
static Surface encounter_native;
static bool engine_rate_stats=false;
static double battle_fx_time=0,battle_fx_worst=0;
static Surface encounter_background;
static GLuint encounter_feedback=0;
static const Op* final_surface_copy(const Frame& f,WideView::Bounds* footprint=nullptr){
    if(!f.valid)return nullptr;
    for(auto it=f.ops.rbegin();it!=f.ops.rend();++it){
        if(it->target)continue;
        if(it->clear||it->mode!=GL_TRIANGLES||it->vertices.size()!=6)return nullptr;
        const auto tex=it->state.texture[0].id;
        if(!tex||!f.targets.count(tex)||!WideView::uses_texture(it->state))return nullptr;
        WideView::Bounds bounds;
        if(!WideView::flat_rect(it->vertices.data(),bounds))return nullptr;
        for(int i=0;i<16;++i){
            const float identity=(i%5==0)?1.f:0.f;
            if(std::abs(it->state.projection[i]-identity)>.0001f||
               std::abs(it->state.model[i]-identity)>.0001f)return nullptr;
        }
        unsigned corners=0;
        for(const auto& v:it->vertices){
            const float u=v.uv[0][0],t=v.uv[0][1];
            if(v.p[3]!=1||std::min(std::abs(u),std::abs(u-1.f))>.005f||
               std::min(std::abs(t),std::abs(t-1.f))>.005f)return nullptr;
            corners|=1u<<((u>.5f?1:0)+(t>.5f?2:0));
        }
        if(corners!=15)return nullptr;
        if(footprint)*footprint=bounds;
        return &*it;
    }
    return nullptr;
}
#include "card_transition.h"
// Draw only the margins of the black title. Its logo, letters and menu use
// the normal proportional blit. The caller owns the OpenGL state guard.
static void draw_title_fire(GLuint target,const std::array<int,4>& src,
                            int w,int h,int dx,int dy,int dw,int dh){
    using namespace retro_display;
    if(!prepare(false,Stage::title_fire))return;
    auto& patch=title_fire_surface;
    TargetState state(target,true);
    constexpr int width=616,art_rows=568;
    pActiveTexture(GL_TEXTURE0);
    if(!patch.w){
        static const BYTE wings[]={
#embed "titleart/black-title-wings.rgb"
        };
        static_assert(sizeof(wings)==width*art_rows*3);
        PixelTransferGuard transfer;
        allocate(patch,width,art_rows+1);
        glBindTexture(GL_TEXTURE_2D,patch.color);
        real_tex_subimage(GL_TEXTURE_2D,0,0,0,width,art_rows,GL_RGB,GL_UNSIGNED_BYTE,wings);
    }
    // Reserve one row for the native background and the emblem's white
    // highlight. Both wings follow this frame's fade without a CPU readback.
    pBindFramebuffer(GL_READ_FRAMEBUFFER,encounter_native.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,patch.fbo);glDrawBuffer(GL_COLOR_ATTACHMENT0);
    auto sample=[&](int native_x,int native_y,int column){
        const auto [sx,sy,sw,sh]=src;
        int x=sx+sw*native_x/640,y=sy+sh-1-sh*native_y/480;
        pBlitFramebuffer(x,y,x+1,y+1,column,art_rows,column+1,art_rows+1,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    };
    sample(8,150,0);sample(320,70,1);
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
    GLint sampler=0;
    if(pipeline.bind_sampler){glGetIntegerv(GL_SAMPLER_BINDING,&sampler);pipeline.bind_sampler(0,0);}
    glBindTexture(GL_TEXTURE_2D,patch.color);
    fullscreen_draw_state(0,0,w,h);
    pUseProgram(title_fire_pipeline.program);
    const GLfloat extent[]={float(dw),float(dh)},origin[]={float(dx),float(dy)};
    const GLfloat atlas[]={float(patch.w),float(patch.h)};
    pUniform2fv(title_fire_pipeline.grid,1,atlas);
    pUniform2fv(title_fire_pipeline.size,1,extent);pUniform2fv(title_fire_pipeline.response,1,origin);
    glEnable(GL_BLEND);pBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glEnable(GL_SCISSOR_TEST);
    const int inset=int(std::ceil(dw*48./640));
    const int y=dy+int(std::floor(dh*(480-306)/480.));
    const int rows=dy+int(std::ceil(dh*(480-16)/480.))-y;
    glScissor(0,y,dx+inset,rows);fullscreen_triangle();
    glScissor(dx+dw-inset,y,w-(dx+dw-inset),rows);fullscreen_triangle();
    if(pipeline.bind_sampler)pipeline.bind_sampler(0,sampler);
}
// When a scene changes, parity or the next interpolation pair may not be
// available yet. Scale this swap's actual image, never an old parity sample.
static bool present_native_layout(const Frame& f,const WideView& v,GLuint target=0,bool transient_3d=false){
    const bool field=f.layout()==1;
    const bool results=f.mode==after_battle_mode;
    if(results&&!v.menu)return false;
    if(!transient_3d&&!v.menu&&!v.outer_width&&!f.menu_edge&&f.travel==Frame::Travel::none)return false;
    if(!v.menu&&!gameplay_layout(f.layout()))return false;
    const int w=f.w,h=f.h;if(w<=0||h<=0)return false;
    // A menu laid out for the wide picture is drawn again from its own
    // draws: the native 4:3 image cannot be rearranged after the fact.
    if(v.menu&&v.menu_stretch>1&&f.valid&&&f==&current){replay(target,1,true);return true;}
    Guard guard(Frame{});
    resize(encounter_native,w,h,false);
    blit(target,encounter_native.fbo,w,h,w,h,GL_COLOR_BUFFER_BIT);
    const int native_width=std::min(w,int(std::lround(h*4./3)));
    const int native_height=std::min(h,int(std::lround(w*3./4)));
    std::array<int,4> source={(w-native_width)/2,(h-native_height)/2,native_width,native_height};
    if(results)source=v.result_viewport;
    else if(f.opening!=Frame::Opening::none&&v.menu_composite(f.ops.back())){
        const auto* vp=f.ops.back().state.viewport;
        if(vp[0]>=0&&vp[1]>=0&&vp[0]+vp[2]<=w&&vp[1]+vp[3]<=h)
            std::copy_n(vp,4,source.begin());
    }
    else if(field&&!v.menu&&native_width<w&&field_blur::preferred&&display_settings.field_sides){
        // The engine rounds its 4:3 viewport independently of our fit. On an
        // 800-line display the left coordinate can differ by one black pixel.
        WideView::Bounds ndc;
        const auto* copy=final_surface_copy(f,&ndc);
        if(copy&&v.menu_composite(*copy)&&ndc.l==-1&&ndc.r==1&&ndc.t==-1&&ndc.b==1){
            const auto* vp=copy->state.viewport;
            if(vp[0]>=0&&vp[0]+vp[2]<=w&&vp[1]==0&&vp[3]==h)
                std::copy_n(vp,4,source.begin());
        }
    }
    const int sx=source[0],sy=source[1],sw=source[2],sh=source[3];
    const int lines=f.layout()==3?432:448;
    const int dh=v.outer_height?v.outer_height:int(std::lround(sh*480./lines));
    const bool native_sides=(transient_3d||(f.travel!=Frame::Travel::none&&f.layout()==2))&&!v.full_map;
    const int natural_width=std::min(w,int(std::lround(sw*480./lines)));
    const int dw=native_sides?natural_width:(v.outer_width?v.outer_width:(field?natural_width:w));
    const int dx=(w-dw)/2,dy=v.menu?v.menu_y:(h-dh)/2;
    glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);glDrawBuffer(target?GL_COLOR_ATTACHMENT0:GL_BACK);
    glClearColor(0,0,0,1);real_clear(GL_COLOR_BUFFER_BIT);
    pBindFramebuffer(GL_READ_FRAMEBUFFER,encounter_native.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);
    pBlitFramebuffer(sx,sy,sx+sw,sy+sh,dx,dy,dx+dw,dy+dh,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    if(f.opening==Frame::Opening::white_title&&dx>0){
        // Continue the actual edge pixels, including fades, without changing
        // the logo's aspect ratio or the user's chosen display filter.
        pBlitFramebuffer(sx+1,sy,sx+2,sy+sh,0,dy,dx,dy+dh,GL_COLOR_BUFFER_BIT,GL_LINEAR);
        pBlitFramebuffer(sx+sw-2,sy,sx+sw-1,sy+sh,dx+dw,dy,w,dy+dh,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    }
    if(f.opening==Frame::Opening::black_title&&dx>0)
        draw_title_fire(target,source,w,h,dx,dy,dw,dh);
    if(native_sides&&display_settings.field_sides)field_blur::draw_margins(f,target,dw);
    else if(field&&display_settings.field_sides){
        if(field_blur::preferred)field_blur::draw_margins(f,target,dw);
        else draw_field_sides(f,target,v);
    }
    return true;
}
static bool present_encounter(int w,int h,int lines){
    const int native_width=int(std::lround(h*4./3.));
    if(w<=native_width+2||h<1)return false;
    auto&native=encounter_native;
    resize(native,w,h,false);
    blit(0,native.fbo,w,h,w,h,GL_COLOR_BUFFER_BIT);
    const auto& ops=current.ops;
    // The feedback pass, any number of full-screen filter passes (the flash of a world map
    // encounter adds a tinted quad on top of one), the output.
    const size_t n=ops.size();
    bool known=current.valid&&n>=6&&ops[0].target&&ops[0].clear&&
        !(ops[0].clear&GL_COLOR_BUFFER_BIT)&&ops[1].target==ops[0].target&&
        // The flash at its peak clears the feedback whole instead of drawing into it.
        (ops[1].clear?(ops[1].clear&GL_COLOR_BUFFER_BIT)!=0:ops[1].state.blend&&ops[1].state.dst_rgb==GL_ONE)&&ops[n-2].target==0&&
        ops[n-2].clear==GL_COLOR_BUFFER_BIT&&ops[n-1].target==0&&ops[n-1].mode==GL_TRIANGLES&&
        ops[n-1].vertices.size()==6&&current.w==w&&current.h==h;
    GLuint pass=0;
    for(size_t i=2;known&&i+2<n;++i){
        const Op& op=ops[i];
        if(op.clear){known=op.target&&op.target!=ops[0].target&&op.target!=pass&&i+3<n&&!ops[i+1].clear;pass=op.target;}
        else known=pass&&op.target==pass&&op.mode==GL_TRIANGLES&&op.vertices.size()==6;
    }
    if(engine_rate_stats&&!known){static int said=0;if(said<6){++said;char line[400];int at=snprintf(line,sizeof(line),"encounter sequence not recognised, %zu operations:",ops.size());
        for(size_t i=0;i<ops.size()&&i<14&&at<360;++i)at+=snprintf(line+at,sizeof(line)-at," [t%u c%x m%x v%zu b%d d%x]",ops[i].target,ops[i].clear,ops[i].mode,ops[i].vertices.size(),ops[i].state.blend,ops[i].state.dst_rgb);
        snprintf(line+at,sizeof(line)-at,"\n");log(line);}}
    if(known){
        try{
            const GLuint feedback=ops[0].target;
            const Surface* seed=nullptr;
            if(encounter_feedback!=feedback){
                resize(encounter_background,w,h);
                if(previous.valid&&previous.started&&previous.w==w&&previous.h==h&&
                   (previous.mode==1||previous.mode==2)){
                    std::swap(current,previous);
                    try{replay(encounter_background.fbo,1,true);}
                    catch(...){std::swap(current,previous);throw;}
                    std::swap(current,previous);
                }else if(previous.mode==1||previous.mode==2){
                    Guard saved(Frame{});
                    pBindFramebuffer(GL_READ_FRAMEBUFFER,0);glReadBuffer(GL_FRONT);
                    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,encounter_background.fbo);glDrawBuffer(GL_COLOR_ATTACHMENT0);
                    glDisable(GL_SCISSOR_TEST);
                    pBlitFramebuffer(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
                }
                if(previous.mode==1||previous.mode==2)seed=&encounter_background;
            }
            if(seed||encounter_feedback==feedback){
                const EncounterReplay effect{feedback,seed,lines};
                replay(0,1,false,false,&effect);
                encounter_feedback=feedback;
                return true;
            }
        }catch(const std::exception& e){log("Encounter replay fallback: ");log(e.what());log("\n");}
    }
    encounter_feedback=0;
    // Preserve the aspect ratio when a transition uses an unknown draw sequence.
    const int fit=std::min(w,int(std::lround(native_width*480./lines)));
    Guard guard(Frame{});
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
    glClearColor(0,0,0,1);real_clear(GL_COLOR_BUFFER_BIT);
    blit(native.fbo,0,w,h,fit,h,GL_COLOR_BUFFER_BIT,(w-native_width)/2,
         int(std::lround(h*(480-lines)/960.)),0,(w-fit)/2);
    return true;
}
#ifdef GEO_AUTOTEST
#include "test_capture.h"
#endif
#include "native_pace_guard.h"
static NativePaceGuard pace_guard;
// Settings the guard replaced in memory only. The INI keeps the user's choice.
static struct PaceRestore {int fps_setting=0;bool wide=false,atlas=false,held=false;} pace_restore;
// What the guard has taken away: 1 the engine's 60 FPS, 2 the widescreen picture and the map too.
static int pace_level=0,pace_scene_level[4]{};
static bool pace_original_selected(){
    return !display_settings.fps_setting&&!display_settings.wide&&!display_settings.atlas;
}
static void pace_take(int level){
    if(!pace_restore.held)pace_restore={display_settings.fps_setting,display_settings.wide,display_settings.atlas,true};
    display_settings.select_fps(0);
    if(level>=2){display_settings.wide=false;display_settings.atlas=false;}
    pace_level=level;
}
static void pace_give(){
    if(pace_restore.held){
        display_settings.select_fps(pace_restore.fps_setting);
        display_settings.wide=pace_restore.wide;display_settings.atlas=pace_restore.atlas;
        pace_restore.held=false;
    }
    pace_level=0;
}
// The engine's own pacer ran within the last tenth of a second: this frame is one of its 60.
// Menus and loading screens inside a gameplay mode keep the game's own timing.
static bool engine_pacing(double time){
#ifdef GEO_NATIVE_CAPTURE
    return display_settings.engine&&engine_rate::paced_at>0&&time-engine_rate::paced_at<.1;
#else
    (void)time;return false;
#endif
}
static void pace_check(double time,double interval,bool idle){
    static int last_mode=-1;
    const int mode=game_mode();
    if(pace_restore.held&&(display_settings.fps_setting||(pace_level>=2&&(display_settings.wide||display_settings.atlas)))){
        // The user picked new settings in F8. Keep them and watch again.
        pace_restore.held=false;pace_level=0;pace_guard.restart(time);
        log("native pace guard: new settings selected, watching engine ticks again\n");
    }
    pace_guard.fast=engine_pacing(time);
    static const char* const scene_names[]={"","field","world map","battle"};
    switch(pace_guard.scene(mode,time)){
    case NativePaceGuard::Event::enter:{
        // This kind of scene was too heavy earlier in the session.
        pace_take(pace_scene_level[mode]?pace_scene_level[mode]:2);pace_guard.fast=false;
        char line[160];snprintf(line,sizeof(line),"native pace guard: %s uses %s; selected settings return in other scenes\n",scene_names[mode],pace_level>=2?"the original presentation":"the game's own frame rate");
        log(line);can_present=false;last_mode=mode;return;
    }
    case NativePaceGuard::Event::leave:{
        pace_give();pace_guard.fast=engine_pacing(time);
        char line[160];snprintf(line,sizeof(line),"native pace guard: %s uses the selected settings again\n",scene_names[mode]);
        log(line);can_present=false;last_mode=mode;return;
    }
    default:break;
    }
    bool active=enabled&&!pace_original_selected();
    bool eligible=mode==last_mode&&!current.field_movie&&!retro_panel::is_open()&&!idle;
    last_mode=mode;
#ifdef GEO_NATIVE_CAPTURE
    // With the game's own speed-up on, the ticks are a third as long on purpose: nothing to judge, and
    // what was counted before it does not stand for what comes after.
    if(engine_rate::boosted())active=eligible=false;
    // A battle tick shown in two frames or in one is on time at that pace (engine_battle.h).
    if(mode==3&&pace_guard.fast)interval*=engine_rate::battle::showing/4.;
#endif
    const auto event=pace_guard.observe(mode,interval,time,active,eligible);
    if(event==NativePaceGuard::Event::none)return;
    char line[220];
    if(event==NativePaceGuard::Event::probe){
        const int fps_setting=display_settings.fps_setting;const bool wide=display_settings.wide;
        // The engine's 60 goes first: the widescreen picture stays if that was the whole cost.
        // At 30 that is only a battle: fields and the world map already run at the game's own rate.
        pace_take(display_settings.engine&&(fps_setting==60||mode==3)?1:2);pace_guard.fast=false;
        snprintf(line,sizeof(line),"native pace guard: %.0f%% of engine ticks late (%u ticks, mean %.1f ms, mode %d, FPS setting %d, wide %d); testing %s\n",
                 100*pace_guard.late_share,pace_guard.measured_ticks,1000*pace_guard.measured_average,mode,fps_setting,wide,pace_level>=2?"original presentation":"the game's own frame rate");
    }else if(event==NativePaceGuard::Event::suspend){
        if(NativePaceGuard::gameplay(pace_guard.probe_mode))pace_scene_level[pace_guard.probe_mode]=pace_level;
        snprintf(line,sizeof(line),pace_level>=2?"native pace guard: engine on time without mod work (%.0f%% late); original FPS and 4:3 kept in this kind of scene, F8 selects again\n":
                 "native pace guard: engine on time at its own frame rate (%.0f%% late); it is kept in this kind of scene, F8 selects again\n",
                 100*pace_guard.late_share);
    }else if(pace_level==1&&!deck_renderer&&pace_guard.late_share>=.5&&(display_settings.wide||display_settings.atlas)){
        // Still late at the game's own frame rate: the rest of the mod's work is measured next.
        pace_take(2);pace_guard.probe_again(time);
        snprintf(line,sizeof(line),"native pace guard: still late at the game's own frame rate (%.0f%% late); testing original presentation\n",100*pace_guard.late_share);
    }else{
        pace_give();pace_guard.fast=engine_pacing(time);
        snprintf(line,sizeof(line),"native pace guard: engine still late without mod work (%.0f%% late); selected settings restored\n",
                 100*pace_guard.late_share);
    }
    can_present=false;log(line);
}
static BOOL WINAPI swap_hook(HDC handle){
    if(inside||!wglGetCurrentContext()||(!loaded&&!initialize_gl())||
       GetCurrentThreadId()!=thread||wglGetCurrentContext()!=context)return real_swap(handle);
    clear_foreign_errors("the frame end");
    texture_dump::frame_end();
#ifdef GEO_NATIVE_CAPTURE
    native_pose::guest_pages_begin_frame();
    if(engine_rate::test)engine_rate::tick(game_mode(),now());
    engine_rate::SwapExit engine_rate_exit;
#endif
    if(!deck_renderer)track_display_refresh(handle,now());
    const bool direct_world=deck_renderer&&deck_world.active;
    const bool direct_complete=direct_world&&deck_world.scene&&deck_world.output;
    retro_panel::poll(WindowFromDC(handle),retro_ini_path.c_str(),display_settings.retro);
    array_shadow.valid=false;forget_fixed_state();
    if(!deck_renderer)initialize_capture_observers();
#ifdef GEO_NATIVE_CAPTURE
    // The game's own speed-up (three times as fast) is its limiter's doing: while it is on, fields and the
    // world map are that limiter's again (engine_rate.h).
    if(engine_rate::lend(engine_rate::boosted()))can_present=false;
#endif
    if(!deck_renderer||display_settings.engine_ready){
        // A battle that is loading draws nothing and keeps the game's own 15 ticks.
        bool idle=false;
#ifdef GEO_NATIVE_CAPTURE
        idle=display_settings.engine&&game_mode()==3&&!engine_rate::battle::phase;
#endif
        const double time=now();pace_check(time,last_swap?time-last_swap:0,idle);
    }
    // Triple Triad advances 15 times per second and draws flat cards. Its loop is not one the
    // engine route runs at 60, so its in-between frames come from the presentation path.
    if(display_settings.engine){
        const int wanted=game_mode()==card_transition::mode?60:0;
        if(display_settings.fps!=wanted){display_settings.fps=wanted;can_present=false;}
    }
#ifdef GEO_AUTOTEST
    test_input_poll();
#else
    if(accessibility_test)test_input_poll();
#endif
    qa_stage(7);
    double t=now(),dt=last_swap?t-last_swap:0;last_swap=t;sources++;bool was_presenting=can_present;can_present=false;bool saved=false;
    const bool was_composed=composed_presenting&&was_presenting;
    // A cached 2D image has a presentation deadline but no geometry pair
    // or interpolation origin that the next 3D replay can inherit.
    const bool had_geometry=was_presenting&&!was_composed;
    encounter_blending=false;
    composed_presenting=false;
    if(deck_renderer)deck_source_budget.outputs_at_tick=outputs;
    const double pair_work_start=deck_renderer?matching_seconds+parity_seconds:0;
    previous_origin=origin;previous_period=period;prepared_previous=false;
    float displayed_alpha=-1;bool output_due=true,native_endpoint=false,published=false,native_scaled=false;
    double source_replay_start=0,source_backup_time=0;
    bool measure_world=false;
    bool hold_display=false;
    int deck_scene=0;
    try {
        int mode=game_mode();
        if(deck_renderer){
            const int target=display_settings.fps;
            if(deck_cadence.target!=target){deck_cadence.report();deck_cadence={};deck_cadence.target=target;}
            deck_cadence.source(deck_fixed_rate()?mode:0,t);
        }
#ifdef GEO_NATIVE_CAPTURE
        // With the engine drawing a battle four times per tick, what its
        // menu code submits outside the engine's own pass (menus, names,
        // numbers) only comes with the last of the four, and the messages
        // that open its pass only with the first. The other frames of the
        // tick show those same pieces again, whole, never mixed with newer ones.
        engine_battle_capture=display_settings.engine&&engine_rate::test&&engine_rate::battle_stage>=2&&mode==3;
        if(engine_rate::test&&engine_rate::battle_stage>=2){
            static std::vector<Op> front,back;static unsigned layer_log=0,layer_added=0,gauge_ticks=0;
            static std::vector<float> back_step;static std::vector<std::pair<std::vector<Vertex>,float>> plain_before;
            auto canvas=[](const Op& op){return op.target&&!op.clear&&std::abs(op.state.projection[0]-2.f/640)<.00001f;};
            auto flat=[](const Op& op){
                if(op.vertices.empty())return false;
                for(const auto& v:op.vertices)if(!WideView::hud_vertex(v))return false;
                return true;
            };
            const int phase=engine_rate::battle::phase;engine_rate::battle::phase=0;battle_phase_seen=phase;
            // The first frame shown of a tick (its first quarter, unless the tick is shown in fewer frames).
            const bool first=phase&&engine_rate::battle::first;
            idle_frame=mode==3&&!phase;
            battle_layer_ahead.clear();battle_layer_behind.clear();
            auto& ops=building.ops;
            const size_t begin=engine_rate::battle::draw_begin,end=engine_rate::battle::draw_end;
            if(mode!=3||!building.valid||!phase||begin>end||end>ops.size()){front.clear();back.clear();back_step.clear();plain_before.clear();battle_fx::moves.clear();if(mode!=3)battle_fx::reset();}
            else{
                {static int off=-1;if(off<0)off=GetFileAttributesA("FF8_geometry_nofx.enabled")!=INVALID_FILE_ATTRIBUTES;
                 if(!off){const double began=engine_rate::stats?now():0;
                     battle_fx::frame(ops,begin,end,phase,first,engine_rate::battle::serial,engine_rate::battle::blending,canvas);
                     if(engine_rate::stats){const double took=now()-began;battle_fx_time+=took;battle_fx_worst=std::max(battle_fx_worst,took);}}}

                size_t lead=begin;
                while(lead<end&&(ops[lead].clear||(canvas(ops[lead])&&flat(ops[lead]))))++lead;
                bool leading=false;for(size_t i=begin;i<lead;i++)leading|=!ops[i].clear;
                bool trailing=false;for(size_t i=end;i<ops.size();i++)trailing|=canvas(ops[i]);
                // Ahead of the engine's pass: a message's window, submitted with the tick's first frame.
                bool opening=false;for(size_t i=0;i<begin;i++)opening|=canvas(ops[i]);
                if(first){
                    front.clear();
                    for(size_t i=0;i<begin;i++)if(canvas(ops[i]))front.push_back(ops[i]);
                    for(size_t i=begin;i<lead;i++)if(!ops[i].clear)front.push_back(ops[i]);
                }
                if(phase==4){
                    // With the pieces goes the clearing of depth the engine does before them: without it the scene would cover them.
                    back.clear();GLuint target=0;
                    for(size_t i=end;i<ops.size();i++)if(canvas(ops[i])){target=ops[i].target;break;}
                    if(target)for(size_t i=end;i<ops.size();i++)if(canvas(ops[i])||(ops[i].clear&&ops[i].target==target&&!(ops[i].clear&GL_COLOR_BUFFER_BIT)))back.push_back(ops[i]);
                    // A gauge's running light (the band that crosses the bar of Squall's Renzokuken, where the
                    // trigger is pressed) is drawn without a texture and moves the same step every tick. Shown
                    // only with the tick's last frame it moved 15 times a second; the frames in between now
                    // carry it on by its own step, so it runs at 60. Told by its pieces: the same ones as in
                    // the tick before, all moved sideways by one and the same amount, none of them left behind, and by
                    // that same amount in the tick before too.
                    back_step.assign(back.size(),0.f);std::vector<std::pair<std::vector<Vertex>,float>> plain;bool carried=false;
                    for(size_t i=0;i<back.size();++i){
                        const Op& o=back[i];
                        if(o.clear||o.vertices.empty()||o.state.texture[0].id||o.mode!=GL_TRIANGLES||o.vertices.size()%6)continue;
                        float step=0,earlier=0;unsigned matched=0;bool running=true;
                        for(size_t q=0;q+6<=o.vertices.size()&&running;q+=6){
                            bool has=false;float found=0,found_earlier=0;
                            for(const auto& before:plain_before){
                                const auto& b=before.first;
                                for(size_t r=0;r+6<=b.size()&&running;r+=6){
                                    const float dx=o.vertices[q].p[0]-b[r].p[0];
                                    if(std::abs(dx)>64)continue;
                                    bool same=true;
                                    for(unsigned v=0;v<6&&same;++v){
                                        const Vertex& x=o.vertices[q+v];const Vertex& y=b[r+v];
                                        // Not by depth: every flat piece takes the next depth in turn, so a piece that appears or
                                        // goes ahead of these (the word over the gauge, a light that left) moves them all in depth.
                                        same=std::abs(x.p[0]-y.p[0]-dx)<.01f&&std::abs(x.p[1]-y.p[1])<.01f&&std::abs(x.p[2]-y.p[2])<.004f;
                                        for(unsigned c=0;c<4&&same;++c)same=std::abs(x.c[c]-y.c[c])<.004f;
                                    }
                                    if(!same)continue;
                                    if(std::abs(dx)<.01f){running=false;break;}
                                    if(!has||std::abs(dx)<std::abs(found)){found=dx;found_earlier=before.second;has=true;}
                                }
                                if(!running)break;
                            }
                            if(!running||!has)continue;
                            if(matched&&std::abs(found-step)>.01f)running=false;
                            step=found;earlier=found_earlier;++matched;
                        }
                        const float moved=running&&matched?step:0.f;
                        // Only what moved the same step in the tick before as well: a window that jumps once
                        // to another place is not carried on past it.
                        if(moved&&std::abs(earlier-moved)<.01f){back_step[i]=moved;carried=true;}
                        plain.push_back({o.vertices,moved});
                    }
                    plain_before.swap(plain);if(carried)++gauge_ticks;
                }
                // Added only once the frame has been checked against the game's own picture.
                if(!first&&!opening){
                    // A message's text may be drawn in every frame; its window is not.
                    battle_layer_ahead=front;
                    if(leading)for(size_t i=begin;i<lead;i++){
                        if(ops[i].clear)continue;
                        battle_layer_ahead.erase(std::remove_if(battle_layer_ahead.begin(),battle_layer_ahead.end(),[&](const Op& kept){
                            return !kept.vertices.empty()&&!ops[i].vertices.empty()&&kept.state.texture[0].id==ops[i].state.texture[0].id&&std::abs(kept.vertices[0].p[2]-ops[i].vertices[0].p[2])<1e-6f;
                        }),battle_layer_ahead.end());
                    }
                }
                if(phase!=4){
                    // Pieces the engine lays over every frame by itself (the
                    // tags that follow a model) are already here; the kept
                    // batch brings the rest.
                    battle_layer_behind=back;
                    for(size_t i=0;i<battle_layer_behind.size()&&i<back_step.size();++i)if(back_step[i])
                        for(Vertex& v:battle_layer_behind[i].vertices)v.p[0]+=back_step[i]*phase/4.f;
                    if(trailing)for(size_t i=end;i<ops.size();i++){
                        if(!canvas(ops[i]))continue;
                        // Same sheet at the same depth: the layer this frame draws for itself.
                        battle_layer_behind.erase(std::remove_if(battle_layer_behind.begin(),battle_layer_behind.end(),[&](const Op& kept){
                            return !kept.clear&&!kept.vertices.empty()&&!ops[i].vertices.empty()&&kept.state.texture[0].id==ops[i].state.texture[0].id&&std::abs(kept.vertices[0].p[2]-ops[i].vertices[0].p[2])<1e-6f;
                        }),battle_layer_behind.end());
                    }
                }
                {size_t at=begin;while(at<end&&ops[at].clear)++at;battle_layer_first=at;}
                battle_layer_last=end;
                layer_added+=!battle_layer_ahead.empty()||!battle_layer_behind.empty();
            }
            if(++layer_log%600==0&&engine_rate::stats){char line[96];snprintf(line,sizeof(line),"engine battle 2D layer repeated %u of 600 frames\n",layer_added);log(line);layer_added=0;}
            if(layer_log%600==0&&gauge_ticks){char line[96];snprintf(line,sizeof(line),"engine battle gauge light carried through the frames of %u ticks\n",gauge_ticks);log(line);gauge_ticks=0;}
            if(layer_log%600==0&&engine_rate::stats&&(battle_fx::stat_pieces||battle_fx::stat_lost)){using namespace battle_fx;char line[280];snprintf(line,sizeof(line),"engine battle effect pieces %u in %u ticks: paired %u, by sheet alone %u, not found among the triangles %u | %.3f ms/frame, worst %.3f ms | kept whole %u, carried by neighbours %u\n",stat_pieces,stat_frames,stat_paired,stat_loose,stat_lost,battle_fx_time*1000/600,battle_fx_worst*1000,stat_held,stat_joined);log(line);stat_pieces=stat_paired=stat_loose=stat_lost=stat_frames=stat_held=stat_joined=0;battle_fx_time=battle_fx_worst=0;}
        }
#endif
        bool candidate=enabled&&!deck_needs_native_swap&&!native_deck_frame()&&building.valid&&building.started&&!building.ops.empty();
        // In 4:3 a native field can hand off to battle between two draws.
        // A partial battle capture cannot stand in for this native frame.
        if(deck_renderer&&deck_draw_mode!=unknown_draw_mode&&deck_draw_mode!=mode&&
           (!display_settings.wide||building.field_layout_only)){
            candidate=false;building.valid=false;
        }
        if(engine&&(mode<1||(mode>3&&mode!=6)))candidate=false;
        building.stride_dt=float(dt);building.mode=mode;building.infirmary_room=-1;building.infirmary_top=-1;building.reactive_sides=false;
        if(!building.started&&display_settings.wide){
            RECT r{};if(GetClientRect(WindowFromDC(handle),&r)){building.w=r.right;building.h=r.bottom;}
        }
        publish();published=true;
        current.field_movie=WideView::movie_canvas(current);
        if(display_settings.wide&&!(direct_complete&&mode==2))resolve_menu_layout(current,previous);
        else {current.layout_override=-1;current.menu_edge=0;
              current.opening=current.field_movie?Frame::Opening::none:opening_screen(current);}
        WideView transition(current,display_settings.wide);
        // Title and memory-card pages are complete 2D compositions, even
        // when the game reports the same mode as a moving field scene.
        if(current.opening!=Frame::Opening::none||current.field_movie)candidate=false;
        current.travel=Frame::Travel::none;
        if(display_settings.wide&&resolve_travel_layout(current,previous,transition))
            transition=WideView(current,true);
        if(enabled&&display_settings.wide&&card_transition::entering(current,previous)){
            const auto* copy=final_surface_copy(current);
            const auto compact=card_transition::source_rect(current,previous,copy);
            if(compact.w){
                native_scaled=card_transition::present(current,compact,encounter_native);
                native_endpoint=native_scaled;
                candidate=false;
            }else{
                card_transition::resolve(current,previous,copy);
                if(current.mode==card_transition::mode&&current.layout()!=current.mode)
                    transition=WideView(current,true);
            }
        }
        if(direct_complete&&mode==2){current.travel=Frame::Travel::scene;native_endpoint=true;}
        current.raster_rows=240;
        if(display_settings.wide&&!transition.full_map){
            if(current.travel!=Frame::Travel::none)current.raster_rows=224;
            else if(transition.battle&&transition.outer_width)current.raster_rows=216;
        }
        bool pair=previous.valid&&previous.started&&previous.w==width&&previous.h==height&&previous.mode==mode&&previous.layout()==current.layout()&&previous.travel==current.travel;
        if(deck_renderer&&(!deck_fixed_rate()||previous.mode!=mode||previous.w!=width||previous.h!=height))
            deck_wait_recovery={};
        if(candidate&&(current.menu_edge||current.travel!=Frame::Travel::none)){
            candidate=transition.menu?transition.menu_composite(current.ops.back()):transition.outer_width!=0;
        }
#ifdef GEO_NATIVE_CAPTURE
        {unsigned seen,groups;
         native_pose::take(current.bones,seen,groups);
#ifdef GEO_AUTOTEST
         native_pose::audit(current,current.bones,seen,groups);
#endif
        }
#endif
#ifdef GEO_AUTOTEST
        std::swap(reference_target,previous_reference);
#endif
        checkpoint_outgoing=std::move(outgoing_draws);
        {static int wanted=-1;static unsigned frames=0,dumps=0;
            if(wanted<0)wanted=GetFileAttributesA("FF8_geometry_opsdump.enabled")!=INVALID_FILE_ATTRIBUTES;
            if(wanted&&current.valid&&(mode==3?battle_phase_seen==4&&++frames%40==0:++frames%20==0)&&dumps<600){
                if(FILE* out=fopen("FF8_ops.txt","a")){
                    ++dumps;fprintf(out,"frame %u ops %zu w %d h %d layout %d mode %d\n",frames,current.ops.size(),current.w,current.h,current.layout(),mode);
                    for(const auto& op:current.ops){
                        float l=1e9f,r=-1e9f,t=1e9f,b=-1e9f,z0=1e9f,z1=-1e9f,w0=1e9f,w1=-1e9f;
                        for(const auto& v:op.vertices){l=std::min(l,v.p[0]);r=std::max(r,v.p[0]);t=std::min(t,v.p[1]);b=std::max(b,v.p[1]);z0=std::min(z0,v.p[2]);z1=std::max(z1,v.p[2]);w0=std::min(w0,v.p[3]);w1=std::max(w1,v.p[3]);}
                        const auto& st=op.state;
                        fprintf(out," t%u c%x m%x v%zu vp %d,%d,%d,%d sc%d %d,%d,%d,%d p0 %.5f tex %u bl %d dep %d | x %.1f..%.1f y %.1f..%.1f z %.5f..%.5f w %.4f..%.4f | c %.2f %.2f %.2f %.2f u %.3f v %.3f sf %x df %x\n",op.target,op.clear,op.mode,op.vertices.size(),
                            st.viewport[0],st.viewport[1],st.viewport[2],st.viewport[3],(int)st.scissor_on,st.scissor[0],st.scissor[1],st.scissor[2],st.scissor[3],st.projection[0],st.texture[0].id,(int)st.blend,(int)st.depth,l,r,t,b,z0,z1,w0,w1,
                            op.vertices.empty()?0.f:op.vertices[0].c[0],op.vertices.empty()?0.f:op.vertices[0].c[1],op.vertices.empty()?0.f:op.vertices[0].c[2],op.vertices.empty()?0.f:op.vertices[0].c[3],
                            op.vertices.empty()?0.f:op.vertices[0].uv[0][0],op.vertices.empty()?0.f:op.vertices[0].uv[0][1],(unsigned)st.src_rgb,(unsigned)st.dst_rgb);
                        if(mode!=3&&op.target&&op.vertices.size()<=400&&op.vertices.size()>0){
                            for(const auto& v:op.vertices)fprintf(out,"   %.1f,%.1f uv %.4f,%.4f c %.2f,%.2f,%.2f,%.2f\n",v.p[0],v.p[1],v.uv[0][0],v.uv[0][1],v.c[0],v.c[1],v.c[2],v.c[3]);
                        }
                    }
                    fclose(out);
                }
            }
        }
        if(enabled&&display_settings.wide&&mode==encounter_transition){
            int lines=480;
#ifdef GEO_NATIVE_CAPTURE
            int region=0;
            if(native_pose::fetch(engine_layout->display_region,&region,4)&&(region==448||region==224))lines=448;
#endif
            RECT area{};
            if(GetClientRect(WindowFromDC(handle),&area))native_scaled=present_encounter(area.right,area.bottom,lines);
        }
        if(mode!=encounter_transition&&encounter_background.fbo){
            encounter_feedback=0;
            release(encounter_background);
        }
        const bool atlas_open=candidate&&mode==2&&(display_settings.wide?transition.full_map:WideView(current,true).full_map);
        if(deck_fixed_rate()&&enabled&&(mode==3||(display_settings.fps==60&&(mode==1||mode==2)))&&
           current.layout()==mode&&!current.menu_edge&&!atlas_open)deck_scene=mode;
        const bool native_rate=native_rate_for_mode(mode);
        measure_world=deck_renderer&&candidate&&display_settings.wide&&native_rate&&mode==2&&
            previous.mode==2&&current.layout()==2&&transition.outer_width&&!atlas_open&&!current.menu_edge&&
            current.travel==Frame::Travel::scene&&dt>0&&dt<.25;
        // The atlas is a 2D interface inside world mode. Never match an atlas
        // capture with terrain, or replay a stale pointer during a native wait.
        if(pair && mode==2 && !was_presenting && !atlas_open &&
           WideView(previous,true).full_map)pair=false;
        const bool scene_entry=candidate&&display_settings.wide&&(current.layout()!=mode||!pair||dt<0.008||dt>0.15);
        track_source_budget(mode,dt,pair&&!native_rate);
        // A prerendered field has a fixed camera. At the original frame rate
        // the game already composed the actors, masks and animated tiles.
        if(deck_renderer&&candidate&&native_rate&&display_settings.wide&&
           current.layout()==1&&pair&&!current.menu_edge&&transition.outer_width&&field_blur::preferred){
            field_blur::prepare(current);
            if(current.reactive_sides){
                native_scaled=present_native_layout(current,transition);
                native_endpoint=native_scaled;
            }
        }
        // A layout-only field record never enters parity or geometry replay,
        // even if the menu, drawable dimensions, or scene changed mid-frame.
        if(current.field_layout_only)candidate=false;
        if(!native_endpoint&&candidate&&(native_rate||atlas_open||scene_entry)){
            // One endpoint per game swap. Keep the native wait and swap interval.
            if(measure_world&&pair){
                native_endpoint=present_native_world();
            }else if((display_settings.wide||(display_settings.atlas&&atlas_open)||(mode==3&&battle_phase_seen))&&parity()){
                // A battle the engine draws four times per tick is shown from its own draws in 4:3
                // as well: three of the four pictures the game composes lack its menus and numbers.
                add_battle_layer();
                replay(0,1,true);native_endpoint=true;
            }
        }else if(!native_endpoint&&candidate&&dt>=0.008&&dt<=0.15){
            // Own a copy of the game's exact backbuffer before any extra
            // swap for the outgoing pair or any offscreen validation draw.
            const bool captured=deck_recovery_scene(mode)&&!atlas_open;
            double native_copy_cost=0;
            GLenum capture_error=GL_NO_ERROR;
            if(captured){
                const double begin=now();capture_native_reference(0);
                capture_error=glGetError();
                native_copy_cost=now()-begin;
                parity_seconds+=native_copy_cost;
            }
            // At alpha=1 battle replay uses captured vertices. Its depth
            // corrections and departing faces apply only to intermediate
            // poses. Queue validation of this endpoint before CPU matching.
            // Field tile scrolling changes the previous pose, leaving the native endpoint intact.
            const bool field_samples=captured&&mode==1&&current.layout()==1&&!current.menu_edge&&!current.field_movie;
            const bool early_samples=pair&&(mode==2||(deck_fixed_rate()&&mode==3)||field_samples)&&
                world_readback.available();
            // The world map also prepares its correspondence on a worker on
            // Windows while the endpoint samples are queued.
            MatchPreparation pair_work(previous,current,early_samples&&(deck_fixed_rate()||(!deck_renderer&&mode==2)));
            bool queued_world=false;
            GLenum submit_error=GL_NO_ERROR;
            if(early_samples){
                const double began=now();
                submit_parity_samples(0,&world_parity_times,captured);
                submit_error=glGetError();
                if(capture_error)submit_error=capture_error;
                world_parity_times.copy+=native_copy_cost;
                if(!submit_error)queued_world=world_readback.enqueue();
                const double flushing=now();
                glFlush();
                const GLenum queue_state_error=glGetError();
                if(!submit_error)submit_error=queue_state_error;
                world_parity_times.flush+=now()-flushing;
                parity_seconds+=now()-began;
            }
            matching_checkpoint=had_geometry&&pair&&presentation_mode==mode?matching_pump:nullptr;
            double phase=now();if(mode==6)match_menu_frames();else match_frames(mode,&pair_work);matching_seconds+=now()-phase;matching_count++;
            if(matching_checkpoint)matching_checkpoint();matching_checkpoint=nullptr;
            #ifdef GEO_AUTOTEST
            static unsigned battle_audit=0;if(mode==3&&current.vertex_count>10000&&++battle_audit==30)correspondence_audit();
#endif
            // A GPU readback can span the next deadline. Finish one prepared
            // intermediate frame before blocking for the endpoint comparison.
            if(!deck_source_budget.busy&&had_geometry&&pair&&presentation_mode==mode&&now()+.002>=next_output&&now()-origin<period*1.5){
                present_reason=9;qa_stage(9);present_during_wait(true);}
            qa_stage(10);phase=now();
            const bool valid=early_samples?collect_parity(submit_error,queued_world):parity(captured,capture_error);
            hold_display=!deck_needs_native_swap&&!valid&&captured&&deck_black.suspect&&was_presenting&&pair&&
                presentation_mode==mode&&!current.menu_edge&&!atlas_open&&current.layout()==mode;
            if(hold_display)++deck_black.held;
            if(early_samples){world_parity_times.collect+=now()-phase;++world_parity_times.count;}
            if(valid){
                parity_ok++;
                can_present=!deck_needs_native_swap&&pair&&(moving_draws>0||matched_candidates>0||(mode==6&&menu_pairs>0)||(was_presenting&&presentation_mode==mode));
                if(!can_present&&!deck_needs_native_swap&&display_settings.wide){
                    replay(0,1,true);
                    native_endpoint=true;
                }
            }else parity_fail++;parity_seconds+=now()-phase;
#ifdef GEO_AUTOTEST
            if(can_present&&(test_capture_requested||test_fast_motion(mode))){test_capture_requested=false;test_capture_pair(mode);}
#endif
        }
        if(deck_renderer){
            if(!enabled||!native_rate||!display_settings.wide||mode!=2||current.menu_edge||atlas_open||
               (direct_world&&(!direct_complete||deck_world.failed)))deck_world.view.reset();
            else if(!direct_world){
                deck_world.view.reset();
                if(native_endpoint&&transition.scene_width&&transition.horizontal<1&&!transition.full_map&&
                   current.travel==Frame::Travel::scene&&!native_atlas_possible()){
                    deck_world.view=std::make_unique<WideView>(transition);
                    deck_world.selector=native_atlas_view;
                }
            }
        }
        if(can_present){
            prepared_previous=had_geometry&&pair&&presentation_mode==mode;
            presentation_clock.update(t,dt,prepared_previous);origin=presentation_clock.origin;period=presentation_clock.period;
#ifdef GEO_AUTOTEST
            test_timeline(t,dt,prepared_previous);
#endif
            presentation_mode=mode;
            if(!was_presenting)next_output=t;
            output_due=now()>=next_output;
            if(output_due){
                if(deck_recovery_scene(mode)&&prepared_previous&&
                   deck_source_budget.busy&&deck_wait_recovery.needs_sample(presentation_clock,t))source_replay_start=now();
                resize(backup,width,height);blit(0,backup.fbo,width,height,width,height,all_buffers());saved=true;
                if(source_replay_start)source_backup_time=now()-source_replay_start;
                displayed_alpha=replay_presentation(0);}
        }
    }catch(const std::exception&e){
        deck_world.view.reset();
        if(saved)blit(backup.fbo,0,width,height,width,height,all_buffers());
        can_present=false;char line[220];snprintf(line,sizeof(line),"replay fallback: %s\n",e.what());log(line);
    }
    matching_checkpoint=nullptr;if(!can_present){prepared_previous=false;checkpoint_outgoing.clear();}
    if(deck_renderer&&!can_present){deck_wait_recovery.clear_samples();deck_wait_recovery.missed_window=0;}
    const bool transient_3d=deck_scene>=2&&deck_interval.within(deck_scene,current.w,current.h,t);
    if(published&&enabled&&display_settings.wide&&!native_endpoint&&!can_present&&!hold_display&&
       (current.layout()==6||current.menu_edge||current.layout()==1||current.travel!=Frame::Travel::none||transient_3d)){
        try{
            WideView fallback(current,true);
            if(transient_3d&&!fallback.outer_width&&previous.mode==deck_scene&&
               previous.w==current.w&&previous.h==current.h)fallback=WideView(previous,true);
            native_scaled=present_native_layout(current,fallback,0,transient_3d);
        }
        catch(const std::exception& e){log(e.what());log("\n");}
    }
    // Keep the selected presentation cadence during native layout, menu
    // changes, and the single ticks where geometry has no verified pair.
    // Preserve both full-motion video and actors composited onto a movie.
    const bool gameplay_screen=current.mode>=1&&current.mode<=3&&
        (current.mode!=1||(current.valid&&!previous.field_movie));
    const bool compose_here=!deck_renderer||(display_settings.fps==60&&!deck_needs_native_swap);
    if(compose_here&&enabled&&display_settings.fps&&published&&!can_present&&!hold_display&&
       !current.field_movie&&(gameplay_screen||current.opening!=Frame::Opening::none||current.mode==after_battle_mode||
       current.mode==6||current.mode==card_transition::mode||current.mode==encounter_transition)){
        try{
            RECT area{};
            if(GetClientRect(WindowFromDC(handle),&area)&&area.right>0&&area.bottom>0&&
               area.right<=8192&&area.bottom<=8192){
                width=area.right;height=area.bottom;
                encounter_blending=current.mode==encounter_transition&&was_composed&&previous.mode==encounter_transition&&
                    composed_screen.w==width&&composed_screen.h==height;
                // The preceding capture is the first endpoint of the wipe.
                // Rotate the textures so both platforms avoid a full-screen copy.
                if(encounter_blending)std::swap(encounter_previous_screen,composed_screen);
                resize(composed_screen,width,height,false,true);
                blit(0,composed_screen.fbo,width,height,width,height,GL_COLOR_BUFFER_BIT);
                if(!was_presenting)next_output=t;
                presentation_mode=current.mode;
                prepared_previous=false;
                origin=t;period=current.mode==encounter_transition?std::clamp(dt,1./40.,1./20.):
                    dt>=.004&&dt<=.10?dt:1./60.;
                composed_presenting=can_present=true;
                output_due=now()>=next_output;
                displayed_alpha=1;
                if(output_due)presentation_clock.draw_started=t;
                if(encounter_blending&&output_due)displayed_alpha=replay_presentation(0);
            }
        }catch(const std::exception& e){log("2D presentation fallback: ");log(e.what());log("\n");}
    }
    if(!composed_presenting&&composed_screen.fbo)release(composed_screen);
    if(!encounter_blending&&encounter_previous_screen.fbo)release(encounter_previous_screen);
    bool unpaced=deck_renderer?deck_interval.keep(deck_scene,current.w,current.h,can_present,t):can_present;
    if(!deck_renderer){
        if(!enabled||!display_settings.fps||current.field_movie)windows_interval_until=0;
        else if(can_present)windows_interval_until=t+.25;
        unpaced=can_present||t<windows_interval_until;
    }
    if((uintptr_t)set_interval>3&&(uintptr_t)set_interval!=UINTPTR_MAX){
        if(unpaced==interval_changed){
            if(deck_renderer)deck_interval.retry_after=0;
            else windows_interval_retry=0;
        }else if(t>=(deck_renderer?deck_interval.retry_after:windows_interval_retry)){
            if(deck_renderer&&saved_interval==0)interval_changed=unpaced;
            else{
                const int requested=unpaced?0:saved_interval;
                const double sync_start=deck_renderer?now():0;
                const BOOL applied=set_interval(requested);
                if(deck_renderer){
                    const double finished=now();
                    if(applied){++deck_interval.changes;interval_changed=unpaced;deck_interval.retry_after=0;}
                    else{++deck_interval.failures;deck_interval.retry_after=finished+1.;}
                    deck_cadence.record({DeckCadence::EventKind::swap_interval,finished,finished-sync_start,
                        0,sources,current.mode,requested,0,applied!=FALSE});
                }else if(applied){interval_changed=unpaced;windows_interval_retry=0;}
                else{windows_interval_retry=now()+1.;log("Windows driver declined swap interval change\n");}
            }
        }
    }
    present_reason=7;qa_stage(11);BOOL result=TRUE;
    const double layout_seconds=deck_renderer?now()-t:0;
    double filter_seconds=0;
    const bool native_deck_rate=deck_renderer&&native_rate_for_mode(current.mode);
    const bool time_filter=native_deck_rate&&display_settings.wide;
    if(!hold_display&&(!can_present||output_due)){
        result=timed_swap(handle,can_present?displayed_alpha:-1.f,native_scaled,time_filter?&filter_seconds:nullptr,native_endpoint);
        if(source_replay_start&&can_present&&result){
            const double finished=now();
            deck_wait_recovery.source(presentation_clock,finished,finished-source_replay_start,source_backup_time);
        }
        if(saved&&deck_needs_native_swap)blit(backup.fbo,0,width,height,width,height,all_buffers());
        if(can_present&&result)finish_generated_output();
    }
    if(native_scaled)blit(encounter_native.fbo,0,width,height,width,height,GL_COLOR_BUFFER_BIT);
    else if(encounter_blending&&can_present&&output_due)
        blit(composed_screen.fbo,0,width,height,width,height,GL_COLOR_BUFFER_BIT);
    deck_native_layout_wait=native_deck_rate&&!can_present&&
        display_settings.wide&&(native_endpoint||native_scaled)&&(current.mode>=1&&current.mode<=3||current.mode==6);
    if(deck_native_layout_wait)
        // Only measured compositor work earns credit against an overdue native
        // delay. Waiting for vertical sync inside SwapBuffers earns none.
        // Some engine ticks request their delay after swapping. Carry only
        // projection work that was not already credited before this swap.
        native_frame_wait.start(current.mode,t,dt,layout_seconds+filter_seconds+
            (direct_complete&&current.mode==2?deck_world.wait_credit:0.),true);
    else {
        const int wait_mode=composed_presenting&&current.mode>3&&current.mode!=encounter_transition?6:presentation_mode;
        native_frame_wait.start(wait_mode,t,dt,now()-t,
                                can_present&&(prepared_previous||(composed_presenting&&was_composed)));
        // The limiter delay belongs to this tick. The previous tick may have
        // been punctual even if today's matching/validation used most of the
        // budget. Only the portion that overruns this tick's deadline can be
        // reclaimed, at most once; unrelated game/driver time earns no credit.
        if(deck_recovery_scene(current.mode)&&can_present&&prepared_previous){
            const double pair_work=matching_seconds+parity_seconds-pair_work_start;
            native_frame_wait.draw_credit=std::max(native_frame_wait.draw_credit,pair_work);
        }
    }
    const bool stable_opening=current.opening!=Frame::Opening::none&&current.opening==previous.opening;
    const bool stable_results=current.mode==after_battle_mode&&previous.mode==after_battle_mode;
    if(!deck_renderer&&composed_presenting&&was_composed&&display_settings.fps>60&&
        (stable_opening||stable_results)&&dt>.008&&dt<.025)
        present_before_next_composed_frame(t);
    if(measure_world||(direct_complete&&dt>0&&dt<.25)){
        auto& w=world_frame_stats;
        ++w.frames;w.direct_frames+=direct_complete;w.draws+=direct_complete?deck_world.draws:unsigned(current.ops.size());w.intervals+=dt;
        w.cached_targets+=direct_complete&&world_bindings::tracked;
        w.cached_arrays+=direct_complete&&world_state::cached_buffers;
        w.capture+=world_capture_time+deck_world.setup_seconds;w.layout+=layout_seconds;w.filter+=filter_seconds;w.swap+=now()-t-layout_seconds-filter_seconds;
    }
    if(native_deck_frame()&&current.mode==2&&previous.mode==2&&dt>0&&dt<.25&&!native_atlas_possible()){
        ++world_original_frames;world_original_intervals+=dt;
    }
    world_capture_time=0;
    deck_world.begin();native_atlas_view=unread_atlas_view;deck_draw_mode=unknown_draw_mode;
    stats();return result;
}
// Users can also choose original frame rate, original aspect and original
// atlas with only a retro filter. That path needs no scene capture or timers.
static BOOL WINAPI retro_only_swap(HDC handle){
    if(!wglGetCurrentContext()||(!loaded&&!initialize_gl())||
       GetCurrentThreadId()!=thread||wglGetCurrentContext()!=context)return real_swap(handle);
    retro_panel::poll(WindowFromDC(handle),retro_ini_path.c_str(),display_settings.retro);

    int w=0,h=0;
    unsigned drawn_notice=0;
    const bool filtered=begin_retro_frame(handle,w,h,&drawn_notice);
    const BOOL result=real_swap(handle);
    update_notice::after_swap(drawn_notice,result!=FALSE);
    if(result&&display_settings.fps_counter)fps_counter::presented(now());
    if(filtered)retro_display::end_window(result!=FALSE,false,w,h);
    return result;
}
// The native renderer cannot submit new drawing on this thread until its
// sleep/wait returns. All intermediate presents in that wait can restore
// from the same original color, depth and stencil image.
struct IdleBackbuffer {
    static inline thread_local IdleBackbuffer* active=nullptr;
    IdleBackbuffer* parent=active;
    bool saved=false,dirty=false;
    GLbitfield planes=0;
    IdleBackbuffer(){
        if(parent)parent->restore();
        active=this;
    }
    void restore(){
        if(!dirty)return;
        blit(backup.fbo,0,width,height,width,height,planes);
        dirty=false;
    }
    ~IdleBackbuffer(){
        restore();
        if(parent&&saved)parent->saved=false;
        active=parent;
    }
    static bool reinitializes_drawable(const Frame& frame){
        const auto target=frame.targets.find(0);
        return target!=frame.targets.end()&&target->second.active&&frame.w==width&&frame.h==height;
    }
};
static bool present_during_wait(bool force_previous){
    // Snapshot and restore the entire native BACK buffer (including depth),
    // so extra swaps never become input to incremental game rendering.
    auto window=IdleBackbuffer::active;
    if(deck_needs_native_swap)return false;
    clear_foreign_errors("a presentation inside a wait");
    const double started=now();
    // The engine timer can stay unsignaled throughout a scene handoff.
    // Stop replaying this pair when its last source tick has expired and
    // leave the original wait handle in charge of waking the game.
    if(window&&deck_renderer&&(!building.valid||
       !presentation_clock.live_pair(started,origin,period)||
       (engine&&game_mode()!=presentation_mode)))return false;
    // Each replay seeds its own drawable before drawing. During a native idle
    // window restore the game's buffer once, immediately before it resumes.
    const bool seeded=composed_presenting||(IdleBackbuffer::reinitializes_drawable(current)&&
        (!(force_previous||prepared_previous)||IdleBackbuffer::reinitializes_drawable(previous)));
    const bool defer_restore=window&&(!deck_renderer||display_settings.fps==60)&&seeded;
    const GLbitfield planes=composed_presenting?GL_COLOR_BUFFER_BIT:all_buffers();
    if(window&&!defer_restore)window->restore();
    if(!window||!window->saved){
        resize(backup,width,height);blit(0,backup.fbo,width,height,width,height,planes);
        if(window){window->planes=planes;window->saved=true;}
    }
    BOOL swapped=FALSE;
    if(defer_restore)window->dirty=true;
    try{float alpha=replay_presentation(0,force_previous);swapped=timed_swap(dc,alpha,true);}
    catch(...){
        if(defer_restore)window->restore();
        else blit(backup.fbo,0,width,height,width,height,planes);
        throw;
    }
    if(!defer_restore)blit(backup.fbo,0,width,height,width,height,planes);
    // Mod drawing can create, delete and set up textures of its own, and
    // leaves client arrays and fixed state as the replay left them.
    // Mod drawing sets sampling parameters on game textures in several
    // places (replay, parity, scaling). Forget them all after it unless
    // every one of those changes was followed.
    if(!parameters_persist()){++parameter_events.present;parameter_cache.clear();}
    forget_bindings();own_attrib_stack.clear();array_shadow.valid=false;forget_fixed_state();
    if(!swapped)return false;
    const double finished=now(),elapsed=finished-started;
    presentation_clock.measured_replay(elapsed);
    if(deck_fixed_rate())deck_wait_recovery.extra(finished,elapsed);
    finish_generated_output();
    return true;
}
static void pump_due(double earliest){
    if(inside||!enabled||!loaded||!can_present||GetCurrentThreadId()!=thread)return;
    double t=now();if(t<earliest||t-origin>period*1.5)return;
    if(wglGetCurrentContext()!=context)return;
    if(engine&&game_mode()!=presentation_mode){can_present=false;return;}
    try{present_during_wait();}
    catch(const std::exception&e){can_present=false;log("mid-frame presentation fallback: ");log(e.what());log("\n");}
}
static void service_at(int reason,double earliest){
    if(GetCurrentThreadId()!=thread||!loaded||inside||!can_present)return;
    const bool busy=deck_source_budget.busy&&reason!=4;
    if(busy){
        if(!deck_recovery_scene(presentation_mode))return;
        const double t=now();
        if(t<earliest||!deck_source_budget.can_draw(outputs,t-last_swap,presentation_clock.replay_cost,display_settings.fps,presentation_mode))return;
    }
    present_reason=reason;qa_stage(reason);pump_due(earliest);
}
static void present_before_next_composed_frame(double start){
    // Title and result pages reach the GL hooks in bursts. Use at most one
    // more presentation slot within their 60 Hz source interval.
    if(!output_timer)return;
    const double time=now(),slot=std::max(time,next_output),end=start+1./60.-.0015;
    if(!presentation_clock.fits_wait(slot,end))return;
    if(slot>time){
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)std::max(1.,std::ceil((slot-time)*1e7));
        if(!SetWaitableTimer(output_timer,&due,0,nullptr,nullptr,FALSE)||
           real_wait(output_timer,INFINITE)!=WAIT_OBJECT_0)return;
    }
    if(presentation_clock.fits_wait(now(),end))service_at(4,slot);
}
static bool pacing_callback=false;
static BOOL WINAPI counter_hook(LARGE_INTEGER*value){
    BOOL result=real_counter(value);
    if(!result||GetCurrentThreadId()!=thread||!can_present||inside||pacing_callback||
       value->QuadPart<double(frequency.QuadPart)*next_output)return result;
    pacing_callback=true;unsigned prior=outputs;service_at(3);clock_presents+=outputs-prior;pacing_callback=false;
    return real_counter(value);
}
// Service the compositor inside the time requested by either the OS sleep
// or the game's frame limiter. Both delays end on the same wall-clock grid.
static bool deck_field_or_world_60(){
    return deck_renderer&&display_settings.fps==60&&!composed_presenting&&
        (presentation_mode==1||presentation_mode==2);
}
static bool draw_within_wait(DWORD milliseconds,bool game_limiter=false){
    if(!milliseconds||milliseconds>150||GetCurrentThreadId()!=thread||!can_present||inside||pacing_callback||
       !output_timer||wglGetCurrentContext()!=context)return false;
    const double start=now(),requested=milliseconds*.001;
    double duration=requested;
    if(game_limiter){
        duration=native_frame_wait.remaining(start,requested);
        requested_wait+=requested;reclaimed_wait+=requested-duration;++frame_waits;
    }
    const double end=start+duration;
    IdleBackbuffer idle_backup;
    const bool repeated_field=presentation_mode==1&&duration>=output_period()+2*presentation_clock.replay_cost+.0005;
    FieldPrefixCache::Window prefix_window(field_prefix,end,repeated_field);
    pacing_callback=true;
    while(can_present){
        double time=now();if(time>=end)break;
        // The 15 Hz battle engine can issue several short waits in one tick.
        // Keep the midpoint inside an observed idle window when load is high.
        const bool short_scene_wait=deck_recovery_scene(presentation_mode)&&deck_source_budget.busy;
        const bool flexible_wait=short_scene_wait||deck_field_or_world_60();
        const double slot=flexible_wait?presentation_clock.wait_slot(next_output,time,end,output_period()):next_output;
        const bool can_draw=presentation_clock.fits_wait(std::max(time,slot),end);
        if(!can_draw&&short_scene_wait)
            deck_wait_recovery.missed(next_output,time,end);
        double wake=can_draw?slot:end;
        if(wake>time){LARGE_INTEGER due;due.QuadPart=-(LONGLONG)std::max(1.,std::ceil((wake-time)*1e7));
            if(!SetWaitableTimer(output_timer,&due,0,nullptr,nullptr,FALSE))break;
            if(real_wait(output_timer,INFINITE)!=WAIT_OBJECT_0)break;}
        if(!can_draw||!presentation_clock.fits_wait(now(),end))break;
        unsigned prior=outputs;service_at(4,slot);sleep_presents+=outputs-prior;
        if(prior==outputs)break;
    }
    idle_backup.restore();
    // An early or late timer wake can leave less than one Windows Sleep tick.
    // Use the existing high resolution timer for that tail whenever possible.
    double remaining=end-now();if(remaining>0){
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)std::max(1.,std::ceil(remaining*1e7));
        if(!SetWaitableTimer(output_timer,&due,0,nullptr,nullptr,FALSE)||real_wait(output_timer,INFINITE)!=WAIT_OBJECT_0){
            remaining=end-now();if(remaining>0)real_sleep((DWORD)std::ceil(remaining*1000.));
        }
    }
    pacing_callback=false;
    return true;
}
#ifndef GEO_NATIVE_CAPTURE
namespace engine_rate {static bool swirl_now(){return false;}}
#endif
static VOID WINAPI sleep_hook(DWORD milliseconds){
    if(GetCurrentThreadId()==thread&&engine_rate::swirl_now())return;
    if(!draw_within_wait(milliseconds))real_sleep(milliseconds);
}
#ifdef GEO_NATIVE_CAPTURE
static void (__cdecl *native_delay_ms)(unsigned);
static void __cdecl draw_within_delay(unsigned milliseconds){
    if(GetCurrentThreadId()==thread&&engine_rate::swirl_now())return;
    // Widescreen still draws an endpoint at original FPS. Credit only the
    // measured layout work that overruns the game's own next deadline.
    if(deck_native_layout_wait&&!can_present&&loaded&&GetCurrentThreadId()==thread&&milliseconds&&milliseconds<=150){
        double requested=milliseconds*.001;
        if(deck_world.active&&deck_world.wait_credit>0&&game_mode()==2){
            // The projection work was paid before SwapBuffers, in this native
            // tick. remaining() can reclaim only time past its 30 Hz deadline.
            native_frame_wait.draw_credit+=deck_world.wait_credit;
            deck_world.wait_credit=0;
        }
        const double remaining=native_frame_wait.remaining(now(),requested);
        if(remaining<requested){
            const unsigned adjusted=static_cast<unsigned>(std::ceil(remaining*1000.));
            if(adjusted)native_delay_ms(adjusted);
            return;
        }
    }
    if(!draw_within_wait(milliseconds,true))native_delay_ms(milliseconds);
}
// The engine's two other entries to its delay.
static void __cdecl plain_delay(unsigned milliseconds){
    if(GetCurrentThreadId()==thread&&engine_rate::swirl_now())return;
    native_delay_ms(milliseconds);
}
static void own_plain_delays(){
    if(engine_layout!=&engine_layouts[0]||!native_delay_ms)return;
    for(uint32_t rva:{0x15926b8u,0x159274bu}){
        BYTE* site=(BYTE*)engine+rva;int32_t rel;DWORD protect,ignored;
        if(!readable(site,5)||*site!=0xe8)continue;
        memcpy(&rel,site+1,4);
        if(site+5+rel!=(BYTE*)native_delay_ms||!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protect))continue;
        uint32_t displacement=(uintptr_t)&plain_delay-(uintptr_t)(site+5);
        memcpy(site+1,&displacement,4);FlushInstructionCache(GetCurrentProcess(),site,5);
        VirtualProtect(site,5,protect,&ignored);
    }
}
static bool install_game_delay(){
    auto base=(BYTE*)engine;
    BYTE* site=base+engine_layout->delay_call;auto target=base+engine_layout->delay_target;
    const BYTE before[]={0x8b,0x45,0x08,0x50},after[]={0x83,0xc4,0x04,0x5d,0xc3};
    int32_t rel;memcpy(&rel,site+1,4);
    if(memcmp(site-4,before,4)||*site!=0xe8||site+5+rel!=target||memcmp(site+5,after,sizeof(after)))return false;
    native_delay_ms=(void(__cdecl*)(unsigned))target;
    DWORD protect,ignored;
    if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protect))return false;
    uint32_t displacement=(uintptr_t)&draw_within_delay-(uintptr_t)(site+5);
    memcpy(site+1,&displacement,4);FlushInstructionCache(GetCurrentProcess(),site,5);
    VirtualProtect(site,5,protect,&ignored);return true;
}
#endif
static DWORD WINAPI wait_hook(HANDLE handle,DWORD timeout){
    if(GetCurrentThreadId()!=thread||!engine||!loaded||inside||!can_present||wglGetCurrentContext()!=context||
       handle!=*(HANDLE*)((BYTE*)engine+engine_layout->timer_handle))return real_wait(handle,timeout);
    waits++;present_reason=8;qa_stage(8);double start=now();
    const double end=start+timeout*.001;
    IdleBackbuffer idle_backup;
    auto remaining_ms=[&]()->DWORD{return timeout==INFINITE?INFINITE:
        (DWORD)std::max(0.,std::ceil((end-now())*1000.));};
    if(output_timer){
        HANDLE handles[]={handle,output_timer};
        for(;;){double t=now();DWORD remaining=INFINITE;
            double slot=next_output;
            if(timeout!=INFINITE&&deck_field_or_world_60())
                slot=presentation_clock.wait_slot(next_output,t,end,output_period());
            if(timeout!=INFINITE){
                remaining=remaining_ms();
                if(!presentation_clock.fits_wait(std::max(t,slot),end))return real_wait(handle,remaining);
            }
            LARGE_INTEGER due;due.QuadPart=-(LONGLONG)std::max(1.,std::ceil((slot-t)*10000000.));
            if(!SetWaitableTimer(output_timer,&due,0,nullptr,nullptr,FALSE))break;
            DWORD result=WaitForMultipleObjects(2,handles,FALSE,remaining);
            if(result==WAIT_OBJECT_0)return WAIT_OBJECT_0;
            if(result==WAIT_TIMEOUT||result==WAIT_FAILED)return result;
            if(result!=WAIT_OBJECT_0+1)return WAIT_FAILED;
            if(timeout!=INFINITE&&!presentation_clock.fits_wait(now(),end))return real_wait(handle,remaining_ms());
            try{if(!present_during_wait())return real_wait(handle,remaining_ms());}catch(const std::exception&e){log(e.what());log("\n");can_present=false;
                return real_wait(handle,remaining_ms());}
        }
    }
    for(;;){double t=now();DWORD slice=(DWORD)std::clamp((next_output-t)*1000.,1.,8.);
        if(timeout!=INFINITE){
            DWORD remaining=remaining_ms();
            if(!presentation_clock.fits_wait(std::max(t,next_output),end))return real_wait(handle,remaining);
            slice=std::min(slice,remaining);
        }
        DWORD result=real_wait(handle,slice);if(result!=WAIT_TIMEOUT)return result;
        if(timeout!=INFINITE&&!presentation_clock.fits_wait(now(),end))return real_wait(handle,remaining_ms());
        if(now()>=next_output){try{if(!present_during_wait())return real_wait(handle,remaining_ms());}catch(const std::exception&e){log(e.what());log("\n");can_present=false;return real_wait(handle,remaining_ms());}}
    }
}
// FFVIII's in-game Exit recreates its GL context while retaining the process.
// The driver has already destroyed the old objects when this is called. Drop
// their names without GL deletes: a new context may reuse exactly those names.
static void forget_deleted_context(){
    retro_panel_draw::forget();
    update_notice::tile={};
    filter_notice::tile={};
    fps_counter::forget();
    atlas_detail_texture=0;atlas_allocation_attempted=false;native_atlas_view=unread_atlas_view;deck_draw_mode=unknown_draw_mode;deck_world={};world_state::state={};world_state::tracking=false;
    retro_display::forget();
    composed_screen={};composed_presenting=false;
    encounter_background={};encounter_previous_screen={};scene_edge_sample={};encounter_feedback=0;encounter_blending=false;
    deck_source_budget={};deck_native_layout_wait=false;world_capture_time=0;world_frame_stats={};
    world_original_frames=0;world_original_intervals=0;
    if(deck_renderer&&deck_cadence.event_count)deck_cadence.report();
    deck_cadence={};deck_black={};deck_output={};deck_needs_native_swap=false;
    world_readback={};
    vertex_policy={};
    field_prefix={};vertex_stream=0;
    can_present=false;loaded=false;context=nullptr;dc=nullptr;thread=0;
    building={};previous={};current={};draw_storage={};texture_cache.clear();recognized.clear();spare_textures={};
    replay_targets.clear();replay_depth.clear();replay_textures.clear();outgoing_draws.clear();checkpoint_outgoing.clear();
    test_target={};backup={};reference_target={};parity_samples={};encounter_native={};
    for(auto&s:field_blur::levels)s={};field_blur::isolated_edge={};for(auto&s:infirmary::sheets)s={};
#ifdef GEO_AUTOTEST
    test_older={};previous_reference={};
#else
    qa_tiny={};
#endif
#ifdef GEO_NATIVE_CAPTURE
    AcquireSRWLockExclusive(&native_pose::lock);
    native_pose::pending.clear();native_pose::calls=0;native_pose::accepted=0;native_pose::overflow=false;
    ReleaseSRWLockExclusive(&native_pose::lock);
#endif
    camera_motion={};presentation_clock={};deck_wait_recovery={};prepared_previous=false;matching_checkpoint=nullptr;
    presentation_mode=-1;capture_target=0;test_capture_requested=false;
    origin=next_output=last_swap=previous_origin=0;period=previous_period=1./30.;
    width=height=0;interval_changed=false;set_interval=nullptr;deck_interval={};
    windows_interval_until=windows_interval_retry=0;
    texture_dump::context_lost();
    log("render context deleted; discarded old scene and GPU caches, ready to reinitialize\n");
}
static BOOL WINAPI delete_context_hook(HGLRC rc){
    const bool owned=loaded&&rc==context;
    const BOOL result=real_delete_context(rc);
    if(result&&owned)forget_deleted_context();
    return result;
}
static FARPROC WINAPI get_proc_address_hook(HMODULE module,LPCSTR name){
    FARPROC result=real_get_proc_address(module,name);
    if(result&&(uintptr_t)name>65535&&!strcmp(name,"XInputGetState")&&
       (module==GetModuleHandleW(L"xinput1_4.dll")||module==GetModuleHandleW(L"xinput1_3.dll")||
        module==GetModuleHandleW(L"xinput9_1_0.dll")||module==GetModuleHandleW(L"xinput1_2.dll")||
        module==GetModuleHandleW(L"xinput1_1.dll")))return (FARPROC)(uintptr_t)retro_panel::glfw_pad;
    // GLFW loads WGL dynamically on this build; other builds may import it.
    if(result&&(uintptr_t)name>65535&&module==GetModuleHandleA("opengl32.dll")&&
       !strcmp(name,"wglDeleteContext")){
        real_delete_context=(BOOL(WINAPI*)(HGLRC))result;
        log("observing dynamically loaded WGL context deletion\n");
        return (FARPROC)(uintptr_t)delete_context_hook;
    }
    return result;
}
static bool hook(HMODULE module,const char*dll,const char*function,void*replacement,void**original){
    BYTE*base=(BYTE*)module;auto dos=(IMAGE_DOS_HEADER*)base;demand(dos->e_magic==IMAGE_DOS_SIGNATURE,"invalid module");
    auto nt=(IMAGE_NT_HEADERS32*)(base+dos->e_lfanew);demand(nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC,"expected32bit module");
    auto desc=(IMAGE_IMPORT_DESCRIPTOR*)(base+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;desc->Name;desc++){if(_stricmp((char*)base+desc->Name,dll))continue;
        auto lookup=(IMAGE_THUNK_DATA32*)(base+desc->OriginalFirstThunk);auto iat=(IMAGE_THUNK_DATA32*)(base+desc->FirstThunk);
        for(;lookup->u1.AddressOfData;lookup++,iat++){if(IMAGE_SNAP_BY_ORDINAL32(lookup->u1.Ordinal))continue;
            auto name=(IMAGE_IMPORT_BY_NAME*)(base+lookup->u1.AddressOfData);if(strcmp((char*)name->Name,function))continue;
            DWORD old;if(!VirtualProtect(iat,sizeof(*iat),PAGE_READWRITE,&old))return false;
            *original=(void*)(uintptr_t)iat->u1.Function;InterlockedExchange((LONG*)&iat->u1.Function,(LONG)(uintptr_t)replacement);
            DWORD ignored;VirtualProtect(iat,sizeof(*iat),old,&ignored);return true;}}
    return false;
}
// Engine calls that change the cached fixed-function state. Each one
// updates the cached copy the same way the driver updates its own state.
#define FIXED_OBSERVER(name,params,args,update) \
    static void (APIENTRY *real_fixed_##name)params=name; \
    static void APIENTRY fixed_##name params{real_fixed_##name args;if(fixed_cache_valid){auto& f=fixed_cache;update}}
static GLboolean* fixed_capability(GLenum cap){
    auto& f=fixed_cache;
    switch(cap){
    case GL_DEPTH_TEST:return &f.depth;case GL_BLEND:return &f.blend;case GL_CULL_FACE:return &f.cull;
    case GL_ALPHA_TEST:return &f.alpha;case GL_SCISSOR_TEST:return &f.scissor_on;case GL_COLOR_LOGIC_OP:return &f.logic_on;
    case GL_POLYGON_OFFSET_FILL:return &f.offset_fill;case GL_FRAMEBUFFER_SRGB:return &f.srgb;
    case GL_STENCIL_TEST:return &f.extra[0];case GL_FOG:return &f.extra[1];case GL_LIGHTING:return &f.extra[2];
    case GL_TEXTURE_2D:{
        const GLint active=tracked_active_texture();
        const int unit=active-GL_TEXTURE0;
        if(unit<0||unit>=4){fixed_cache_valid=false;return nullptr;}
        return &f.texture[unit];
    }
    default:
        if(cap>=GL_CLIP_PLANE0&&cap<GL_CLIP_PLANE0+6){fixed_cache_valid=false;return nullptr;}
        return nullptr;
    }
}
static float clamp_unit(float v){return v<0?0:v>1?1:v;}
FIXED_OBSERVER(glEnable,(GLenum a),(a),if(auto* cap=fixed_capability(a))*cap=GL_TRUE;)
FIXED_OBSERVER(glDisable,(GLenum a),(a),if(auto* cap=fixed_capability(a))*cap=GL_FALSE;)
FIXED_OBSERVER(glFrontFace,(GLenum a),(a),f.front_face=GLint(a);)
FIXED_OBSERVER(glShadeModel,(GLenum a),(a),f.shade=GLint(a);)
FIXED_OBSERVER(glDepthFunc,(GLenum a),(a),f.depth_func=GLint(a);)
FIXED_OBSERVER(glAlphaFunc,(GLenum a,GLclampf b),(a,b),f.alpha_func=GLint(a);f.alpha_ref=clamp_unit(b);)
FIXED_OBSERVER(glClearColor,(GLclampf a,GLclampf b,GLclampf c,GLclampf d),(a,b,c,d),++fixed_forgets[1];fixed_cache_valid=false;(void)f;)
FIXED_OBSERVER(glClearDepth,(GLclampd a),(a),++fixed_forgets[2];fixed_cache_valid=false;(void)f;)
FIXED_OBSERVER(glPolygonMode,(GLenum a,GLenum b),(a,b),if(a==GL_FRONT_AND_BACK)f.polygon[0]=f.polygon[1]=GLint(b);else fixed_cache_valid=false;)
FIXED_OBSERVER(glColorMask,(GLboolean a,GLboolean b,GLboolean c,GLboolean d),(a,b,c,d),f.mask[0]=a!=0;f.mask[1]=b!=0;f.mask[2]=c!=0;f.mask[3]=d!=0;)
FIXED_OBSERVER(glDepthMask,(GLboolean a),(a),f.depth_mask=a!=0;)
FIXED_OBSERVER(glDepthRange,(GLclampd a,GLclampd b),(a,b),++fixed_forgets[3];fixed_cache_valid=false;(void)f;)
FIXED_OBSERVER(glLineWidth,(GLfloat a),(a),++fixed_forgets[4];fixed_cache_valid=false;(void)f;)
FIXED_OBSERVER(glViewport,(GLint a,GLint b,GLsizei c,GLsizei d),(a,b,c,d),if(c>=0&&d>=0){f.viewport[0]=a;f.viewport[1]=b;f.viewport[2]=c;f.viewport[3]=d;}else fixed_cache_valid=false;)
FIXED_OBSERVER(glScissor,(GLint a,GLint b,GLsizei c,GLsizei d),(a,b,c,d),if(c>=0&&d>=0){f.scissor[0]=a;f.scissor[1]=b;f.scissor[2]=c;f.scissor[3]=d;}else fixed_cache_valid=false;)
// The engine's attribute restores: see pop_attrib_hook.
static void (APIENTRY *real_fixed_glPopAttrib)()=glPopAttrib;
// A restored transform group can change the matrix mode while the fixed
// state itself is already unknown.
static void APIENTRY fixed_pop_attrib_matrices(){
    real_fixed_glPopAttrib();
    if(!engine_pushes_observed)forget_fixed_state();
}
FIXED_OBSERVER(glBlendFunc,(GLenum a,GLenum b),(a,b),f.src_rgb=f.src_alpha=GLint(a);f.dst_rgb=f.dst_alpha=GLint(b);)
FIXED_OBSERVER(glClearStencil,(GLint a),(a),fixed_cache_valid=false;(void)f;)
#undef FIXED_OBSERVER
static void (APIENTRY *real_stencil_func)(GLenum,GLint,GLuint)=glStencilFunc;
static void (APIENTRY *real_stencil_op)(GLenum,GLenum,GLenum)=glStencilOp;
static void (APIENTRY *real_stencil_mask)(GLuint)=glStencilMask;
static void APIENTRY stencil_func_observer(GLenum func,GLint ref,GLuint mask){
    real_stencil_func(func,ref,mask);
    auto& c=stencil_cache;if(!c.known)return;
    if(ref<0||ref>0xFF){c.known=false;return;}
    for(auto& face:c.face){face[0]=GLint(func);face[1]=ref;face[2]=GLint(mask);}
}
static void APIENTRY stencil_op_observer(GLenum fail,GLenum depth_fail,GLenum pass){
    real_stencil_op(fail,depth_fail,pass);
    auto& c=stencil_cache;if(!c.known)return;
    for(auto& face:c.face){face[3]=GLint(fail);face[4]=GLint(depth_fail);face[5]=GLint(pass);}
}
static void APIENTRY stencil_mask_observer(GLuint mask){
    real_stencil_mask(mask);
    auto& c=stencil_cache;if(!c.known)return;
    for(auto& face:c.face)face[6]=GLint(mask);
}
// The engine pushes a few attribute groups around its own passes. A copy of
// the followed state taken at the push lets the matching restore bring back
// exactly the pushed groups; everything else stays as followed.
struct EngineAttributes {GLbitfield mask=0;bool fixed=false,stencil=false;FixedRead state;GLint stencil_face[2][7];};
static std::vector<EngineAttributes> engine_fixed_stack;
static void restore_fixed_groups(const FixedRead& o,GLbitfield m){
    auto& f=fixed_cache;
#define KEEP(x) memcpy(&f.x,&o.x,sizeof(f.x));
    if(m&GL_ENABLE_BIT){KEEP(clip)KEEP(depth)KEEP(blend)KEEP(cull)KEEP(alpha)KEEP(scissor_on)KEEP(logic_on)KEEP(offset_fill)KEEP(srgb)KEEP(texture)KEEP(extra)}
    if(m&GL_SCISSOR_BIT){KEEP(scissor)KEEP(scissor_on)}
    if(m&GL_VIEWPORT_BIT){KEEP(viewport)KEEP(depth_range)}
    if(m&GL_DEPTH_BUFFER_BIT){KEEP(depth)KEEP(depth_func)KEEP(clear_depth)KEEP(depth_mask)}
    if(m&GL_TEXTURE_BIT){KEEP(texture)KEEP(env)}
    if(m&GL_COLOR_BUFFER_BIT){KEEP(alpha)KEEP(alpha_func)KEEP(alpha_ref)KEEP(blend)KEEP(src_rgb)KEEP(dst_rgb)KEEP(src_alpha)KEEP(dst_alpha)
        KEEP(eq_rgb)KEEP(eq_alpha)KEEP(blend_color)KEEP(logic_on)KEEP(logic)KEEP(mask)KEEP(clear_color)KEEP(srgb)}
    if(m&GL_STENCIL_BUFFER_BIT){f.extra[0]=o.extra[0];KEEP(clear_stencil)}
    if(m&GL_POLYGON_BIT){KEEP(cull)KEEP(cull_face)KEEP(front_face)KEEP(polygon)KEEP(offset_factor)KEEP(offset_units)KEEP(offset_fill)}
    if(m&GL_LINE_BIT){KEEP(line_width)}
    if(m&GL_POINT_BIT){KEEP(point_size)}
    if(m&GL_LIGHTING_BIT){KEEP(shade)f.extra[2]=o.extra[2];}
    if(m&GL_FOG_BIT){f.extra[1]=o.extra[1];}
    if(m&GL_TRANSFORM_BIT){KEEP(clip)}
#undef KEEP
}
static void APIENTRY push_attrib_hook(GLbitfield mask){
    real_push_attrib(mask);
    pushed_attributes(engine_attrib_stack,mask);++engine_push_masks[mask];
    EngineAttributes saved;saved.mask=mask;saved.fixed=fixed_cache_valid;
    if(saved.fixed)saved.state=fixed_cache;
    saved.stencil=stencil_cache.known;
    if(saved.stencil)memcpy(saved.stencil_face,stencil_cache.face,sizeof(saved.stencil_face));
    if(engine_fixed_stack.size()<64)engine_fixed_stack.push_back(saved);else engine_fixed_stack.clear();
}
static void APIENTRY pop_attrib_hook(){
    ++parameter_events.engine_pop;
    real_pop_attrib();
    if(!engine_pushes_observed){parameter_cache.clear();forget_bindings();return;}
    popped_attributes(engine_attrib_stack);
    if(engine_fixed_stack.empty()){forget_fixed_state();return;}
    const EngineAttributes saved=engine_fixed_stack.back();engine_fixed_stack.pop_back();
    const GLbitfield m=saved.mask;
    if(fixed_cache_valid&&saved.fixed)restore_fixed_groups(saved.state,m);
    else fixed_cache_valid=false;
    if(m&GL_STENCIL_BUFFER_BIT){
        stencil_cache.known=saved.stencil;
        if(saved.stencil)memcpy(stencil_cache.face,saved.stencil_face,sizeof(saved.stencil_face));
    }
    // The transform group restores the matrix mode; the texture group the
    // active unit, which popped_attributes already set.
    if(m&GL_TRANSFORM_BIT)matrix_cache.mode_known=false;
}
static float* current_matrix(){
    auto& mc=matrix_cache;
    if(!mc.mode_known){mc.model=mc.projection=mc.texture=false;return nullptr;}
    if(mc.mode==GL_MODELVIEW){mc.model=true;return mc.m;}
    if(mc.mode==GL_PROJECTION){mc.projection=true;return mc.p;}
    if(mc.mode==GL_TEXTURE)mc.texture=false;
    return nullptr;
}
static void forget_current_matrix(){
    auto& mc=matrix_cache;
    if(!mc.mode_known)mc.model=mc.projection=mc.texture=false;
    else if(mc.mode==GL_MODELVIEW)mc.model=false;
    else if(mc.mode==GL_PROJECTION)mc.projection=false;
    else if(mc.mode==GL_TEXTURE)mc.texture=false;
}
static void (APIENTRY *real_matrix_mode)(GLenum)=glMatrixMode;
static void (APIENTRY *real_load_matrix)(const GLfloat*)=glLoadMatrixf;
static void (APIENTRY *real_load_identity)()=glLoadIdentity;
static void (APIENTRY *real_ortho)(GLdouble,GLdouble,GLdouble,GLdouble,GLdouble,GLdouble)=glOrtho;
static void (APIENTRY *real_pop_matrix)()=glPopMatrix;
static void APIENTRY matrix_mode_observer(GLenum mode){
    real_matrix_mode(mode);
    if(mode==GL_MODELVIEW||mode==GL_PROJECTION||mode==GL_TEXTURE){matrix_cache.mode=GLint(mode);matrix_cache.mode_known=true;}
    else forget_fixed_state();
}
static void APIENTRY load_matrix_observer(const GLfloat* m){
    real_load_matrix(m);
    if(float* target=current_matrix())memcpy(target,m,16*sizeof(float));
}
static void APIENTRY load_identity_observer(){
    real_load_identity();
    if(float* target=current_matrix()){memset(target,0,16*sizeof(float));target[0]=target[5]=target[10]=target[15]=1;}
}
static void APIENTRY ortho_observer(GLdouble a,GLdouble b,GLdouble c,GLdouble d,GLdouble e,GLdouble f){
    real_ortho(a,b,c,d,e,f);forget_current_matrix();
}
static void APIENTRY pop_matrix_observer(){
    real_pop_matrix();forget_current_matrix();
}
static bool install_fixed_observers(){
#define FIXED_HOOK(name) hook(engine,"OPENGL32.dll",#name,(void*)fixed_##name,(void**)&real_fixed_##name)
    return FIXED_HOOK(glEnable)&&FIXED_HOOK(glDisable)&&FIXED_HOOK(glFrontFace)&&FIXED_HOOK(glShadeModel)&&
        FIXED_HOOK(glDepthFunc)&&FIXED_HOOK(glAlphaFunc)&&FIXED_HOOK(glClearColor)&&FIXED_HOOK(glClearDepth)&&
        FIXED_HOOK(glPolygonMode)&&FIXED_HOOK(glColorMask)&&FIXED_HOOK(glDepthMask)&&FIXED_HOOK(glDepthRange)&&
        FIXED_HOOK(glLineWidth)&&FIXED_HOOK(glViewport)&&FIXED_HOOK(glScissor)&&hook(engine,"OPENGL32.dll","glPopAttrib",(void*)fixed_pop_attrib_matrices,(void**)&real_fixed_glPopAttrib)&&
        FIXED_HOOK(glBlendFunc)&&
        hook(engine,"OPENGL32.dll","glMatrixMode",(void*)matrix_mode_observer,(void**)&real_matrix_mode)&&
        hook(engine,"OPENGL32.dll","glLoadMatrixf",(void*)load_matrix_observer,(void**)&real_load_matrix)&&
        hook(engine,"OPENGL32.dll","glLoadIdentity",(void*)load_identity_observer,(void**)&real_load_identity)&&
        hook(engine,"OPENGL32.dll","glOrtho",(void*)ortho_observer,(void**)&real_ortho)&&
        hook(engine,"OPENGL32.dll","glPopMatrix",(void*)pop_matrix_observer,(void**)&real_pop_matrix);
#undef FIXED_HOOK
}
static bool own_texture_names_observed(){
    HMODULE self=nullptr;
    if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&own_gen_textures_hook,&self))return false;
    return hook(self,"OPENGL32.dll","glGenTextures",(void*)own_gen_textures_hook,(void**)&own_gen_textures)&&
        hook(self,"OPENGL32.dll","glDeleteTextures",(void*)own_delete_textures_hook,(void**)&own_delete_textures);
}
// Every texture bind, parameter set and attribute restore of the mod itself.
static bool own_texture_state_observed(){
    HMODULE self=nullptr;
    if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&own_bind_texture_hook,&self))return false;
    bool ok=hook(self,"OPENGL32.dll","glBindTexture",(void*)own_bind_texture_hook,(void**)&own_bind_texture)&&
        hook(self,"OPENGL32.dll","glTexParameteri",(void*)own_tex_parameteri_hook,(void**)&own_tex_parameteri)&&
        hook(self,"OPENGL32.dll","glTexParameterf",(void*)own_tex_parameterf_hook,(void**)&own_tex_parameterf)&&
        hook(self,"OPENGL32.dll","glTexParameterfv",(void*)own_tex_parameterfv_hook,(void**)&own_tex_parameterfv)&&
        hook(self,"OPENGL32.dll","glPushAttrib",(void*)own_push_attrib_hook,(void**)&own_push_attrib)&&
        hook(self,"OPENGL32.dll","glPopAttrib",(void*)own_pop_attrib_hook,(void**)&own_pop_attrib);
    // Not every build imports the integer vector form.
    hook(self,"OPENGL32.dll","glTexParameteriv",(void*)own_tex_parameteriv_hook,(void**)&own_tex_parameteriv);
    return ok;
}
#include "steam_license.h"
static DWORD WINAPI initialize(void* module){
    char path[MAX_PATH];GetModuleFileNameA(NULL,path,MAX_PATH);char*leaf=strrchr(path,'\\');if(!leaf||_stricmp(leaf+1,"FFVIII.exe"))return 0;
#ifdef GEO_NATIVE_CAPTURE
    if(update_slots::load_newer(static_cast<HMODULE>(module),update_version::channel,update_version::build))return 0;
#endif
    for(int i=0;i<200&&!engine;i++){
        for(const auto& layout:engine_layouts){
            if(const HMODULE found=GetModuleHandleW(layout.file)){
                engine_layout=&layout;
                engine=found;
                break;
            }
        }
        if(!engine)Sleep(50);
    }
    // Retain the failed session when the player reopens the menu after a crash.
    MoveFileExW(L"FF8_geometry.log",L"FF8_geometry.previous.log",MOVEFILE_REPLACE_EXISTING);
    FILE*f=fopen("FF8_geometry.log","a");if(f){
        fputs(deck_renderer?
#ifdef GEO_STEAM_DECK
            "FF8 Reborn Steam Deck - Original / 30 / 60 FPS from the game engine itself, F8 opens live settings\n":
#else
            "FF8 Reborn Windows, direct renderer - Original / 30 / 60 FPS from the game engine itself, F8 opens live settings\n":
#endif
            "FFVIII - indexed geometry, verified native source frames; F8 opens live settings\n",f);
        fclose(f);
    }
#ifdef GEO_NATIVE_CAPTURE
    log("FF8 Reborn ");log(update_version::channel);log(" ");log(update_version::tag);log("\n");
#endif
    if(!engine){log("FF8 Reborn inactive: game engine did not load.\n");return 0;}
    log("Game engine: ");log(engine_layout->label);log("\n");
    if(!matches_engine(reinterpret_cast<const BYTE*>(engine),*engine_layout)){
        log("FF8 Reborn inactive: unsupported engine build.\n");
        return 0;
    }
    menu_locale::initialize(engine_layout==&engine_layouts[1]);
    retro_panel::report_action=bug_report::open;
    const GameStore store=game_store(reinterpret_cast<const BYTE*>(engine),*engine_layout);
    if(store==GameStore::gog){
        // GOG sells the game without DRM: there is no session to ask. Its steam_api.dll is an adapter
        // for Galaxy and faults on the questions below, so they are never sent to it.
        log("Game store: GOG\n");
    } else {
        SteamLicense license=steam_license();
        for(int retry=0;license==SteamLicense::waiting&&retry<240;++retry){
            Sleep(250);license=steam_license();
        }
        if(license!=SteamLicense::owned){
            log("FF8 Reborn inactive: launch the Steam edition with the account that owns FINAL FANTASY VIII Remastered.\n");
            return 0;
        }
    }
#ifdef GEO_NATIVE_CAPTURE
    mod_update::setup(static_cast<HMODULE>(module));
    texture_pack::setup(static_cast<HMODULE>(module));
#endif
    wchar_t exePath[MAX_PATH]={};
    const DWORD length=GetModuleFileNameW(NULL,exePath,MAX_PATH);
    if(length>0&&length<MAX_PATH){
        retro_ini_path=exePath;
        retro_ini_path.resize(retro_ini_path.find_last_of(L"\\/")+1);
        retro_ini_path+=L"FF8-Horizonte.ini";
        display_settings.load(retro_ini_path.c_str());
    }
    char config[160];snprintf(config,sizeof(config),"Horizonte: FPS=%d Wide=%d BattleMenus=%d Menus=%d Atlas=%d FieldSides=%d\n",display_settings.fps_setting,display_settings.wide,display_settings.wide_battle_menus,display_settings.wide_menus,display_settings.atlas,display_settings.field_sides);log(config);
    if(display_settings.retro.active())log(display_settings.retro.mode==2?"Retro CRT filter enabled\n":"Retro pixel filter enabled\n");

    diagnostic_trace=GetFileAttributesA("FF8_geometry_trace.enabled")!=INVALID_FILE_ATTRIBUTES;
    slow_capture_test=GetFileAttributesA("FF8_geometry_slow_capture.enabled")!=INVALID_FILE_ATTRIBUTES;
    if(slow_capture_test)log("diagnostic slow capture enabled: 0.5 ms per captured draw\n");
    cache_check=GetFileAttributesA("FF8_geometry_cache_check.enabled")!=INVALID_FILE_ATTRIBUTES;
    capture_cache_off=GetFileAttributesA("FF8_geometry_no_capture_cache.enabled")!=INVALID_FILE_ATTRIBUTES;
    if(cache_check)log("diagnostic cache check enabled\n");
    foreign_error_test=GetFileAttributesA("FF8_geometry_foreign_error.enabled")!=INVALID_FILE_ATTRIBUTES;
    if(foreign_error_test)log("diagnostic foreign GL error at every game draw\n");
#ifdef GEO_NATIVE_CAPTURE
    engine_rate::load();
    engine_rate_stats=engine_rate::stats;
    display_settings.engine_ready=engine_rate::test&&!engine_rate::fixed;display_settings.engine_select=engine_rate::select;
    display_settings.select_fps(display_settings.fps_setting);
#endif
    const bool query_count=GetFileAttributesA("FF8_geometry_query_count.enabled")!=INVALID_FILE_ATTRIBUTES;
    slow_query_test=GetFileAttributesA("FF8_geometry_slow_queries.enabled")!=INVALID_FILE_ATTRIBUTES;
    if(query_count||slow_query_test){
        HMODULE self=nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&diagnostic_query,&self);
        const bool counted=self&&hook(self,"OPENGL32.dll","glGetIntegerv",(void*)diagnostic_get_integerv,(void**)&real_get_integerv)&&
            hook(self,"OPENGL32.dll","glGetFloatv",(void*)diagnostic_get_floatv,(void**)&real_get_floatv)&&
            hook(self,"OPENGL32.dll","glGetBooleanv",(void*)diagnostic_get_booleanv,(void**)&real_get_booleanv)&&
            hook(self,"OPENGL32.dll","glIsEnabled",(void*)diagnostic_is_enabled,(void**)&real_is_enabled)&&
            hook(self,"OPENGL32.dll","glGetPointerv",(void*)diagnostic_get_pointerv,(void**)&real_get_pointerv)&&
            hook(self,"OPENGL32.dll","glGetTexParameteriv",(void*)diagnostic_get_tex_parameteriv,(void**)&real_get_tex_parameteriv);
        if(slow_query_test){
            // The marker may hold the delay in microseconds.
            if(FILE* f=fopen("FF8_geometry_slow_queries.enabled","rb")){int us=0;if(fscanf(f,"%d",&us)==1&&us>0&&us<1000)slow_query_seconds=us*1e-6;fclose(f);}
        }
        char described[96];snprintf(described,sizeof(described),"diagnostic slow driver queries: %.3f ms each\n",slow_query_seconds*1000);
        log(!counted?"diagnostic query count unavailable\n":slow_query_test?described:"diagnostic query count enabled\n");
        if(!counted)slow_query_test=false;
    }
    if(deck_renderer)
        deck_output_diagnostics=GetFileAttributesA("FF8_geometry_output_probe.enabled")!=INVALID_FILE_ATTRIBUTES;
    accessibility_test=GetFileAttributesA("FF8_geometry_test_input.enabled")!=INVALID_FILE_ATTRIBUTES;
    // An explicitly armed capture runs for this launch only.
    stride_trace::enabled=DeleteFileA("FF8_geometry_stride_test.enabled")!=FALSE;
#ifdef GEO_NATIVE_CAPTURE
    log(install_game_delay()?"native delay budget enabled\n":"native delay unchanged\n");
    if(engine_rate::test)own_plain_delays();
    log(native_pose::install()?"native battle projection observer enabled\n":"native projection call unrecognized; observer disabled\n");
    log(native_pose::install_foot()?"world character projection observer enabled\n":"world character projection unavailable\n");
    {
        log(native_pose::install_stage()?"battle stage direction-aware widescreen clip enabled\n":"battle stage call unrecognized\n");
        log(native_pose::install_world()?"world wide clipping enabled\n":"world wide clipping unavailable\n");
    }
#endif
    try{
        if(deck_renderer){
            using namespace world_state;
            observing=
                hook(engine,"OPENGL32.dll","glViewport",(void*)world_state::viewport,(void**)&viewport_original)&&
                hook(engine,"OPENGL32.dll","glScissor",(void*)world_state::scissor,(void**)&scissor_original)&&
                hook(engine,"OPENGL32.dll","glMatrixMode",(void*)world_state::mode,(void**)&mode_original)&&
                hook(engine,"OPENGL32.dll","glLoadMatrixf",(void*)world_state::load,(void**)&load_original)&&
                hook(engine,"OPENGL32.dll","glLoadIdentity",(void*)world_state::identity,(void**)&identity_original)&&
                hook(engine,"OPENGL32.dll","glOrtho",(void*)world_state::ortho,(void**)&ortho_original)&&
                hook(engine,"OPENGL32.dll","glPopMatrix",(void*)world_state::pop,(void**)&pop_original)&&
                hook(engine,"OPENGL32.dll","glPopAttrib",(void*)world_state::attrib,(void**)&attrib_original)&&
                hook(engine,"OPENGL32.dll","glEnable",(void*)world_state::enable,(void**)&enable_original)&&
                hook(engine,"OPENGL32.dll","glDisable",(void*)world_state::disable,(void**)&disable_original)&&
                hook(engine,"OPENGL32.dll","glEnableClientState",(void*)world_state::client_enable,(void**)&client_enable_original)&&
                hook(engine,"OPENGL32.dll","glVertexPointer",(void*)world_state::vertex,(void**)&vertex_original);
        }
        demand(hook(engine,"OPENGL32.dll","glDrawElements",(void*)draw_hook,(void**)&real_draw),"draw import missing");
        demand(hook(engine,"OPENGL32.dll","glClear",(void*)clear_hook,(void**)&real_clear),"clear import missing");
        demand(hook(engine,"OPENGL32.dll","glTexImage2D",(void*)tex_image_hook,(void**)&real_tex_image),"texture image import missing");
        demand(hook(engine,"OPENGL32.dll","glTexSubImage2D",(void*)tex_subimage_hook,(void**)&real_tex_subimage),"texture update import missing");
        demand(hook(engine,"OPENGL32.dll","glCopyTexImage2D",(void*)copy_tex_hook,(void**)&real_copy_tex),"texture copy import missing");
        demand(hook(engine,"OPENGL32.dll","glDeleteTextures",(void*)delete_textures_hook,(void**)&real_delete_textures),"texture delete import missing");
        if(!deck_renderer){
            // Without both observers the parameter cache must stay off.
            const bool parameters=hook(engine,"OPENGL32.dll","glTexParameteri",(void*)tex_parameteri_hook,(void**)&real_tex_parameteri)&&
                hook(engine,"OPENGL32.dll","glPopAttrib",(void*)pop_attrib_hook,(void**)&real_pop_attrib)&&
                hook(engine,"OPENGL32.dll","glBindTexture",(void*)bind_texture_hook,(void**)&real_bind_texture)&&
                hook(engine,"OPENGL32.dll","glGenTextures",(void*)gen_textures_hook,(void**)&real_gen_textures)&&
                own_texture_names_observed();
            parameter_cache_enabled=parameters&&!capture_cache_off;
            // Other parameter forms, where the engine imports them.
            hook(engine,"OPENGL32.dll","glTexParameterf",(void*)tex_parameterf_hook,(void**)&real_tex_parameterf);
            hook(engine,"OPENGL32.dll","glTexParameterfv",(void*)tex_parameterfv_hook,(void**)&real_tex_parameterfv);
            hook(engine,"OPENGL32.dll","glTexParameteriv",(void*)tex_parameteriv_hook,(void**)&real_tex_parameteriv);
            own_texture_state=own_texture_state_observed();
            engine_pushes_observed=hook(engine,"OPENGL32.dll","glPushAttrib",(void*)push_attrib_hook,(void**)&real_push_attrib);
            binding_tracking=parameters&&own_texture_state&&!capture_cache_off;
            // The engine reaches stencil state only through what it imports
            // and the GLEW separate entries: observe each import it has.
            const char* stencil_imports="";
            if(hook(engine,"OPENGL32.dll","glStencilFunc",(void*)stencil_func_observer,(void**)&real_stencil_func))stencil_imports="func";
            if(hook(engine,"OPENGL32.dll","glStencilOp",(void*)stencil_op_observer,(void**)&real_stencil_op))log("stencil op import observed\n");
            if(hook(engine,"OPENGL32.dll","glStencilMask",(void*)stencil_mask_observer,(void**)&real_stencil_mask))log("stencil mask import observed\n");
            if(hook(engine,"OPENGL32.dll","glClearStencil",(void*)fixed_glClearStencil,(void**)&real_fixed_glClearStencil))log("stencil clear import observed\n");
            if(*stencil_imports)log("stencil func import observed\n");
            stencil_cache_enabled=!capture_cache_off;
            char tracking[128];snprintf(tracking,sizeof(tracking),"texture binding tracking %d | own texture state %d | engine attribute pushes %d | stencil cache %d\n",
                int(binding_tracking),int(own_texture_state),int(engine_pushes_observed),int(stencil_cache_enabled));log(tracking);
            const bool arrays=hook(engine,"OPENGL32.dll","glVertexPointer",(void*)vertex_pointer_hook,(void**)&real_vertex_pointer)&&
                hook(engine,"OPENGL32.dll","glColorPointer",(void*)color_pointer_hook,(void**)&real_color_pointer)&&
                hook(engine,"OPENGL32.dll","glTexCoordPointer",(void*)texcoord_pointer_hook,(void**)&real_texcoord_pointer)&&
                hook(engine,"OPENGL32.dll","glEnableClientState",(void*)enable_client_state_hook,(void**)&real_enable_client_state);
            array_shadow_enabled=arrays&&!capture_cache_off;
            log(array_shadow_enabled?"client array observer enabled\n":"client array observer unavailable\n");
            // Install last so each observer sees the engine call before
            // any earlier hook forwards it.
            fixed_cache_enabled=install_fixed_observers()&&!capture_cache_off;
            log(fixed_cache_enabled?"fixed state cache enabled\n":"fixed state cache unavailable\n");
            log(parameters?"texture parameter cache enabled\n":"texture parameter cache unavailable\n");
        }
        hook(engine,"XINPUT9_1_0.dll","XInputGetState",(void*)retro_panel::game_pad,(void**)&retro_panel::game_read);
        hook(engine,"OPENGL32.dll","wglDeleteContext",(void*)delete_context_hook,(void**)&real_delete_context);
            demand(hook(engine,"KERNEL32.dll","GetProcAddress",(void*)get_proc_address_hook,(void**)&real_get_proc_address),"context lifecycle resolver missing");
        demand(hook(engine,"GDI32.dll","SwapBuffers",(void*)swap_hook,(void**)&real_swap),"swap import missing");
        demand(hook(engine,"KERNEL32.dll","WaitForSingleObject",(void*)wait_hook,(void**)&real_wait),"timer import missing");
        demand(hook(engine,"KERNEL32.dll","Sleep",(void*)sleep_hook,(void**)&real_sleep),"sleep import missing");
        demand(hook(engine,"KERNEL32.dll","QueryPerformanceCounter",(void*)counter_hook,(void**)&real_counter),"clock import missing");
#ifdef GEO_AUTOTEST
        demand(hook(engine,"USER32.dll","PeekMessageW",(void*)test_peek,(void**)&test_real_peek),"test message observation import missing");
#else
        // Optional local accessibility bridge for input with no scan code.
        // In normal play no input hook is installed and no captures are made.
        if(accessibility_test)demand(hook(engine,"USER32.dll","PeekMessageW",(void*)test_peek,(void**)&test_real_peek),"optional accessibility input unavailable");
#endif
        log("geometry hooks ready\n");
    }catch(const std::exception&e){enabled=false;log(e.what());log("\n");}return 0;
}
}
#ifndef GEO_TEST
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID){
    if(reason==DLL_PROCESS_ATTACH){
        DisableThreadLibraryCalls(module);
        HANDLE thread=CreateThread(nullptr,0,geo::initialize,module,0,nullptr);
        if(!thread)return FALSE;
        CloseHandle(thread);
    }
    return TRUE;
}
#endif
