// The people of the towns, made ready to walk on the world map.
//
// Both kinds of model share their format: a skeleton (bone 1 is the root, each bone starts where its parent ends),
// corners that hang from one bone each, and clips that hold a turn for every bone. A town body has more bones and
// fifteen times the triangles. What is made here is that body at the size of the small one, and every clip of the
// small one passed on to the town's bones. Nothing of it is in the mod: it all comes from the player's own game.
namespace world_people {
struct Matrix {double m[3][3];};
static Matrix product(const Matrix& a,const Matrix& b){Matrix r{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)r.m[i][j]+=a.m[i][k]*b.m[k][j];return r;}
static Matrix inverse(const Matrix& a){Matrix r;for(int i=0;i<3;++i)for(int j=0;j<3;++j)r.m[i][j]=a.m[j][i];return r;}
static constexpr double unit=3.14159265358979323846/512;     // a turn of a clip: 1024 to the circle
struct Turn {int a[3];};
static Matrix matrix(const Turn& t){
    const double x=t.a[0]*unit,y=t.a[1]*unit,z=t.a[2]*unit,cx=cos(x),sx=sin(x),cy=cos(y),sy=sin(y),cz=cos(z),sz=sin(z);
    return {{{cy*cz,-cy*sz,sy},{cx*sz+sx*sy*cz,cx*cz-sx*sy*sz,-sx*cy},{sx*sz-cx*sy*cz,sx*cz+cx*sy*sz,cx*cy}}};
}
// Two sets of turns give the same matrix: the one nearer to the pose before is taken, so that the
// poses drawn between two of the clip stay between them.
static Turn turn(const Matrix& m,const Turn* before){
    const double y=asin(std::max(-1.,std::min(1.,m.m[0][2])));
    double x=0,z=0;
    if(std::abs(m.m[0][2])<.99999){x=atan2(-m.m[1][2],m.m[2][2]);z=atan2(-m.m[0][1],m.m[0][0]);}
    else{z=before?before->a[2]*unit:0;x=atan2(m.m[2][1],m.m[1][1])-(m.m[0][2]>0?z:-z);}
    const double half=3.14159265358979323846;const double ways[2][3]={{x,y,z},{x+half,half-y,z+half}};
    Turn best{};int least=1<<30;
    for(const auto& w:ways){
        Turn t;int off=0;
        for(int k=0;k<3;++k){t.a[k]=int(floor(w[k]/unit+.5))&1023;const int d=before?((t.a[k]-before->a[k]+512)&1023)-512:((t.a[k]+512)&1023)-512;off+=d*d;}
        if(off<least){least=off;best=t;}
    }
    return best;
}
static Turn read_turn(const BYTE* p){Turn t;for(int k=0;k<3;++k)t.a[k]=p[k]|((p[3]>>(2*k))&3)<<8;return t;}
static void write_turn(const Turn& t,BYTE* p){p[3]=0;for(int k=0;k<3;++k){p[k]=BYTE(t.a[k]);p[3]|=BYTE(((t.a[k]>>8)&3)<<(2*k));}}
template<class T> static T word(const std::vector<BYTE>& b,size_t at){T v{};if(at+sizeof(T)<=b.size())memcpy(&v,&b[at],sizeof(T));return v;}

struct Bone {int parent=0,length=0;};
struct Body {                                   // a town body as its file has it
    std::vector<Bone> bones;std::vector<Turn> rest;
    std::vector<std::array<int16_t,3>> corners;std::vector<std::array<uint16_t,4>> skin;    // first corner, how many, bone
    struct Face {uint16_t corner[3];BYTE uv[6];};std::vector<Face> faces;
    std::vector<BYTE> info,bone_bytes;
    double corner_unit=104;                     // how many of the corners' units make one of the bones'
    bool good()const{return !bones.empty();}
};
static bool read_body(const std::vector<BYTE>& file,const std::vector<BYTE>& cast,const char* name,Body& out){
    out={};Body b;
    size_t list=0;while(list<16&&word<uint32_t>(file,4*list)!=0xffffffffu)++list;
    const size_t at=word<uint32_t>(file,4*list+4);if(list==16||at<64||at+64>file.size())return false;
    uint32_t h[16];memcpy(h,&file[at],64);
    const size_t n=h[0],corners=h[1],faces=h[3],groups=h[5];
    if(n<20||n>40||corners>4000||faces>3800||groups>64||at+h[8]+64*n>file.size()||at+h[9]+8*corners>file.size()||
       at+h[11]+64*faces>file.size()||at+h[12]+32>file.size()||at+h[13]+8*groups>file.size())return false;
    b.bone_bytes.assign(file.begin()+at+h[8],file.begin()+at+h[8]+64*n);
    for(size_t i=0;i<n;++i){const Bone bone{word<uint16_t>(b.bone_bytes,64*i),word<int16_t>(b.bone_bytes,64*i+8)};if(bone.parent>int(i))return false;b.bones.push_back(bone);}
    for(size_t i=0;i<corners;++i)b.corners.push_back({word<int16_t>(file,at+h[9]+8*i),word<int16_t>(file,at+h[9]+8*i+2),word<int16_t>(file,at+h[9]+8*i+4)});
    for(size_t i=0;i<groups;++i){
        std::array<uint16_t,4> g;memcpy(g.data(),&file[at+h[13]+8*i],8);
        if(g[0]+g[1]>int(corners)||!g[2]||g[2]>n)return false;b.skin.push_back(g);
    }
    for(size_t i=0;i<faces;++i){
        const size_t f=at+h[11]+64*i;if(word<uint32_t>(file,f)!=0x25010607u)return false;
        Body::Face face;memcpy(face.corner,&file[f+12],6);memcpy(face.uv,&file[f+44],6);
        for(auto c:face.corner)if(c>=corners)return false;b.faces.push_back(face);
    }
    b.info.assign(file.begin()+at+h[12],file.begin()+at+h[12]+32);
    // Standing still: the first pose of the first clip a town has for this body.
    const size_t entries=word<uint32_t>(cast,0);if(entries>64)return false;
    for(size_t i=0;i<entries;++i){
        const size_t e=4+32*i;if(e+32>cast.size())return false;
        if(memcmp(&cast[e+20],name,4))continue;
        const size_t clip=size_t(word<uint32_t>(cast,e))+4;
        if(word<uint16_t>(cast,clip+4)!=n||clip+12+4*n>cast.size())return false;
        for(size_t k=0;k<n;++k)b.rest.push_back(read_turn(&cast[clip+12+4*k]));
        out=std::move(b);return true;
    }
    return false;
}
struct Clips {                                  // the small body of the world map, as the game has it in memory
    std::vector<Bone> bones;std::vector<std::pair<unsigned,unsigned>> list;  // first pose, poses
    std::vector<std::array<int16_t,4>> root;std::vector<std::vector<Turn>> poses;
};
// Which small bone moves a town bone; 0: it keeps its rest. The shoulder of a town body is two bones
// (the small one has a single longer one), and its hands, feet and neck are bones of their own.
static std::vector<int> partners(const std::vector<Bone>& town){
    std::vector<int> to(town.size()+1,0);
    const auto child=[&](int of){for(size_t i=0;i<town.size();++i)if(town[i].parent==of&&of)return int(i)+1;return 0;};
    for(int i=1;i<=8;++i)to[i]=i;
    for(int side=0;side<2;++side){
        const int arm=child(child(side?6:4)),leg=child(side?8:7);
        if(arm){to[arm]=side?10:9;if(const int fore=child(arm))to[fore]=side?14:13;}
        if(leg){to[leg]=side?12:11;if(const int shin=child(leg))to[shin]=side?16:15;}
    }
    return to;
}
static std::vector<Matrix> chain(const std::vector<Bone>& bones,const std::vector<Turn>& turns){
    std::vector<Matrix> g(bones.size());
    for(size_t i=0;i<bones.size();++i){const Matrix m=matrix(turns[i]);g[i]=bones[i].parent?product(g[bones[i].parent-1],m):m;}
    return g;
}
static double tall(const std::vector<Bone>& bones,int leg,int shin){return std::abs(bones[leg-1].length)+std::abs(bones[shin-1].length);}
struct Ready {                                  // what the game is given; offsets from the start of bytes
    std::vector<BYTE> bytes;uint32_t bones=0,triangles=0,corners=0,info=0,skin=0,table=0,keys=0,work=0,spare=0,prims[2]{},bone_count=0,face_count=0,group_count=0;
    std::vector<uint32_t> clip;std::vector<int> bone_of;
    std::vector<std::array<float,3>> shape;     // the corners before rounding to the game's units
};
static constexpr unsigned first_low=8,lows=240;  // the edges of a page are where the game moves a coordinate
static bool make(const Body& town,const Clips& small,Ready& r){
    r={};const size_t n=town.bones.size();
    if(!town.good()||small.bones.size()!=16||small.poses.empty()||town.faces.size()>lows*16)return false;
    const auto to=partners(town.bones);
    for(int i=1;i<=16;++i)if(std::find(to.begin(),to.end(),i)==to.end())return false;
    const int leg=int(std::find(to.begin(),to.end(),11)-to.begin()),shin=int(std::find(to.begin(),to.end(),15)-to.begin());
    int foot=0;for(size_t i=0;i<n;++i)if(town.bones[i].parent==shin)foot=int(i)+1;
    if(!foot)return false;
    // The size comes from the legs, hip to ground, so that the steps of the clips fit.
    const double size=tall(small.bones,11,15)/(tall(town.bones,leg,shin)+std::abs(town.bones[foot-1].length));
    const auto put=[&](const void* from,size_t bytes){while(r.bytes.size()%16)r.bytes.push_back(0);const uint32_t at=uint32_t(r.bytes.size());const auto p=(const BYTE*)from;
        if(from)r.bytes.insert(r.bytes.end(),p,p+bytes);else r.bytes.resize(at+bytes);return at;};
    r.bytes.assign(0x60,0);
    auto bones=town.bone_bytes;
    for(size_t i=0;i<n;++i){const int16_t l=int16_t(floor(town.bones[i].length*size+.5));memcpy(&bones[64*i+8],&l,2);}
    r.bones=put(bones.data(),bones.size());r.bone_count=uint32_t(n);
    // Every corner of a triangle carries the triangle's number instead of its place in the picture: the
    // drawing puts the place back (draw), with the depth the game leaves out.
    std::vector<BYTE> triangles,prims;
    for(size_t i=0;i<town.faces.size();++i){
        BYTE t[24]{},p[32]{};memcpy(t,town.faces[i].corner,6);BYTE c[3][2];
        for(int k=0;k<3;++k){c[k][0]=BYTE(first_low+i%lows);c[k][1]=BYTE(0x40|k<<4|i/lows);memcpy(t+6+2*k,c[k],2);}
        const uint16_t clut=0x3f81,page=0x000f;const uint32_t one=1;
        memcpy(t+12,&clut,2);memcpy(t+14,&page,2);t[16]=t[17]=t[18]=0x80;t[19]=0x7f;memcpy(t+20,&one,4);
        p[3]=7;p[4]=p[5]=p[6]=0x66;p[7]=0x24;for(int k=0;k<3;++k)memcpy(p+12+8*k,c[k],2);memcpy(p+14,&clut,2);memcpy(p+22,&page,2);
        triangles.insert(triangles.end(),t,t+24);prims.insert(prims.end(),p,p+32);
    }
    r.triangles=put(triangles.data(),triangles.size());r.face_count=uint32_t(town.faces.size());
    std::vector<int16_t> corners;
    for(const auto& c:town.corners){std::array<float,3> s;for(int k=0;k<3;++k){s[k]=float(c[k]*size/town.corner_unit);corners.push_back(int16_t(floor(s[k]+.5f)));}corners.push_back(0);r.shape.push_back(s);}
    r.corners=put(corners.data(),corners.size()*2);
    r.info=put(town.info.data(),town.info.size());r.skin=put(town.skin.data(),town.skin.size()*8);r.group_count=uint32_t(town.skin.size());
    r.bone_of.assign(town.corners.size(),0);for(const auto& g:town.skin)for(int i=0;i<g[1];++i)r.bone_of[g[0]+i]=g[2];
    std::vector<uint16_t> table;std::vector<BYTE> keys;
    const auto stand=chain(small.bones,small.poses[0]),rest=chain(town.bones,town.rest);
    std::vector<Matrix> apart(n);
    for(size_t i=0;i<n;++i)apart[i]=to[i+1]?product(inverse(stand[to[i+1]-1]),rest[i]):matrix(town.rest[i]);
    for(const auto& clip:small.list){
        table.push_back(uint16_t(clip.second));table.push_back(uint16_t(n+1));r.clip.push_back(uint32_t(keys.size()));
        std::vector<Turn> before(town.rest);
        for(unsigned f=clip.first;f<clip.first+clip.second;++f){
            const auto moved=chain(small.bones,small.poses[f]);std::vector<Matrix> whole(n);
            const size_t at=keys.size();keys.resize(at+4+4*(n+1));memcpy(&keys[at],small.root[f].data(),8);
            for(size_t i=0;i<n;++i){
                const int parent=town.bones[i].parent;
                whole[i]=to[i+1]?product(moved[to[i+1]-1],apart[i]):product(whole[parent-1],apart[i]);
                before[i]=to[i+1]?turn(parent?product(inverse(whole[parent-1]),whole[i]):whole[i],&before[i]):town.rest[i];
                write_turn(before[i],&keys[at+8+4*i]);
            }
        }
    }
    r.table=put(table.data(),table.size()*2);r.keys=put(keys.data(),keys.size());
    for(auto& c:r.clip)c+=r.keys;
    r.work=put(nullptr,64*(n+3));r.spare=put(nullptr,2*(town.faces.size()+8));
    r.prims[0]=put(prims.data(),prims.size());r.prims[1]=put(prims.data(),prims.size());put(nullptr,16);
    return true;
}
}
