#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>

using namespace geo;

// A message or battle command may be the only visible geometry for a swap.
// Keep the offscreen target and the final 4:3 copy separate from the UI.
static Frame make_scene(int w,int h,int mode,bool scenery){
    Frame f;f.w=w;f.h=h;f.mode=mode;f.started=true;
    auto& target=f.targets[7];target.w=1280;target.h=960;target.active=true;
    const int lines=mode==3?432:448;
    auto draw=[&](float left,float top,float z,float rhw){
        auto& op=f.ops.emplace_back();op.target=7;op.mode=GL_TRIANGLES;
        auto& s=op.state;
        s.projection[0]=2.f/640;s.viewport[2]=1280;s.viewport[3]=960;
        s.scissor_on=true;s.scissor[1]=480-lines;s.scissor[2]=1280;s.scissor[3]=2*lines;
        for(int corner:{0,1,3,0,3,2}){
            auto& v=op.vertices.emplace_back();
            v.p[0]=left+((corner&1)?24:0);v.p[1]=top+((corner&2)?24:0);
            v.p[2]=z;v.p[3]=rhw;
        }
    };
    if(scenery)draw(100,90,.015f,.01f);
    draw(48,340,.0015f,1);
    if(mode==3){
        draw(456,360,.0015f,1);
        auto& clip=f.ops.back().state.scissor;
        clip[0]=872;clip[1]=184;clip[2]=360;clip[3]=60; // Native HP row, x=436.
    }
    auto& copy=f.ops.emplace_back();copy.mode=GL_TRIANGLES;
    copy.state.texture[0].id=7;copy.state.texture[0].enabled=true;
    const int native=int(std::lround(h*4./3));
    copy.state.viewport[0]=(w-native)/2;copy.state.viewport[2]=native;copy.state.viewport[3]=h;
    for(int corner:{0,1,3,0,3,2}){
        auto& v=copy.vertices.emplace_back();
        v.p[0]=(corner&1)?1:-1;v.p[1]=(corner&2)?1:-1;v.p[3]=1;
    }
    return f;
}

static void resolve(Frame& f,const Frame& prior){
    resolve_menu_layout(f,prior);
    resolve_travel_layout(f,prior,WideView(f,true));
}

static void check_scene(int w,int h,int mode){
    Frame initial=make_scene(w,h,mode,true);
    resolve(initial,Frame{});
    const WideView base(initial,true);
    assert(base.scene_width==1280&&base.outer_width>0&&!base.menu);
    Frame prior=initial;
    for(int tick=0;tick<8;++tick){
        Frame flat=make_scene(w,h,mode,false);
        resolve(flat,prior);
        const WideView view(flat,true);
        assert(flat.layout()==mode&&!view.menu&&view.battle==(mode==3));
        assert(view.outer_width==base.outer_width&&view.outer_height==base.outer_height);
        assert(view.horizontal==base.horizontal&&view.scene_width==base.scene_width);
        if(mode==1)assert(flat.travel==Frame::Travel::scene);
        if(mode==3){
            assert(view.corner_hud&&view.clipped_hud_side(flat.ops[1])==1);
            assert(view.sprite_side(flat.ops[0].vertices.data(),0)==-1);
        }
        prior=std::move(flat);
    }

    // An explicit menu mode still wins, even with the old canvas present.
    Frame real=make_scene(w,h,mode,false);real.mode=6;
    resolve(real,initial);
    assert(real.layout()==6&&WideView(real,true).menu);
    Frame back=make_scene(w,h,mode,true);
    resolve(back,real);
    assert(back.layout()==mode&&!WideView(back,true).menu);

    // Some menus arrive before the mode word changes. A flat submission
    // without a verified gameplay canvas can still open and leave a menu.
    Frame early=make_scene(w,h,mode,false);
    early.ops.front().state.scissor_on=false;
    resolve(early,initial);
    assert(early.layout()==6&&WideView(early,true).menu);
    Frame exit=make_scene(w,h,mode,true);
    resolve(exit,early);
    assert(exit.layout()==mode&&WideView(exit,true).outer_height==base.outer_height);
    Frame inset=make_scene(w,h,mode,false);
    const int small[]={(w-640)/2,(h-480)/2,640,480};
    std::copy_n(small,4,inset.ops.back().state.viewport);
    resolve(inset,initial);
    assert(inset.layout()==6&&WideView(inset,true).menu);
}

int main(){
    display_settings.wide_menus=display_settings.wide_battle_menus=true;
    for(int mode:{1,3}){
        check_scene(1280,800,mode);
        check_scene(1920,1080,mode);
        check_scene(2560,1080,mode);
    }
    std::puts("Field and battle viewport stability, explicit and early menu transitions OK");
}
