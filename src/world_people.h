// Squall, Zell and Selphie on the world map with the bodies they have in towns.
//
// The world map has a small body of its own for each of them (and one for Squall in uniform). The game draws
// whatever body the walker's record points at, so a town body made ready (world_people_model.h) is laid in a
// stretch of the game's address space that it does not use, and the record is pointed there. The game goes on
// animating, placing and sorting it. When the option is off the record is given back what it had.
//
// Two things the game does not do for such a body are done when it is drawn: its own picture, in the colours and
// size the Remaster has for towns, and a depth for every corner. The game gives one coarse depth to a whole
// triangle, which is enough for a body of 160 but mixes up hair and face in one of 2400.
namespace world_people {
// The small body is told by what it is made of. The unit of the town body's corners is not in its file: it was
// measured from how the game draws them in a town (Squall, Zell, Selphie) and, for the uniform, from the head,
// which is Squall's own at 1/1.39.
struct Who {const char* name;uint16_t triangles,squares;double corner_unit;};
static constexpr Who people[]={{"d000",68,95,104},{"d002",70,96,75},{"d009",44,116,75},{"d027",60,100,104}};
static constexpr unsigned count=unsigned(std::size(people));
struct Person {Body body;small_png::Picture picture;Ready ready;BYTE* host=nullptr;GLuint texture=0;bool failed=false;};
static Person cast[count];
static std::atomic<int> loaded{0};              // 0 not asked for, 1 reading, 2 ready, -1 the files were not there
static constexpr uint32_t home=0x0b000000,room=0x80000;
static Edition records={0x25030d8,0x2a071a8};

// ---- the game's files ----
struct Files {
    HANDLE zzz=INVALID_HANDLE_VALUE;std::unordered_map<std::string,std::pair<uint64_t,uint32_t>> all;
    using Inside=texture_dump::bg::Inside;using Archive=texture_dump::bg::Archive;
    ~Files(){if(zzz!=INVALID_HANDLE_VALUE)CloseHandle(zzz);}
    bool at(uint64_t where,void* to,size_t bytes){LARGE_INTEGER p;p.QuadPart=LONGLONG(where);DWORD got=0;return SetFilePointerEx(zzz,p,nullptr,FILE_BEGIN)&&ReadFile(zzz,to,DWORD(bytes),&got,nullptr)&&got==bytes;}
    bool open(){
        zzz=CreateFileA("main.zzz",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        uint32_t n=0;if(zzz==INVALID_HANDLE_VALUE||!at(0,&n,4)||n>(1u<<20))return false;
        std::vector<BYTE> list(size_t(n)*280+4096);LARGE_INTEGER p{};DWORD got=0;
        if(!SetFilePointerEx(zzz,p,nullptr,FILE_BEGIN)||!ReadFile(zzz,list.data(),DWORD(list.size()),&got,nullptr))return false;
        size_t i=4;
        for(uint32_t k=0;k<n;++k){
            if(i+4>got)return false;uint32_t length;memcpy(&length,&list[i],4);i+=4;if(length>1024||i+length+12>got)return false;
            std::string name((const char*)&list[i],length);i+=length;texture_dump::bg::lower(name);
            uint64_t where;uint32_t size;memcpy(&where,&list[i],8);memcpy(&size,&list[i+8],4);i+=12;all[name]={where,size};
        }
        return true;
    }
    bool whole(const std::string& name,std::vector<BYTE>& out){const auto f=all.find(name);if(f==all.end()||f->second.second>(32u<<20))return false;out.resize(f->second.second);return at(f->second.first,out.data(),out.size());}
    bool unpack(const Inside& f,uint64_t base,const std::vector<BYTE>* memory,std::vector<BYTE>& out){
        if(f.size>(64u<<20))return false;
        const auto get=[&](uint64_t from,void* to,size_t bytes){if(!memory)return at(base+from,to,bytes);if(from+bytes>memory->size())return false;memcpy(to,memory->data()+from,bytes);return true;};
        if(!f.packed){out.resize(f.size);return get(f.offset,out.data(),f.size);}
        uint32_t packed=0;if(!get(f.offset,&packed,4)||packed>(64u<<20))return false;
        std::vector<BYTE> raw(packed);if(!get(f.offset+4,raw.data(),packed))return false;
        bool ok=false;
        if(f.packed==1)ok=texture_dump::bg::lzss(raw.data(),raw.size(),out,f.size);
        else if(packed>=8&&!memcmp(raw.data(),"4ZL_",4))ok=texture_dump::bg::lz4(raw.data()+8,raw.size()-8,out,f.size);
        if(ok)out.resize(f.size);return ok;
    }
    // An archive inside data\field.fs, by its name.
    bool inner(const Archive& field,uint64_t base,const std::string& name,std::vector<BYTE>& fs,Archive& list){
        std::vector<BYTE> part[2];bool have[3]{};
        for(size_t k=0;k<field.names.size();++k)for(int j=0;j<3;++j){
            static const char* const tail[3]={".fs",".fi",".fl"};
            if(!texture_dump::bg::ends(field.names[k],("\\"+name+tail[j]).c_str()))continue;
            have[j]=unpack(field.files[k],base,nullptr,j?part[j-1]:fs);
        }
        return have[0]&&have[1]&&have[2]&&texture_dump::bg::listing(part[0],part[1],list);
    }
    bool take(const Archive& list,const std::vector<BYTE>& fs,const std::string& name,std::vector<BYTE>& out){
        for(size_t k=0;k<list.names.size();++k)if(texture_dump::bg::ends(list.names[k],("\\"+name).c_str()))return unpack(list.files[k],0,&fs,out);
        return false;
    }
};
// The colour of the picture's holes is black, and it would show around hair and fur: give them their neighbours'.
static void fill_holes(small_png::Picture& p){
    for(int pass=0;pass<12;++pass){
        const auto from=p.rgba;
        for(int y=0;y<p.h;++y)for(int x=0;x<p.w;++x){
            BYTE* to=&p.rgba[(size_t(y)*p.w+x)*4];if(to[3]||(to[0]|to[1]|to[2]))continue;
            int sum[3]{},n=0;
            for(int j=-1;j<2;++j)for(int i=-1;i<2;++i){
                if(x+i<0||y+j<0||x+i>=p.w||y+j>=p.h)continue;
                const BYTE* c=&from[(size_t(y+j)*p.w+x+i)*4];if(!c[3]&&!(c[0]|c[1]|c[2]))continue;
                for(int k=0;k<3;++k)sum[k]+=c[k];++n;
            }
            if(n)for(int k=0;k<3;++k)to[k]=BYTE(std::max(1,sum[k]/n));
        }
    }
}
static bool load(){
    Files files;if(!files.open())return false;
    const auto field_fs=files.all.find("data\\field.fs");if(field_fs==files.all.end())return false;
    std::vector<BYTE> fi,fl,models,room_files,standing;Files::Archive field,chars,hall;
    if(!files.whole("data\\field.fi",fi)||!files.whole("data\\field.fl",fl)||!texture_dump::bg::listing(fi,fl,field)||
       !files.inner(field,field_fs->second.first,"main_chr",models,chars)||
       !files.inner(field,field_fs->second.first,"bghall_1",room_files,hall)||!files.take(hall,room_files,"chara.one",standing))return false;
    for(unsigned i=0;i<count;++i){
        std::vector<BYTE> bytes;const std::string name=people[i].name;small_png::Picture both;
        if(!files.take(chars,models,name+".mch",bytes)||!read_body(bytes,standing,people[i].name,cast[i].body)||
           !files.whole("textures\\field.fs\\field_hd_new\\"+name+"_0.png",bytes)||!small_png::read(bytes,both)||both.w!=2*both.h)return false;
        cast[i].body.corner_unit=people[i].corner_unit;
        // The picture comes twice, side by side: eyes open and eyes shut.
        auto& p=cast[i].picture;p.w=p.h=both.h;p.rgba.resize(size_t(p.w)*p.h*4);
        for(int y=0;y<p.h;++y)memcpy(&p.rgba[size_t(y)*p.w*4],&both.rgba[size_t(y)*both.w*4],size_t(p.w)*4);
        fill_holes(p);
    }
    return true;
}
static DWORD WINAPI load_thread(void*){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    bool ok=false;try{ok=load();}catch(...){}
    log(ok?"world map people: the town bodies are ready\n":"world map people: the town bodies could not be read; the world map keeps its own\n");
    loaded=ok?2:-1;return 0;
}
static bool wanted(){return display_settings.world_town_models&&engine_layout;}
static void prepare(){
    if(loaded||!wanted())return;
    loaded=1;const HANDLE h=CreateThread(nullptr,0,load_thread,nullptr,0,nullptr);
    if(h)CloseHandle(h);else loaded=-1;
}

// ---- the walker's record ----
static constexpr int record_words=36;
struct Worn {uint32_t record=0;uint32_t had[record_words]{};std::vector<uint32_t> clip;};
static Worn worn[count];static int shown=-1;    // who is drawn with a town body, or -1
template<class T> static bool put(uint32_t at,T value){if(auto p=(T*)native_pose::writable_guest(at,sizeof(T))){*p=value;return true;}return false;}
static bool lay(unsigned i){
    Person& p=cast[i];const auto& r=p.ready;
    if(r.bytes.size()>room)return false;
    if(!p.host){
        const auto table=(uint32_t*)((BYTE*)engine+engine_layout->guest_pages);const uint32_t page=(home+i*room)>>12;
        for(uint32_t k=0;k<room/4096;++k)if(table[page+k]){log("world map people: the game uses that memory\n");return false;}
        p.host=(BYTE*)VirtualAlloc(nullptr,room,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);if(!p.host)return false;
        for(uint32_t k=0;k<room/4096;++k)table[page+k]=uint32_t(uintptr_t(p.host)+k*4096);
    }
    memcpy(p.host,r.bytes.data(),r.bytes.size());return true;
}
static bool read_clips(const uint32_t* model,Clips& out,std::vector<uint32_t>& starts){
    BYTE bone[64];
    for(int i=0;i<16;++i){if(!native_pose::fetch(model[0]+0x40+64*i,bone,64))return false;uint16_t parent;int16_t length;memcpy(&parent,bone,2);memcpy(&length,bone+8,2);if(parent>i)return false;out.bones.push_back({parent,length});}
    uint32_t at=model[22];
    for(unsigned c=0;model[21]+4*c<model[22]&&c<16;++c){
        uint16_t n[2];if(!native_pose::fetch(model[21]+4*c,n,4)||n[1]!=17||!n[0]||n[0]>200)break;
        starts.push_back(at);out.list.push_back({unsigned(out.poses.size()),n[0]});
        for(unsigned f=0;f<n[0];++f,at+=72){
            BYTE pose[72];if(!native_pose::fetch(at,pose,72))return false;
            std::array<int16_t,4> root;memcpy(root.data(),pose,8);out.root.push_back(root);
            std::vector<Turn> turns;for(int b=0;b<16;++b)turns.push_back(read_turn(pose+8+4*b));out.poses.push_back(std::move(turns));
        }
    }
    return !out.list.empty();
}
static void dress(uint32_t record,const uint32_t* a,unsigned i,const uint32_t* model){
    Person& p=cast[i];if(p.failed)return;
    Clips small;Worn w;w.record=record;memcpy(w.had,a,sizeof(w.had));
    if(!read_clips(model,small,w.clip)||!make(p.body,small,p.ready)||!lay(i)){p.failed=true;log("world map people: one body could not be made\n");return;}
    const auto& r=p.ready;const uint32_t base=home+i*room;
    size_t clip=0;while(clip<w.clip.size()&&w.clip[clip]!=a[2])++clip;
    if(clip==w.clip.size())return;              // mid-change: the next frame has it settled
    uint32_t n[24];memcpy(n,model,sizeof(n));
    n[0]=base+r.bones-0x40;n[1]=n[2]=n[3]=base+r.triangles;n[4]=n[5]=n[6]=base+r.corners;n[7]=base+r.info;n[8]=base+r.skin;
    n[10]=r.group_count;n[11]=r.bone_count;n[14]=r.face_count;n[15]=0;n[21]=base+r.table;n[22]=base+r.keys;
    memcpy(p.host,n,sizeof(n));
    native_pose::fetch(a[1],p.host+r.work,64);memcpy(p.host+r.work+64,p.host+r.bones,64*r.bone_count);
    put(record,base);put(record+4,base+r.work);put(record+8,base+r.clip[clip]);put(record+14,uint16_t(r.bone_count+1));
    put(record+0x54,base+r.prims[a[21]==a[23]&&a[21]!=a[22]?1:0]);put(record+0x58,base+r.prims[0]);put(record+0x5c,base+r.prims[1]);
    put(record+0x68,base+r.table);put(record+0x6c,base+r.keys);put(record+0x80,base+r.spare);
    worn[i]=std::move(w);shown=int(i);
}
static void undress(uint32_t record,const uint32_t* a,unsigned i){
    const Worn& w=worn[i];const auto& r=cast[i].ready;if(w.record!=record)return;
    size_t clip=0;while(clip<r.clip.size()&&home+i*room+r.clip[clip]!=a[2])++clip;
    if(clip==r.clip.size())return;
    put(record,w.had[0]);put(record+4,w.had[1]);put(record+8,w.clip[clip]);put(record+14,uint16_t(w.had[3]>>16));
    for(int at:{0x54,0x58,0x5c,0x68,0x6c,0x80})put(record+at,w.had[at/4]);
    if(shown==int(i))shown=-1;
}
// Before the game poses the bodies of the world map.
static void step(){
    prepare();shown=-1;
    if(loaded!=2)return;
    for(unsigned slot=0;slot<32;++slot){
        uint32_t record=0,a[record_words],model[24];
        if(!native_pose::fetch(records+4*slot,&record,4)||!record||!native_pose::fetch(record,a,sizeof(a))||int32_t(a[0])==-1)continue;
        if(a[0]>=home&&a[0]<home+count*room){
            const unsigned i=(a[0]-home)/room;if(wanted())shown=int(i);else undress(record,a,i);
            continue;
        }
        if(!wanted()||!native_pose::fetch(a[0],model,sizeof(model))||model[11]!=16||model[10]!=11)continue;
        for(unsigned i=0;i<count;++i)if(model[14]==people[i].triangles&&model[15]==people[i].squares)dress(record,a,i,model);
    }
}

// ---- the drawing ----
// The lens of the world map, and the depth the game gives a distance (measured from 1400 to 7200 away).
static constexpr double lens=2048,depth_step=.1247/65536,depth_base=97.6/65536;
static unsigned posed_frame=0;static std::vector<std::array<float,3>> seen;  // the corners from the camera, this frame
static void look(const Person& p){
    const auto& r=p.ready;seen.resize(r.shape.size());
    struct View {double m[3][3],t[3];};std::vector<View> views(r.bone_count+1);
    for(uint32_t b=1;b<=r.bone_count;++b){
        const BYTE* at=p.host+r.work+64*b;int16_t m[9];int32_t t[3];memcpy(m,at+20,18);memcpy(t,at+40,12);
        for(int i=0;i<9;++i)views[b].m[i/3][i%3]=m[i]/4096.;for(int i=0;i<3;++i)views[b].t[i]=t[i];
    }
    for(size_t i=0;i<seen.size();++i){const View& v=views[r.bone_of[i]];const auto& s=r.shape[i];for(int k=0;k<3;++k)seen[i][k]=float(v.m[k][0]*s[0]+v.m[k][1]*s[1]+v.m[k][2]*s[2]+v.t[k]);}
}
static GLuint picture_of(Person& p){
    if(p.texture&&glIsTexture(p.texture))return p.texture;
    GLint align=4,row=0;glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);
    glGenTextures(1,&p.texture);glBindTexture(GL_TEXTURE_2D,p.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glTexParameteri(GL_TEXTURE_2D,0x8191,1);    // GL_GENERATE_MIPMAP: from afar he is a hundred pixels high
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,p.picture.w,p.picture.h,0,GL_RGBA,GL_UNSIGNED_BYTE,p.picture.rgba.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,align);glPixelStorei(GL_UNPACK_ROW_LENGTH,row);
    return p.texture;
}
// The number a corner carries instead of its place in the picture.
static bool mark(const float* uv,unsigned faces,unsigned& face,unsigned& corner){
    const int u=int(uv[0]*256+.25f),v=int(uv[1]*256+.25f);
    if(u<int(first_low)||u>=int(first_low+lows)||(v&0xc0)!=0x40||v>0x6f)return false;
    corner=(v>>4)&3;face=(v&15)*lows+u-first_low;return face<faces;
}
// Puts picture place, depth and position into the game's own corners; old takes what they were.
static bool finish(const Ready& r,BYTE* places,int place_step,BYTE* uvs,int uv_step,const uint16_t* indices,int n,std::vector<std::array<float,5>>& old,const Body& body){
    if(n<3||n%3)return false;
    for(int t=0;t<n;t+=3){
        unsigned face[3],corner[3];
        for(int k=0;k<3;++k)if(!mark((const float*)(uvs+indices[t+k]*uv_step),r.face_count,face[k],corner[k]))return false;
        if(face[0]!=face[1]||face[0]!=face[2]||((1<<corner[0])|(1<<corner[1])|(1<<corner[2]))!=7)return false;
    }
    old.resize(n);
    for(int i=0;i<n;++i){const float* p=(const float*)(places+indices[i]*place_step);const float* uv=(const float*)(uvs+indices[i]*uv_step);old[i]={p[0],p[1],p[2],uv[0],uv[1]};}
    for(int i=0;i<n;++i){
        unsigned face=0,corner=0;mark(&old[i][3],r.face_count,face,corner);
        const auto& f=body.faces[face];const auto& s=seen[f.corner[corner]];
        float* p=(float*)(places+indices[i]*place_step);float* uv=(float*)(uvs+indices[i]*uv_step);
        uv[0]=f.uv[2*corner]/128.f;uv[1]=f.uv[2*corner+1]/128.f;
        p[2]=float(std::max(0.,std::min(1.,depth_base+s[2]*depth_step)));
        if(s[2]>1){     // the game rounds to a quarter of its pixels
            const float x=float(320+lens*s[0]/s[2]),y=float(240+lens*s[1]/s[2]);
            if(std::abs(x-p[0])<=.3f&&std::abs(y-p[1])<=.3f){p[0]=x;p[1]=y;}
        }
    }
    return true;
}
static std::vector<std::array<float,5>> kept;static BYTE *kept_place=nullptr,*kept_uv=nullptr;static int kept_place_step=0,kept_uv_step=0;static const uint16_t* kept_index=nullptr;
Draw::Draw(GLenum mode,GLsizei n,GLenum type,const void* indices){
    if(shown<0||mode!=GL_TRIANGLES||type!=GL_UNSIGNED_SHORT||!indices||n<3||n%3||inside||tracked_active_texture()!=GL_TEXTURE0)return;
    const GLint bound=active_binding();if(bound<=0||game_mode()!=2)return;
    Person& p=cast[shown];
    const auto uv=query_array(GL_TEXTURE_COORD_ARRAY,GL_TEXTURE_COORD_ARRAY_POINTER,GL_TEXTURE_COORD_ARRAY_SIZE,GL_TEXTURE_COORD_ARRAY_TYPE,GL_TEXTURE_COORD_ARRAY_STRIDE,0x889A,false);
    if(!uv.enabled||uv.binding||!uv.p||uv.type!=GL_FLOAT||!uv.stride)return;
    unsigned face,corner;const auto index=(const uint16_t*)indices;
    if(!mark((const float*)(uv.p+index[0]*uv.stride),p.ready.face_count,face,corner))return;
    const auto place=query_array(GL_VERTEX_ARRAY,GL_VERTEX_ARRAY_POINTER,GL_VERTEX_ARRAY_SIZE,GL_VERTEX_ARRAY_TYPE,GL_VERTEX_ARRAY_STRIDE,0x8896,false);
    if(!place.enabled||place.binding||!place.p||place.type!=GL_FLOAT||place.size<3||!place.stride)return;
    if(posed_frame!=native_pose::guest_page_frame){posed_frame=native_pose::guest_page_frame;look(p);}
    if(!finish(p.ready,(BYTE*)place.p,place.stride,(BYTE*)uv.p,uv.stride,index,n,kept,p.body))return;
    kept_place=(BYTE*)place.p;kept_uv=(BYTE*)uv.p;kept_place_step=place.stride;kept_uv_step=uv.stride;kept_index=index;
    source=bound;first=(float*)kept_place;glBindTexture(GL_TEXTURE_2D,picture_of(p));
}
Draw::~Draw(){
    if(!first)return;
    for(size_t i=0;i<kept.size();++i){float* p=(float*)(kept_place+kept_index[i]*kept_place_step);float* uv=(float*)(kept_uv+kept_index[i]*kept_uv_step);memcpy(p,kept[i].data(),12);memcpy(uv,&kept[i][3],8);}
    glBindTexture(GL_TEXTURE_2D,source);
}
}
