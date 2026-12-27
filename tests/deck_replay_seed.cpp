#define GEO_TEST
#include "../src/geometry.cpp"
#include <cstdio>
using namespace geo;
static unsigned accepted_cases=0;
static void expect(const char* name,bool result){
    if(!result){std::fprintf(stderr,"failed %s\n",name);std::exit(1);}
    ++accepted_cases;
}
int main(){
    constexpr GLbitfield C=GL_COLOR_BUFFER_BIT,D=GL_DEPTH_BUFFER_BIT,S=GL_STENCIL_BUFFER_BIT;
    Frame f;Target t;t.texture=37;t.depth=t.stencil=true;t.w=640;t.h=480;
    f.depth_texture_for_target[37]=91;
    Op clear;clear.target=37;clear.clear=C|D|S;
    std::fill_n(clear.state.mask,4,GL_TRUE);clear.state.depth_mask=GL_TRUE;
    clear.raster.mask_known=true;clear.raster.face[0][6]=clear.raster.face[1][6]=255;
    Op other;other.target=5;
    auto run=[&](GLuint key,const std::vector<Op>& ops,GLbitfield result,const char* label){
        f.ops=ops;expect(label,replay_seed::required(f,key,t)==result);
    };
    run(37,{clear},0,"full clear first");
    run(37,{},C|D|S,"never cleared");
    Op foreign=clear;foreign.target=5;
    run(37,{foreign,clear},0,"another target cleared before");
    run(37,{foreign},C|D|S,"only another target cleared");
    // A draw anywhere may read this target, so the clear after it comes too late.
    run(37,{other,clear},C|D|S,"draw before the clear");
    Op small=clear;small.state.scissor_on=true;small.state.scissor[0]=small.state.scissor[1]=0;small.state.scissor[2]=639;small.state.scissor[3]=480;
    run(37,{small},C|D|S,"partial scissor");
    small.state.scissor[2]=640;run(37,{small},0,"scissor over the whole target");
    small=clear;small.state.mask[2]=0;small.raster.face[1][6]=15;
    run(37,{small},C|S,"partial colour and back stencil masks");
    small=clear;small.raster.mask_known=false;run(37,{small},S,"unknown stencil mask");
    Op color=clear,depth=clear;color.clear=C;depth.clear=D|S;
    run(37,{color,depth,other},0,"successive clears");
    run(37,{color,other,depth},D|S,"draw between clears");
    // The window itself cannot be sampled: only draws into it count.
    t.texture=0;stencil_bits=8;clear.target=0;Op own;own.target=0;
    run(0,{other,clear},0,"offscreen draw before clearing the window");
    run(0,{own,clear},C|D|S,"window drawn before its clear");
    std::printf("%u seed plane checks passed\n",accepted_cases);
}
