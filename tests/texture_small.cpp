// Pages that hold only a few of the pack's tiles: a small texture with a palette of its own gets
// its sharp tiles drawn over the game's own filter pass, in the right place whichever way up the
// pass lays a page; a few stray tiles of a bigger picture (the sea the game redraws) are left alone.
//
// The pass is the game's own: its filter shader is read from the folder FF8_TEXFILTER_DIR names
// (FF8_texfilter.glsl and FF8_texfilter_vertex.glsl, as the mod's shader dump writes them). The
// shader belongs to the game and is not part of this repository: without the folder the test
// says so and passes.
//
// A page the game draws straight from, with no filter pass (the map on the world map's globe): the
// draw samples a sharp copy, the game's binding comes back, and when the game writes beside the
// picture only the tiles that changed are worked out again, in the same copy.
#define GEO_TEST
#undef NDEBUG
#include "../src/geometry.cpp"
#include <cassert>
#include <direct.h>

using namespace geo;
namespace td=texture_dump;

static const int SIDE=td::HT*td::HS;
static uint64_t weights[256];
struct Tile{BYTE texel[16][16][4];BYTE block[16*16][10];};      // the page's texels (BGRA) and the pack's blocks

static unsigned next_random(){static unsigned s=12345;s=s*1664525u+1013904223u;return s>>8;}
// A tile of dim noise, with a white square in its first corner when asked.
static void noise(Tile& t,bool marker){
    for(int y=0;y<16;++y)for(int x=0;x<16;++x){
        const bool white=marker&&x<4&&y<4;
        for(int k=0;k<3;++k)t.texel[y][x][k]=white?255:BYTE(64+(next_random()%12)*8);
        t.texel[y][x][3]=255;
    }
}
static void flat_blocks(Tile& t,BYTE r,BYTE g,BYTE b){
    for(auto& block:t.block){block[0]=block[3]=r;block[1]=block[4]=g;block[2]=block[5]=b;block[6]=block[7]=block[8]=block[9]=0;}
}
static uint64_t key(const Tile& t){
    uint64_t k=0;
    for(int y=0;y<16;++y)for(int x=0;x<16;++x){const BYTE* p=t.texel[y][x];k+=uint64_t((p[2]>>3)|((p[1]>>3)<<5)|((p[0]>>3)<<10))*weights[y*16+x];}
    return k;
}
struct Picture{int tw,th;std::vector<Tile> tiles;};
static void write_pack(const std::vector<Picture>& pictures){
    struct Head{char magic[8];uint32_t tile,scale,pictures,tiles,anchors,stored;} head{{'F','F','8','T','X','H','D','1'},16,4,uint32_t(pictures.size()),0,0,0};
    std::vector<td::HdPicture> table;std::vector<uint64_t> keys;std::vector<uint32_t> data;std::vector<std::pair<uint64_t,uint32_t>> anchors;
    FILE* dat=fopen("FF8_texhd.dat","wb");assert(dat);
    for(const Picture& p:pictures){
        table.push_back({uint32_t(keys.size()),uint16_t(p.tw),uint16_t(p.th)});
        for(const Tile& t:p.tiles){anchors.push_back({key(t),uint32_t(keys.size())});keys.push_back(key(t));data.push_back(uint32_t(data.size()));fwrite(t.block,1,sizeof(t.block),dat);}
    }
    fclose(dat);std::sort(anchors.begin(),anchors.end());
    head.tiles=uint32_t(keys.size());head.anchors=uint32_t(anchors.size());head.stored=uint32_t(data.size());
    FILE* idx=fopen("FF8_texhd.idx","wb");assert(idx);
    fwrite(&head,sizeof(head),1,idx);fwrite(table.data(),sizeof(td::HdPicture),table.size(),idx);fwrite(keys.data(),8,keys.size(),idx);fwrite(data.data(),4,data.size(),idx);
    for(const auto& a:anchors)fwrite(&a.first,8,1,idx);
    for(const auto& a:anchors)fwrite(&a.second,4,1,idx);
    fclose(idx);
}
using Page=std::vector<BYTE>;
static Page blank(){Page page(256*256*4,0);for(size_t i=3;i<page.size();i+=4)page[i]=255;return page;}
static void put(Page& page,const Tile& t,int tx,int ty){
    for(int y=0;y<16;++y)memcpy(&page[(size_t(ty*16+y)*256+tx*16)*4],t.texel[y],16*4);
}
static std::string read_file(const std::string& path){
    FILE* f=fopen(path.c_str(),"rb");if(!f)return {};
    std::string text;char buffer[4096];size_t n;while((n=fread(buffer,1,sizeof(buffer),f))>0)text.append(buffer,n);
    fclose(f);return text;
}
struct Box{int x0=1<<30,y0=1<<30,x1=-1,y1=-1;void add(int x,int y){x0=std::min(x0,x);y0=std::min(y0,y);x1=std::max(x1,x);y1=std::max(y1,y);}bool any()const{return x1>=0;}};
struct Image{int w=0,h=0;std::vector<BYTE> rgba;
    const BYTE* at(int x,int y)const{return &rgba[(size_t(y)*w+x)*4];}
    template<class Is> Box where(Is is)const{Box b;for(int y=0;y<h;++y)for(int x=0;x<w;++x)if(is(at(x,y)))b.add(x,y);return b;}
};
static Image read_texture(GLuint texture){
    Image image;glBindTexture(GL_TEXTURE_2D,texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&image.w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&image.h);
    image.rgba.resize(size_t(image.w)*image.h*4);glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
    return image;
}
static bool near_colour(const BYTE* p,int r,int g,int b){return abs(p[0]-r)<=3&&abs(p[1]-g)<=3&&abs(p[2]-b)<=3;}

