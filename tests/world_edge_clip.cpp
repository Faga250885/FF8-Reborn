#define GEO_TEST
#include "../src/geometry.cpp"

using namespace geo;
static constexpr int sw=1280,sh=960;

#ifdef GEO_NATIVE_CAPTURE
static void terrain_batches(){
    namespace mem=native_pose;
    // Exhaust both signed axes, including the exact interval limits. Offset
    // the first record and use an odd count to exercise unaligned pairs and
    // the scalar tail. Every word except the two clip bits must survive.
    constexpr int count=65537;
    std::vector<int16_t> source(4*count+2,-1);
    for(int i=0;i<count;++i){
        auto p=source.data()+1+4*i;
        p[0]=int16_t(i-32768);p[1]=int16_t(32767-i);
        p[2]=int16_t(i*7);p[3]=int16_t(0x8204);
    }
    for(int guard:{0,399,640}){
        const int margin=guard==640?8832:720;
        auto expected=source,actual=source;
        for(int i=0;i<count;++i){
            auto p=expected.data()+1+4*i;
            p[3]=mem::terrain_visibility(p[3],p[0],p[1],margin,guard);
        }
        mem::widen_terrain(actual.data()+1,count,margin,guard);
        demand(expected==actual,"packed terrain visibility differs from scalar");
    }
    // All possible flag words, in both positions of a pair. Both axes are
    // eligible, but a rejected point must keep its original bits.
    for(int offset:{0,1}){
        auto actual=source,expected=source;
        for(int i=0;i<count;++i){
            auto a=actual.data()+1+4*i,b=expected.data()+1+4*i;
            a[0]=b[0]=-1;a[1]=b[1]=1792;
            a[3]=int16_t(i+offset);
            b[3]=mem::terrain_visibility(a[3],a[0],a[1],720,399);
        }
        mem::widen_terrain(actual.data()+1,count,720,399);
        demand(expected==actual,"terrain clip flags changed on an ineligible point");
    }
    // Project across a guest-page boundary, then redirect the second page
    // in the same frame. The old allocation and read-only pages must be safe.
    std::vector<uint32_t> pages(0x3000);
    auto storage=static_cast<BYTE*>(VirtualAlloc(nullptr,5*4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    demand(storage!=nullptr,"test pages");
    DWORD old;
    demand(VirtualProtect(storage+4*4096,4096,PAGE_READONLY,&old),"protect test page");
    mem::guest_page_table=mem::terrain_page_table=pages.data();
    mem::world_original=[](void*){};
    width=1920;height=1080;enabled=window_wide=display_settings.wide=true;
    uint32_t cpu[16]{};cpu[0x2c/4]=0x10000;
    pages[0x10]=uint32_t(uintptr_t(storage));
    for(const auto& layout:engine_layouts){
        engine_layout=&layout;++memory_frame;mem::guest_pages_begin_frame();
        const uint32_t start=layout.terrain_points,block=start>>12;
        pages[block]=uint32_t(uintptr_t(storage+4096));
        const uint32_t n=(4096-(start&4095))/8+3;
        memcpy(storage+4,&n,4);
        for(int page:{2,3,4}){
            pages[block+1]=uint32_t(uintptr_t(storage+page*4096));
            auto previous=reinterpret_cast<int16_t*>(storage+2*4096);
            auto next=reinterpret_cast<int16_t*>(storage+3*4096);
            for(auto p:{previous,next})for(int i=0;i<4;++i){
                p[4*i]=-1;p[4*i+1]=-1;p[4*i+3]=i==1?0x104:4;
            }
            mem::world_projected(cpu);
            demand(previous[3]==(page==2?7:4)&&next[3]==(page==3?7:4),"terrain page remap");
            for(auto p:{previous,next})
                demand(p[7]==0x104&&p[11]==p[3]&&p[15]==4,"terrain flags or tail damaged");
        }
    }
    engine_layout=&engine_layouts[0];mem::world_original=nullptr;
    mem::guest_page_table=mem::terrain_page_table=nullptr;
    VirtualFree(storage,0,MEM_RELEASE);
    ++memory_frame;mem::guest_pages_begin_frame();
}
#endif
static Frame world_scene(int width){
    Frame f;f.mode=2;f.w=width;f.h=1080;
    f.targets[7].w=sw;f.targets[7].h=sh;
    auto& op=f.ops.emplace_back();op.target=7;op.mode=GL_TRIANGLES;
    auto& s=op.state;
    s.viewport[2]=sw;s.viewport[3]=sh;
    s.scissor_on=true;s.scissor[1]=32;s.scissor[2]=sw-1;s.scissor[3]=896;
    glGetFloatv(GL_PROJECTION_MATRIX,s.projection);
    auto& out=f.ops.emplace_back();out.vertices.resize(6);
    out.state.viewport[0]=(width-1440)/2;out.state.viewport[2]=1440;out.state.viewport[3]=1080;
    return f;
}
static bool lit(int x,int y){
    BYTE rgba[4]{};
    glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    return rgba[0]>240;
}
static void check(int width,GLuint framebuffer){
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,640,480,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    auto f=world_scene(width);
    auto& op=f.ops.front();
    auto& s=op.state;
    const WideView view(f,true);
    demand(view.horizontal<1&&view.scene_width==sw,"world projection");
    // A single triangle covers the extended canvas at every aspect tested.
    const GLfloat triangle[][4]={{-2000,-500,0,1},{2640,-500,0,1},{320,2000,0,1}};
    const GLushort ids[]={0,1,2};
    glEnableClientState(GL_VERTEX_ARRAY);glVertexPointer(4,GL_FLOAT,0,triangle);
    for(const auto& bounds:{std::array<int,2>{0,sw},{0,sw-1},{1,sw-2},{2,sw-2},{0,sw-2},{0,sw}}){
        glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);glScissor(bounds[0],32,bounds[1],896);
        draw_world_geometry(view,GL_TRIANGLES,3,GL_UNSIGNED_SHORT,ids,framebuffer,0);
        demand(lit(1,480)&&lit(sw-2,480),"world edges lost when scissor rounded");
        demand(!lit(640,31)&&!lit(640,928),"world vertical clip changed");
        GLint box[4],mode=0;GLfloat p[16];
        glGetIntegerv(GL_SCISSOR_BOX,box);glGetIntegerv(GL_MATRIX_MODE,&mode);glGetFloatv(GL_PROJECTION_MATRIX,p);
        demand(box[0]==bounds[0]&&box[1]==32&&box[2]==bounds[1]&&box[3]==896&&
               mode==GL_MODELVIEW&&p[0]==s.projection[0],"world draw leaked GL state");
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    const auto applied=[&](const WideView& v){
        glScissor(s.scissor[0],s.scissor[1],s.scissor[2],s.scissor[3]);v.apply(op);
        std::array<GLint,4> box{};glGetIntegerv(GL_SCISSOR_BOX,box.data());
        return box;
    };
    demand(applied(view)==std::array<int,4>{0,32,sw,896},"replay world edges");
    s.scissor[2]=sw-3;
    demand(applied(view)[2]<sw-3,"intentional horizontal crop lost");
    s.scissor[2]=sw-1;s.scissor[3]=164;
    demand(applied(view)[2]<sw-1,"short HUD clip expanded");
    s.scissor[3]=896;
    f.w=1440;f.ops.back().state.viewport[0]=0;
    demand(applied(WideView(f,true))[2]==sw-1,"native aspect changed");
    f.w=width;f.ops.back().state.viewport[0]=(width-1440)/2;
    for(int corner:{0,1,3,0,3,2}){
        auto& v=op.vertices.emplace_back();
        v.p[0]=(corner&1)?576:64;v.p[1]=(corner&2)?432:48;
        v.p[2]=.00155f;v.p[3]=1.f/3;
    }
    const WideView atlas(f,true);
    demand(atlas.full_map&&applied(atlas)[2]==sw-1,"atlas clip changed");
    for(auto& v:op.vertices){v.p[0]=v.p[0]==64?372:628;v.p[1]=v.p[1]==48?264:456;}
    const WideView inset(f,true);
    demand(inset.world_map_draw(op)&&applied(inset)[2]<sw-1,"inset map clip expanded");
}
int main()try{
#ifdef GEO_NATIVE_CAPTURE
    terrain_batches();
#endif
    HWND window=CreateWindowA("STATIC","World clip",WS_POPUP,0,0,sw,sh,nullptr,nullptr,GetModuleHandleA(nullptr),nullptr);
    HDC drawable=GetDC(window);
    PIXELFORMATDESCRIPTOR format{sizeof(format),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};
    demand(SetPixelFormat(drawable,ChoosePixelFormat(drawable,&format),&format)&&
           wglMakeCurrent(drawable,wglCreateContext(drawable))&&initialize_gl(),"OpenGL");
    Surface scene;resize(scene,sw,sh,false);
    pBindFramebuffer(GL_FRAMEBUFFER,scene.fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glViewport(0,0,sw,sh);
    for(int w:{1728,1920,2560})check(w,scene.fbo);
    demand(glGetError()==GL_NO_ERROR,"world clip test GL error");
    release(scene);
    const auto rc=wglGetCurrentContext();
    wglMakeCurrent(nullptr,nullptr);wglDeleteContext(rc);ReleaseDC(window,drawable);DestroyWindow(window);
    puts("World terrain edges, direct draw state, replay, atlas and partial HUD clips passed.");
    return 0;
}catch(const std::exception& e){
    fprintf(stderr,"%s\n",e.what());return 1;
}
