#define GEO_TEST
#include "../src/geometry.cpp"
#include <cassert>
using namespace geo::world_people;
static Matrix of(int x,int y,int z){return matrix(Turn{{x,y,z}});}
static double apart(const Matrix& a,const Matrix& b){double d=0;for(int i=0;i<3;++i)for(int j=0;j<3;++j)d=std::max(d,std::abs(a.m[i][j]-b.m[i][j]));return d;}
int main(){
    // A turn goes to a matrix and back, and stays near the pose before.
    for(int x=0;x<1024;x+=37)for(int y=0;y<1024;y+=41)for(int z=0;z<1024;z+=43){
        const Turn t{{x,y,z}};const Turn same=turn(matrix(t),&t);assert(apart(matrix(same),matrix(t))<.02);
        if(std::abs(((y+256)&511)-256)<250&&std::abs(((y+256)&511)-256)>=0&&std::abs(cos(y*unit))>.1)for(int k=0;k<3;++k)assert(std::abs(((same.a[k]-t.a[k]+512)&1023)-512)<=1);
        BYTE b[4];write_turn(t,b);const Turn back=read_turn(b);assert(!memcmp(&back,&t,sizeof(t)));
    }
    assert(apart(product(of(10,20,30),inverse(of(10,20,30))),of(0,0,0))<1e-12);
    // A body of both kinds: the shoulder of the town's is two bones, and the small one's only one.
    const int small_parent[]={0,1,1,2,2,2,3,3,4,6,7,8,9,10,11,12},small_length[]={0,-38,-28,-26,-33,-26,-9,-9,-32,-32,-47,-47,-42,-42,-85,-85};
    const int town_parent[]={0,1,1,2,2,2,3,3,4,5,6,7,8,9,11,12,13,14,15,16,17,18,19},town_length[]={0,-58,-43,-19,-16,-19,-14,-14,-20,-35,-20,-71,-71,-49,-49,-103,-103,-45,-45,-25,-25,-19,-15};
    Clips small;Body town;
    for(int i=0;i<16;++i)small.bones.push_back({small_parent[i],small_length[i]});
    for(int i=0;i<23;++i){town.bones.push_back({town_parent[i],town_length[i]});town.rest.push_back(Turn{{i*31&1023,i*17&1023,i*7&1023}});}
    const auto to=partners(town.bones);
    assert(to[4]==4&&to[9]==0&&to[14]==9&&to[18]==13&&to[22]==0&&to[6]==6&&to[11]==0&&to[15]==10&&to[19]==14&&to[23]==0);
    assert(to[12]==11&&to[16]==15&&to[20]==0&&to[13]==12&&to[17]==16&&to[21]==0&&to[5]==5&&to[10]==0);
    for(int f=0;f<3;++f){std::vector<Turn> pose;for(int i=0;i<16;++i)pose.push_back(Turn{{(i*13+f*9)&1023,i*5,(i*3+f*4)&1023}});small.poses.push_back(pose);small.root.push_back({int16_t(f),2,3,0});}
    small.list={{0,1},{1,2}};
    town.bone_bytes.assign(64*23,0);for(int i=0;i<23;++i){const uint16_t p=uint16_t(town_parent[i]);memcpy(&town.bone_bytes[64*i],&p,2);}
    town.info.assign(32,0);town.corners.assign(600,{104,208,-104});town.skin={{0,600,5,0}};
    for(int i=0;i<500;++i)town.faces.push_back({{uint16_t(i),uint16_t(i+1),uint16_t(i+2)},{1,2,3,4,5,6}});
    Ready r;assert(make(town,small,r));
    assert(r.bone_count==23&&r.face_count==500&&r.clip.size()==2&&r.clip[0]==r.keys&&r.clip[1]==r.keys+4+4*24);
    // Standing still is standing as in a town, bone by bone; and a bone that is moved points where the small one's does.
    const auto whole=[&](unsigned pose){std::vector<Turn> t;for(int i=0;i<23;++i)t.push_back(read_turn(&r.bytes[r.keys+pose*100+8+4*i]));return chain(town.bones,t);};
    const auto rest=chain(town.bones,town.rest),first=whole(0),later=whole(2);
    for(int i=0;i<23;++i)assert(apart(first[i],rest[i])<.06);
    const auto stand=chain(small.bones,small.poses[0]),moved=chain(small.bones,small.poses[2]);
    for(int i=0;i<23;++i)if(to[i+1])assert(apart(later[i],product(moved[to[i+1]-1],product(inverse(stand[to[i+1]-1]),rest[i])))<.06);
    int16_t x;memcpy(&x,&r.bytes[r.keys+200],2);assert(x==2);
    // The number each corner carries is read back, and never touches the edge of a page.
    for(unsigned i=0;i<r.face_count;++i)for(unsigned k=0;k<3;++k){
        const BYTE* c=&r.bytes[r.triangles+24*i+6+2*k];assert(c[0]>1&&c[0]<254&&c[1]>1&&c[1]<254);
        const float uv[2]={c[0]/256.f,c[1]/256.f};unsigned face,corner;assert(mark(uv,r.face_count,face,corner)&&face==i&&corner==k);
    }
    const float other[2]={.5f,.1f};unsigned face,corner;assert(!mark(other,500,face,corner));
    // Drawing: picture place, exact position and one depth a corner; anything else is left as it is.
    seen.assign(600,{10,20,2048});seen[1]={12,20,2100};seen[2]={10,25,2000};
    struct V{float p[4],uv[2];};std::vector<V> v;std::vector<uint16_t> index{0,1,2};
    for(int k=0;k<3;++k){const BYTE* c=&r.bytes[r.triangles+6+2*k];const auto& s=seen[k];v.push_back({{float(320+2048*s[0]/s[2])+.1f,float(240+2048*s[1]/s[2]),.005f,.001f},{c[0]/256.f,c[1]/256.f}});}
    std::vector<std::array<float,5>> old;const auto before=v;
    assert(finish(r,(BYTE*)v.data(),sizeof(V),(BYTE*)v.data()+16,sizeof(V),index.data(),3,old,town));
    assert(v[0].uv[0]==1/128.f&&v[2].uv[1]==6/128.f&&std::abs(v[0].p[0]-330)<1e-3&&v[2].p[2]<v[0].p[2]&&v[0].p[2]<v[1].p[2]);
    v=before;v[1].uv[0]=.9f;const auto mixed=v;
    assert(!finish(r,(BYTE*)v.data(),sizeof(V),(BYTE*)v.data()+16,sizeof(V),index.data(),3,old,town)&&!memcmp(v.data(),mixed.data(),sizeof(V)*3));
    // A PNG of 2x1 RGB, stored without compression.
    const BYTE png[]={0x89,'P','N','G',13,10,26,10, 0,0,0,13,'I','H','D','R',0,0,0,2,0,0,0,1,8,2,0,0,0,0,0,0,0, 0,0,0,18,'I','D','A','T',0x78,1,1,7,0,0xf8,0xff,1,10,20,30,1,2,3,0,0,0,0,0,0,0,0, 0,0,0,0,'I','E','N','D',0,0,0,0};
    geo::small_png::Picture p;assert(geo::small_png::read(std::vector<BYTE>(png,png+sizeof(png)),p)&&p.w==2&&p.h==1&&p.rgba[0]==10&&p.rgba[4]==11&&p.rgba[6]==33&&p.rgba[7]==255);
    std::vector<BYTE> cut(png,png+60);assert(!geo::small_png::read(cut,p));
    puts("world people ok");
}