int main(){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    const char* folder=getenv("FF8_TEXFILTER_DIR");
    if(!folder){puts("skipped: FF8_TEXFILTER_DIR does not name the folder with the game's filter shader");return 0;}
    const std::string fragment_text=read_file(std::string(folder)+"/FF8_texfilter.glsl"),vertex_text=read_file(std::string(folder)+"/FF8_texfilter_vertex.glsl");
    assert(!fragment_text.empty()&&!vertex_text.empty());
    char temp[MAX_PATH];GetTempPathA(MAX_PATH,temp);
    const std::string work=std::string(temp)+"ff8_texture_small_"+std::to_string(GetCurrentProcessId());
    _mkdir(work.c_str());assert(!_chdir(work.c_str()));

    uint64_t v=1;for(auto& w:weights){w=v;v*=0x9E3779B97F4A7C15ULL;}
    // The pack: a road of two tiles, a sea of sixteen, a wall of sixteen.
    Picture road{2,1,std::vector<Tile>(2)},sea{4,4,std::vector<Tile>(16)},wall{4,4,std::vector<Tile>(16)};
    noise(road.tiles[0],true);noise(road.tiles[1],false);
    flat_blocks(road.tiles[0],0,255,0);road.tiles[0].block[0][0]=road.tiles[0].block[0][3]=255;road.tiles[0].block[0][1]=road.tiles[0].block[0][4]=0;      // green, its first block red
    flat_blocks(road.tiles[1],0,0,255);
    for(Tile& t:sea.tiles){noise(t,false);flat_blocks(t,255,0,255);}
    for(Tile& t:wall.tiles){noise(t,false);flat_blocks(t,255,255,0);}
    write_pack({road,sea,wall});

    HWND win=CreateWindowA("STATIC","Small textures",WS_POPUP,0,0,256,256,nullptr,nullptr,GetModuleHandleA(nullptr),nullptr);
    HDC dc=GetDC(win);
    PIXELFORMATDESCRIPTOR fmt{sizeof(fmt),1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32};
    assert(SetPixelFormat(dc,ChoosePixelFormat(dc,&fmt),&fmt));
    assert(wglMakeCurrent(dc,wglCreateContext(dc))&&initialize_gl());
    #define GL(type,name) const auto name=(type)wglGetProcAddress(#name);assert(name);
    GL(PFNGLCREATESHADERPROC,glCreateShader)GL(PFNGLSHADERSOURCEPROC,glShaderSource)GL(PFNGLCOMPILESHADERPROC,glCompileShader)GL(PFNGLGETSHADERIVPROC,glGetShaderiv)
    GL(PFNGLCREATEPROGRAMPROC,glCreateProgram)GL(PFNGLATTACHSHADERPROC,glAttachShader)GL(PFNGLLINKPROGRAMPROC,glLinkProgram)GL(PFNGLGETPROGRAMIVPROC,glGetProgramiv)
    GL(PFNGLUSEPROGRAMPROC,glUseProgram)GL(PFNGLUNIFORM1IPROC,glUniform1i)GL(PFNGLUNIFORM4FPROC,glUniform4f)GL(PFNGLGETUNIFORMLOCATIONPROC,glGetUniformLocation)
    GL(PFNGLGENFRAMEBUFFERSPROC,glGenFramebuffers)GL(PFNGLBINDFRAMEBUFFERPROC,glBindFramebuffer)GL(PFNGLFRAMEBUFFERTEXTURE2DPROC,glFramebufferTexture2D)
    #undef GL
    const auto shader=[&](GLenum type,const std::string& text){
        const GLuint s=glCreateShader(type);const char* source=text.c_str();const GLint length=GLint(text.size());
        glShaderSource(s,1,&source,&length);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);assert(ok);return s;
    };
    const GLuint program=glCreateProgram();
    glAttachShader(program,shader(GL_VERTEX_SHADER,vertex_text));glAttachShader(program,shader(GL_FRAGMENT_SHADER,fragment_text));
    glLinkProgram(program);GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);assert(linked);
    assert(native_texture_filter(program));            // the mod knows it for the game's filter

    GLuint fbo=0;glGenFramebuffers(1,&fbo);
    static const GLfloat corners[]={-1,-1, 1,-1, 1,1, -1,1},upright[]={0,0, 1,0, 1,1, 0,1},turned[]={0,1, 1,1, 1,0, 0,0};
    static const GLushort indices[]={0,1,2,0,2,3};
    glEnableClientState(GL_VERTEX_ARRAY);glVertexPointer(2,GL_FLOAT,0,corners);glEnableClientState(GL_TEXTURE_COORD_ARRAY);glColor4f(1,1,1,1);
    glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_PACK_ALIGNMENT,4);
    const auto new_target=[&]{
        GLuint target=0;glGenTextures(1,&target);glBindTexture(GL_TEXTURE_2D,target);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,512,512,0,GL_BGRA,GL_UNSIGNED_BYTE,nullptr);return target;
    };
    // What the game does with a page: uploads it, then draws it through its filter into a texture twice the size.
    const auto filter=[&](const Page& page,GLuint target,const GLfloat* coordinates){
        GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,256,256,0,GL_BGRA,GL_UNSIGNED_BYTE,page.data());
        td::uploaded(GL_TEXTURE_2D,0,256,256,GL_BGRA,GL_UNSIGNED_BYTE,page.data());
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
        glViewport(0,0,512,512);glUseProgram(program);
        glUniform1i(glGetUniformLocation(program,"tex"),0);glUniform4f(glGetUniformLocation(program,"params"),256,256,.5f,0);
        glTexCoordPointer(2,GL_FLOAT,0,coordinates);
        {
            td::FilterPass pass;
            if(!pass.skip){glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,indices);pass.finish([&]{glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,indices);});}
        }
        // The game's state is as it left it.
        GLint viewport[4],bound=0;GLfloat params[4];GLboolean mask[4];
        glGetIntegerv(GL_VIEWPORT,viewport);assert(viewport[0]==0&&viewport[1]==0&&viewport[2]==512&&viewport[3]==512);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);assert(GLuint(bound)==texture);
        pGetUniformfv(program,glGetUniformLocation(program,"params"),params);assert(params[0]==256&&params[1]==256&&params[2]==.5f&&params[3]==0);
        glGetBooleanv(GL_COLOR_WRITEMASK,mask);assert(mask[0]&&mask[1]&&mask[2]&&mask[3]);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glUseProgram(0);
        td::forget(GLint(texture));glDeleteTextures(1,&texture);
    };

    Page road_page=blank();put(road_page,road.tiles[0],5,3);put(road_page,road.tiles[1],6,3);
    // Without the pack: where the game's own pass puts the road, and its white corner.
    GLuint plain=new_target();filter(road_page,plain,upright);
    GLuint plain_turned=new_target();filter(road_page,plain_turned,turned);
    display_settings.hd_textures=true;hd_pack_installed=true;hd_refresh=true;

    const auto pack_colour=[](const BYTE* p){return near_colour(p,0,255,0)||near_colour(p,0,0,255)||near_colour(p,255,0,0);};
    const auto check_road=[&](const Page& page,GLuint reference,const GLfloat* coordinates,const char* what){
        const Image before=read_texture(reference);assert(before.w==512);
        const Box lit=before.where([](const BYTE* p){return p[0]>40||p[1]>40||p[2]>40;}),white=before.where([](const BYTE* p){return p[0]>230&&p[1]>230&&p[2]>230;});
        assert(lit.any()&&white.any());
        const GLuint target=new_target();filter(page,target,coordinates);
        const Image after=read_texture(target);
        assert(after.w==td::HD&&after.h==td::HD);                                        // the target is the pack's size
        const Box sharp=after.where(pack_colour),red=after.where([](const BYTE* p){return near_colour(p,255,0,0);});
        assert(sharp.any()&&red.any());
        printf("%s: road lit %d..%d x %d..%d of 512, sharp %d..%d x %d..%d of 1024, white %d..%d x %d..%d, red %d..%d x %d..%d\n",what,
            lit.x0,lit.x1,lit.y0,lit.y1,sharp.x0,sharp.x1,sharp.y0,sharp.y1,white.x0,white.x1,white.y0,white.y1,red.x0,red.x1,red.y0,red.y1);
        // Two tiles side by side, exactly: 128 by 64, every pixel of them the pack's.
        assert(sharp.x1-sharp.x0+1==2*SIDE&&sharp.y1-sharp.y0+1==SIDE);
        for(int y=sharp.y0;y<=sharp.y1;++y)for(int x=sharp.x0;x<=sharp.x1;++x)assert(pack_colour(after.at(x,y)));
        // Where the game's own pass shows the road (it spreads it by a pixel or two at most).
        assert(abs(sharp.x0-2*lit.x0)<=6&&abs(sharp.x1-(2*lit.x1+1))<=6&&abs(sharp.y0-2*lit.y0)<=6&&abs(sharp.y1-(2*lit.y1+1))<=6);
        // The red block is one texel, in the corner of the road where the page has its white square.
        assert(red.x1-red.x0+1==4&&red.y1-red.y0+1==4);
        const bool white_left=white.x0-lit.x0<lit.x1-white.x1,white_low=white.y0-lit.y0<lit.y1-white.y1;
        assert(white_left?red.x0==sharp.x0:red.x1==sharp.x1);assert(white_low?red.y0==sharp.y0:red.y1==sharp.y1);
        // The first tile is green and the second blue, on the sides the page has them.
        const Box green=after.where([](const BYTE* p){return near_colour(p,0,255,0);}),blue=after.where([](const BYTE* p){return near_colour(p,0,0,255);});
        assert(white_left?green.x0<blue.x0:green.x0>blue.x0);
        // Nothing else was touched: black stays black, and solid.
        for(int y=0;y<after.h;y+=7)for(int x=0;x<after.w;x+=7){
            if(x>=sharp.x0-8&&x<=sharp.x1+8&&y>=sharp.y0-8&&y<=sharp.y1+8)continue;
            const BYTE* p=after.at(x,y);assert(p[0]<8&&p[1]<8&&p[2]<8);
        }
        assert(after.at(sharp.x0+10,sharp.y0+10)[3]==255);
        return target;
    };
    // The same page drawn the right way up and upside down: the sharp tiles follow.
    const GLuint first=check_road(road_page,plain,upright,"upright");
    assert(td::hd_flip==0||td::hd_flip==2);const int upright_flip=td::hd_flip;
    td::hd_flip=-1;
    check_road(road_page,plain_turned,turned,"turned");
    assert(td::hd_flip>=0&&td::hd_flip!=upright_flip);
    td::hd_flip=-1;

    // Something else in the page changes every frame: the road stays sharp, from the same two textures.
    const size_t kept=td::hd_tiles.size();assert(kept==2);
    for(int frame=0;frame<5;++frame){
        Page page=road_page;Tile other;noise(other,false);put(page,other,12,12);
        const GLuint target=new_target();filter(page,target,upright);
        const Image after=read_texture(target);assert(after.w==td::HD&&after.where(pack_colour).any());
        td::forget(GLint(target));glDeleteTextures(1,&target);
    }
    assert(td::hd_tiles.size()==kept);

    // An ordinary page into the target that held the road: back to the size the game gave it.
    Page ordinary=blank();{Tile other;noise(other,false);put(ordinary,other,2,2);}
    filter(ordinary,first,upright);assert(read_texture(first).w==512);

    // Three tiles of the sea in a page of something else: stray, the page is left alone.
    Page sea_page=blank();put(sea_page,sea.tiles[0],0,0);put(sea_page,sea.tiles[1],1,0);put(sea_page,sea.tiles[5],1,1);
    for(int i=0;i<10;++i){Tile other;noise(other,false);put(sea_page,other,2+i%2,i/2);}
    GLuint sea_target=new_target();filter(sea_page,sea_target,upright);
    {const Image after=read_texture(sea_target);assert(after.w==512&&!after.where([](const BYTE* p){return near_colour(p,255,0,255);}).any());}

    // The whole sea: a page with enough of the pack goes the way it always did.
    Page whole=blank();for(int i=0;i<16;++i)put(whole,sea.tiles[i],4+i%4,6+i/4);
    GLuint whole_target=new_target();filter(whole,whole_target,upright);
    {
        const Image after=read_texture(whole_target);assert(after.w==td::HD);
        const Box sharp=after.where([](const BYTE* p){return near_colour(p,255,0,255);});
        assert(sharp.x1-sharp.x0+1==4*SIDE&&sharp.y1-sharp.y0+1==4*SIDE&&sharp.x0==4*SIDE);
    }

    // A small picture next to stray tiles: the road is kept, the stray tiles are not.
    Page mixed=road_page;put(mixed,sea.tiles[3],10,10);put(mixed,sea.tiles[7],10,11);
    GLuint mixed_target=new_target();filter(mixed,mixed_target,upright);
    {
        const Image after=read_texture(mixed_target);assert(after.w==td::HD);
        assert(after.where(pack_colour).any()&&!after.where([](const BYTE* p){return near_colour(p,255,0,255);}).any());
    }

    // A page the game draws straight from: the wall, and beside it something the game keeps rewriting.
    const GLuint plain_program=glCreateProgram();
    glAttachShader(plain_program,shader(GL_VERTEX_SHADER,"#version 120\nvoid main(){gl_Position=gl_Vertex;gl_TexCoord[0]=gl_MultiTexCoord0;}"));
    glAttachShader(plain_program,shader(GL_FRAGMENT_SHADER,"#version 120\nuniform sampler2D tex;void main(){gl_FragColor=texture2D(tex,gl_TexCoord[0].xy);}"));
    glLinkProgram(plain_program);glGetProgramiv(plain_program,GL_LINK_STATUS,&linked);assert(linked&&!native_texture_filter(plain_program));
    Page wall_page=blank();for(int i=0;i<16;++i)put(wall_page,wall.tiles[i],4+i%4,6+i/4);
    GLuint wall_texture=0;glGenTextures(1,&wall_texture);glBindTexture(GL_TEXTURE_2D,wall_texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    GLuint screen=0;glGenTextures(1,&screen);glBindTexture(GL_TEXTURE_2D,screen);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,td::HD,td::HD,0,GL_BGRA,GL_UNSIGNED_BYTE,nullptr);
    const auto yellow=[](const BYTE* p){return near_colour(p,255,255,0);};
    // The game uploads the page and draws a quad from it, full size, onto a screen as large as the sharp copy.
    const auto straight=[&](const Page& page,bool leave=false){
        glBindTexture(GL_TEXTURE_2D,wall_texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,256,256,0,GL_BGRA,GL_UNSIGNED_BYTE,page.data());
        td::uploaded(GL_TEXTURE_2D,0,256,256,GL_BGRA,GL_UNSIGNED_BYTE,page.data());
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,screen,0);
        glViewport(0,0,td::HD,td::HD);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(plain_program);glUniform1i(glGetUniformLocation(plain_program,"tex"),0);glTexCoordPointer(2,GL_FLOAT,0,upright);
        {td::DirectPage direct(leave);glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,indices);}
        GLint bound=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);assert(GLuint(bound)==wall_texture);     // the game's page is bound again
        glBindFramebuffer(GL_FRAMEBUFFER,0);glUseProgram(0);
        return read_texture(screen);
    };
    {
        const Image after=straight(wall_page);const Box sharp=after.where(yellow);
        printf("straight: wall sharp %d..%d x %d..%d of %d\n",sharp.x0,sharp.x1,sharp.y0,sharp.y1,after.w);
        assert(sharp.x0==4*SIDE&&sharp.x1==8*SIDE-1&&sharp.y0==6*SIDE&&sharp.y1==10*SIDE-1);
        for(int y=sharp.y0;y<=sharp.y1;++y)for(int x=sharp.x0;x<=sharp.x1;++x)assert(yellow(after.at(x,y)));
        assert(td::hd_direct.size()==1&&td::hd_direct_made==1&&td::hd_direct_updates==0);
        const GLuint copy=td::hd_direct.begin()->second.texture;
        // The same page again: nothing is worked out.
        const unsigned read=td::hd_readbacks;straight(wall_page);assert(td::hd_readbacks==read&&td::hd_direct_made==1&&td::hd_direct_updates==0);
        // A draw the mod's own picture takes (the full-screen map of the world map) is left with the game's page.
        assert(!straight(wall_page,true).where(yellow).any());
        // The game writes beside the wall, five times: the same copy, a few tiles each time, and what it wrote shows.
        // The page is not read back from the card (its bytes were kept when the game uploaded it), and a frame
        // captured earlier does not go on using what the copy held.
        const unsigned read_before=td::hd_readbacks;
        for(int frame=0;frame<5;++frame){
            texture_cache[copy]=std::make_shared<TextureCopy>();
            Page page=wall_page;Tile other;noise(other,false);put(page,other,12,12);
            const Image now=straight(page);
            assert(td::hd_direct.size()==1&&td::hd_direct.begin()->second.texture==copy&&td::hd_direct_made==1&&td::hd_direct_updates==unsigned(frame+1));
            const Box still=now.where(yellow);assert(still.x0==4*SIDE&&still.x1==8*SIDE-1&&still.y0==6*SIDE&&still.y1==10*SIDE-1);
            const BYTE* written=now.at(12*SIDE+SIDE/2,12*SIDE+SIDE/2);assert(written[0]>40&&written[1]>40&&written[2]>40);
            assert(!texture_cache.count(copy));
        }
        assert(td::hd_readbacks==read_before);
        assert(td::hd_direct_tiles<=5*9+9);
        // Fewer tiles than a picture of its own needs, or none: the game's page is drawn as it is.
        Page stray=blank();put(stray,wall.tiles[0],0,0);put(stray,wall.tiles[1],1,0);
        assert(!straight(stray).where(yellow).any());
        straight(wall_page);assert(td::hd_direct.begin()->second.texture==copy);
        // The game deletes the page and makes it anew, as it does several times a second: still the same copy.
        for(int again=0;again<3;++again){
            td::forget(GLint(wall_texture));glDeleteTextures(1,&wall_texture);glGenTextures(1,&wall_texture);glBindTexture(GL_TEXTURE_2D,wall_texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            Page page=wall_page;Tile other;noise(other,false);put(page,other,1,14);
            const Box still=straight(page).where(yellow);assert(still.x0==4*SIDE&&still.y1==10*SIDE-1);
            assert(td::hd_direct.size()==1&&td::hd_direct.begin()->second.texture==copy&&td::hd_direct_made==1);
        }
    }

    // With the textures turned off the road is the game's again.
    display_settings.hd_textures=false;hd_refresh=true;
    GLuint off_target=new_target();filter(road_page,off_target,upright);
    {const Image after=read_texture(off_target);assert(after.w==512&&!after.where(pack_colour).any());}
    assert(td::hd_tiles.empty());
    assert(!straight(wall_page).where(yellow).any()&&td::hd_direct.empty());

    _chdir(temp);
    for(const char* name:{"FF8_texhd.idx","FF8_texhd.dat","FF8_geometry.log"})DeleteFileA((work+"\\"+name).c_str());
    _rmdir(work.c_str());
    puts("small textures: sharp over the game's own pass, both ways up; stray tiles left alone; pages drawn straight from get a sharp copy");
    return 0;
}
