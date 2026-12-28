#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

using namespace geo;
namespace bg=geo::texture_dump::bg;
namespace field=geo::field_background;

// Exercise the real page cache and canvas resize path with a synthetic room
// and a private GL framebuffer. No game, texture pack or save is needed.
static void check_fade(const EngineLayout& edition){
    engine_layout=&edition;
    std::vector<uint32_t> pages(0x3000);
    std::vector<BYTE> memory(8192);
    native_pose::guest_page_table=pages.data();
    native_pose::guest_pages_begin_frame();
    pages[field::fade>>12]=uint32_t(uintptr_t(memory.data()));
    pages[field::phase>>12]=uint32_t(uintptr_t(memory.data()+4096));
    assert((field::previous_id>>12)==(field::phase>>12));
    auto put=[](uint32_t address,uint32_t value,size_t size){
        void* to=native_pose::writable_guest(address,size);assert(to);std::memcpy(to,&value,size);
    };
    const int from=911,to=897;
    put(field::fade,1,1);put(field::previous_id,from,2);put(field::phase,6,4);
    Frame f;f.mode=1;f.travel=Frame::Travel::scene;
    assert(field::displayed(f,to,-1)==to);
    assert(field::displayed(f,to,from+1)==to);
    assert(field::displayed(f,from,from)==from);
    put(field::phase,1,4);assert(field::displayed(f,to,from)==to);
    put(field::phase,6,4);put(field::fade,9,1);assert(field::displayed(f,to,from)==to);
    put(field::fade,1,1);
    const auto page=pages[field::fade>>12];pages[field::fade>>12]=0;
    assert(field::displayed(f,to,from)==to);
    pages[field::fade>>12]=page;
    for(int mode:{0,2,3,6,8}){
        Frame other;other.mode=mode;
        assert(field::displayed(other,to,from)<0);
    }
    Frame movie=f;movie.field_movie=true;assert(field::displayed(movie,to,from)<0);
    Frame save=f;save.opening=Frame::Opening::save_menu;assert(field::displayed(save,to,from)<0);

    Surface canvas;resize(canvas,320,240,false,true);
    pBindFramebuffer(GL_FRAMEBUFFER,canvas.fbo);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);glReadBuffer(GL_COLOR_ATTACHMENT0);
    glViewport(0,0,320,240);
    bg::canvas_note();
    bg::Field room{};
    bg::field=&room;bg::field_now=from;bg::state=1;
    hd_pack_installed=true;display_settings.hd_backgrounds=true;
    const GLint bound=87;
    auto& k=bg::known[bound];k.field=from;k.group=0;k.picture=1;
    auto& s=bg::sharps[bound];s.built=true;s.source=k.picture;
    GLuint tile=0;glGenTextures(1,&tile);s.texture=tile;glBindTexture(GL_TEXTURE_2D,tile);
    bg::frame(from);
    auto dimensions=[&](int scale){
        glBindTexture(GL_TEXTURE_2D,canvas.color);GLint w=0,h=0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);
        assert(w==320*scale&&h==240*scale);
    };
    dimensions(4);
    // Two adjacent pixels distinguish the HD surface from a low-res reallocation.
    glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);glScissor(960,700,1,1);
    glClearColor(1,1,1,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
    for(int i=0;i<90;++i){
        bg::frame(field::displayed(f,to,bg::field_now));
        assert(bg::active&&bg::field_now==from&&bg::page(bound)==tile);
    }
    Frame copy;copy.mode=0;copy.layout_override=1;copy.travel=Frame::Travel::fade;
    bg::frame(field::displayed(copy,to,bg::field_now));
    assert(bg::page(bound)==tile);dimensions(4);
    BYTE pixels[8]{};glReadPixels(960,700,2,1,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    assert(pixels[0]==255&&pixels[4]==0);
    display_settings.hd_backgrounds=false;bg::frame(from);dimensions(1);
    assert(!bg::page(bound));
    display_settings.hd_backgrounds=true;bg::frame(from);dimensions(4);
    put(field::fade,0,1);
    bg::frame(field::displayed(f,to,bg::field_now));
    assert(bg::field_now==to&&!bg::field&&bg::known.empty()&&bg::sharps.empty());
    dimensions(1); // destination has no pack entry in this fixture
    bg::canvas_lost();pBindFramebuffer(GL_FRAMEBUFFER,0);release(canvas);
    native_pose::guest_page_table=nullptr;
}
int main(){
    HWND window=CreateWindowA("STATIC","Field fade",WS_POPUP,0,0,640,480,nullptr,nullptr,GetModuleHandleA(nullptr),nullptr);
    HDC dc=GetDC(window);
    PIXELFORMATDESCRIPTOR format{sizeof(format),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};
    demand(SetPixelFormat(dc,ChoosePixelFormat(dc,&format),&format)&&wglMakeCurrent(dc,wglCreateContext(dc))&&initialize_gl(),"OpenGL context");
    for(const auto& edition:engine_layouts)check_fade(edition);
    std::puts("HD pages and 1280x960 canvas retained through field exit, native release and menu/movie exclusions OK");
}
