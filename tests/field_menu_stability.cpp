#define GEO_TEST
#include "../src/geometry.cpp"

using namespace geo;

static Op sprite(float x,float y,float w,float h,bool hand=false){
    Op op{};op.target=4;op.mode=GL_TRIANGLES;
    auto& s=op.state;s.projection[0]=2.f/640;s.viewport[2]=640;s.viewport[3]=480;
    s.texture[0].id=2;s.texture[0].enabled=true;
    for(int c:{0,1,3,0,3,2}){
        auto& v=op.vertices.emplace_back();
        v.p[0]=x+((c&1)?w:0);v.p[1]=y+((c&2)?h:0);v.p[2]=.0015f;v.p[3]=1;
        v.uv[0][0]=(hand?.8125f:.5f)+((c&1)?.0625f:0);
        v.uv[0][1]=(hand?0:.25f)+((c&2)?.0625f:0);
        if(engine_layout==&engine_layouts[1]){
            v.uv[0][0]=.5f+v.uv[0][0]/2;v.uv[0][1]/=2;
        }
    }
    return op;
}
static Frame page(int w,int h,int length){
    Frame f;f.w=w;f.h=h;f.mode=6;
    // One dynamic help row of adjacent glyphs and its selector.
    for(int x=0;x<length;x+=16)f.ops.push_back(sprite(104+x,100,std::min(16,length-x),24));
    f.ops.push_back(sprite(64,96,40,32,true));
    resolve_menu_layout(f,Frame{});
    return f;
}
static WideView::Bounds placed(const WideView& view,const Op& op){
    std::vector<Vertex> moved;
    const Vertex* q=view.menu_layout(op,op.vertices.data(),moved);
    WideView::Bounds box{};
    demand(WideView::flat_rect(q,box),"each menu sprite stays rectangular");
    return box;
}
static void overwrite(int w,int h,bool opening){
    Frame f;f.w=w;f.h=h;f.mode=opening?1:6;
    f.ops={sprite(72,152,240,24),sprite(72,236,240,24),sprite(32,232,40,32,true)};
    if(opening){
        f.ops.push_back(sprite(450,28,150,44));
        f.ops.push_back(sprite(50,74,540,52));
    }
    auto& copy=f.ops.emplace_back();copy.mode=GL_TRIANGLES;copy.vertices.resize(6);
    const int nw=int(std::lround(h*4./3)),vp[]={(w-nw)/2,0,nw,h};
    std::copy_n(vp,4,copy.state.viewport);
    resolve_menu_layout(f,Frame{});
    demand(f.layout()==6&&(f.opening==Frame::Opening::save_menu)==opening,"save page classification");
    WideView original(f,true);
    const float first=placed(original,f.ops[0]).l,second=placed(original,f.ops[1]).l;
    // Choose slot two. The foreground confirmation text overlaps slot one.
    auto modal=f;
    modal.ops[2]=sprite(204,202,40,32,true);
    auto question=sprite(244,156,208,24);
    for(auto& v:question.vertices)v.p[2]=.00106452f;
    modal.ops.insert(modal.ops.end()-1,question);
    resolve_menu_layout(modal,f);WideView during(modal,true);
    demand(placed(during,modal.ops[0]).l==first&&placed(during,modal.ops[1]).l==second,
           "overwrite prompt cannot move either save slot");
    demand(std::abs(placed(during,modal.ops[modal.ops.size()-2]).l-(320-76*during.menu_stretch))<.001f,
           "prompt keeps its own anchor above the saved games");
    auto again=f;resolve_menu_layout(again,modal);WideView closed(again,true);
    demand(placed(closed,again.ops[0]).l==first&&closed.menu_y==original.menu_y,
           "dismissing the prompt preserves the first slot");
}
static void verify(int w,int h){
    overwrite(w,h,false);overwrite(w,h,true);
    Frame base=page(w,h,319);
    WideView ref(base,true);
    demand(ref.menu_stretch>1,"exercise stretched page");
    const float left=placed(ref,base.ops.front()).l;
    for(int length:{48,319,320,321,456}){
        auto f=page(w,h,length);
        WideView view(f,true);
        const auto hand=placed(view,f.ops.back());
        demand(std::abs(hand.r-left)<.001f,"hand follows label anchor");
        for(size_t i=0;i+1<f.ops.size();++i)
            demand(std::abs(placed(view,f.ops[i]).l-(left+16*i))<.001f,"help text keeps its left edge and spacing");
    }
    auto old=base;
    for(int y:{16,424,100}){
        auto f=base;f.ops.back()=sprite(12,float(y),40,32,true);
        resolve_menu_layout(f,old);WideView view(f,true);
        demand(view.menu_stretch==ref.menu_stretch&&view.menu_y==ref.menu_y&&
               view.outer_height==ref.outer_height&&placed(view,f.ops.front()).l==left,
               "selector travel leaves the page fit unchanged");
        const auto hand=placed(view,f.ops.back());
        demand(hand.l>=320-320/view.menu_squeeze-.001f&&hand.t>=f.menu_top&&hand.b<=f.menu_bottom,
               "the edge selector stays visible");
        old=std::move(f);
    }
    auto content=base;content.ops.back()=sprite(12,16,40,32);
    resolve_menu_layout(content,base);
    demand(content.menu_half_width==308&&content.menu_top==16,"real content still expands the fit");
    auto clipped=base;
    clipped.ops[1].state.scissor[0]=110;
    WideView disabled(clipped,true);
    demand(std::abs(placed(disabled,clipped.ops[1]).l-left-16)<.001f,"disabled scissor values cannot separate glyphs");
    auto& s=clipped.ops[1].state;s.scissor_on=true;s.scissor[2]=200;s.scissor[3]=480;
    WideView enabled_clip(clipped,true);
    demand(placed(enabled_clip,clipped.ops[1]).l>left+16,"active list clipping isolates the list");
    demand(placed(WideView(base,false),base.ops.front()).l==104,"native layout is unchanged");
    auto narrow=page(1440,1000,48);
    narrow.ops.back()=sprite(12,16,40,32,true);
    resolve_menu_layout(narrow,Frame{});
    demand(narrow.menu_top==16&&narrow.menu_half_width==308,"keep the hand in the native fit when the menu cannot spread");
}
int main(){
    for(auto& edition:engine_layouts){
        engine_layout=&edition;
        verify(1280,800);verify(1920,1080);verify(2560,1080);
    }
    std::puts("Menu bounds, help text, selector placement and list clipping OK");
}
