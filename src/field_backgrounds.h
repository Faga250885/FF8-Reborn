// The pre-rendered backgrounds of the fields (towns, rooms, roads), sharp.
//
// The game keeps a field's background as tiles of 16x16 in pages of 256x256, one page for every stretch of the
// field's picture and palette its tiles use, and draws the tiles straight from those pages. The pack
// (FF8_texbg.idx + .dat) holds, for every field, those tiles at four times the size.
//
// A page cannot be told by its colours: the field's script lights, tints and animates the palettes (a sky that
// moves, a lamp that flickers), so what the game uploads seldom has the colours of its files. It is told by its
// drawing. The field the game is in is read from the game; its picture (which palette entry every texel takes) is
// read from the game's own files; a page the game uploads is one of the field's when each palette entry of that
// stretch has one colour all over the tiles the field uses.
//
// The sharp page is then the pack's tiles, moved in colour by what the game's page differs from them at the page's
// own size: the colours stay the ones the game has in the page at that moment, so a palette that moves goes on
// moving. That sum is one pass on the card, done again when the game writes the page.
namespace bg {
static int state=-1;                                    // -1 not looked at, 0 no pack or no game files, 1 ready
struct Field{char name[12];uint32_t first,count;};
struct Picture{uint8_t page,eight,palette,zero;};
static std::vector<Field> fields;static std::vector<Picture> pictures;static std::vector<uint32_t> slots;
static HANDLE dat=INVALID_HANDLE_VALUE,zzz=INVALID_HANDLE_VALUE;
// ---- the game's files: main.zzz holds data\field.fs (+ .fi, .fl), which holds one archive a field ----
struct Inside{uint32_t size,offset,packed;};
struct Archive{std::vector<Inside> files;std::vector<std::string> names;};
static uint64_t field_fs=0;static Archive outer;static std::vector<std::string> map_names;
// Field archives can be nested below mapdata. The old suffix scan used
// the last matching file, so later entries replace earlier ones here too.
static std::unordered_map<std::string,size_t> outer_by_name;
static void index_maps(){
    outer_by_name.clear();
    for(size_t k=0;k<outer.names.size();++k){
        const auto& path=outer.names[k];
        if(path.find("\\mapdata\\")!=std::string::npos)
            outer_by_name[path.substr(path.rfind('\\')+1)]=k;
    }
}
static bool read_at(uint64_t where,void* to,size_t bytes){
    LARGE_INTEGER at;at.QuadPart=LONGLONG(where);DWORD got=0;
    return SetFilePointerEx(zzz,at,nullptr,FILE_BEGIN)&&ReadFile(zzz,to,DWORD(bytes),&got,nullptr)&&got==bytes;
}
static bool lz4(const BYTE* src,size_t n,std::vector<BYTE>& out,size_t size){
    out.clear();out.reserve(size);size_t i=0;
    while(i<n){
        const unsigned token=src[i++];size_t literal=token>>4;
        if(literal==15)for(;;){if(i>=n)return false;const unsigned c=src[i++];literal+=c;if(c!=255)break;}
        if(i+literal>n)return false;
        out.insert(out.end(),src+i,src+i+literal);i+=literal;
        if(i>=n)break;
        if(i+2>n)return false;
        const size_t offset=src[i]|(size_t(src[i+1])<<8);i+=2;size_t match=token&15;
        if(match==15)for(;;){if(i>=n)return false;const unsigned c=src[i++];match+=c;if(c!=255)break;}
        match+=4;if(!offset||offset>out.size())return false;
        size_t from=out.size()-offset;for(size_t k=0;k<match;++k)out.push_back(out[from+k]);
    }
    return out.size()>=size;
}
static bool lzss(const BYTE* src,size_t n,std::vector<BYTE>& out,size_t size){
    out.clear();out.reserve(size);BYTE window[4096]{};unsigned r=0xFEE;size_t i=0;
    while(i<n){
        const unsigned flags=src[i++];
        for(int b=0;b<8&&i<n;++b){
            if(flags>>b&1){const BYTE c=src[i++];out.push_back(c);window[r]=c;r=(r+1)&0xFFF;}
            else{
                if(i+1>=n){i=n;break;}
                const unsigned lo=src[i],hi=src[i+1];i+=2;const unsigned offset=lo|((hi&0xF0)<<4),length=(hi&15)+3;
                for(unsigned k=0;k<length;++k){const BYTE c=window[(offset+k)&0xFFF];out.push_back(c);window[r]=c;r=(r+1)&0xFFF;}
            }
        }
    }
    return out.size()>=size;
}
// One file of an archive whose bytes start at `base` of main.zzz (memory==nullptr) or lie in memory.
static bool unpack(const Inside& f,uint64_t base,const std::vector<BYTE>* memory,std::vector<BYTE>& out){
    if(f.size>(64u<<20))return false;
    std::vector<BYTE> raw;
    const auto fetch=[&](uint64_t at,void* to,size_t bytes){
        if(memory){if(at+bytes>memory->size())return false;memcpy(to,memory->data()+at,bytes);return true;}
        return read_at(base+at,to,bytes);
    };
    if(!f.packed){out.resize(f.size);return fetch(f.offset,out.data(),f.size);}
    uint32_t packed=0;if(!fetch(f.offset,&packed,4)||packed>(64u<<20))return false;
    raw.resize(packed);if(!fetch(f.offset+4,raw.data(),packed))return false;
    bool ok=false;
    if(f.packed==1)ok=lzss(raw.data(),raw.size(),out,f.size);
    else if(packed>=8&&!memcmp(raw.data(),"4ZL_",4))ok=lz4(raw.data()+8,raw.size()-8,out,f.size);
    if(ok)out.resize(f.size);
    return ok;
}
static void lower(std::string& s){for(char& c:s)if(c>='A'&&c<='Z')c=char(c+32);}
static bool listing(const std::vector<BYTE>& fi,const std::vector<BYTE>& fl,Archive& a){
    a.files.clear();a.names.clear();
    std::string name;
    for(size_t i=0;i<=fl.size();++i){
        const char c=i<fl.size()?char(fl[i]):'\n';
        if(c=='\r')continue;
        if(c=='\n'){if(!name.empty()){lower(name);a.names.push_back(name);name.clear();}continue;}
        name+=c;
    }
    if(fi.size()<a.names.size()*12)return false;
    a.files.resize(a.names.size());
    for(size_t k=0;k<a.names.size();++k){uint32_t v[3];memcpy(v,fi.data()+k*12,12);a.files[k]={v[0],v[1],v[2]};}
    return true;
}
static bool ends(const std::string& s,const char* tail){const size_t n=strlen(tail);return s.size()>=n&&!s.compare(s.size()-n,n,tail);}
static bool open_game(){
    zzz=CreateFileA("main.zzz",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_RANDOM_ACCESS,nullptr);
    if(zzz==INVALID_HANDLE_VALUE)return false;
    uint32_t count=0;if(!read_at(0,&count,4)||count>(1u<<20))return false;
    // The list of main.zzz, read in pieces: only the three files of the fields are wanted.
    uint64_t at=4;struct Whole{uint64_t offset;uint32_t size;}want[3]{};int found=0;
    std::vector<BYTE> piece(1<<16);size_t have=0,pos=0;uint64_t file_at=4;
    const auto need=[&](size_t bytes){
        if(have-pos>=bytes)return true;
        memmove(piece.data(),piece.data()+pos,have-pos);have-=pos;pos=0;
        if(piece.size()<bytes)piece.resize(bytes);
        LARGE_INTEGER where;where.QuadPart=LONGLONG(file_at);DWORD got=0;
        if(!SetFilePointerEx(zzz,where,nullptr,FILE_BEGIN)||!ReadFile(zzz,piece.data()+have,DWORD(piece.size()-have),&got,nullptr))return false;
        have+=got;file_at+=got;return have-pos>=bytes;
    };
    (void)at;
    for(uint32_t i=0;i<count&&found<3;++i){
        if(!need(4))return false;
        uint32_t length=0;memcpy(&length,piece.data()+pos,4);pos+=4;if(length>1024||!need(length+12))return false;
        std::string name((const char*)piece.data()+pos,length);pos+=length;lower(name);
        Whole w;memcpy(&w.offset,piece.data()+pos,8);memcpy(&w.size,piece.data()+pos+8,4);pos+=12;
        const int which=name=="data\\field.fs"?0:name=="data\\field.fi"?1:name=="data\\field.fl"?2:-1;
        if(which>=0){want[which]=w;++found;}
    }
    if(found<3||want[1].size>(8u<<20)||want[2].size>(8u<<20))return false;
    std::vector<BYTE> fi(want[1].size),fl(want[2].size);
    if(!read_at(want[1].offset,fi.data(),fi.size())||!read_at(want[2].offset,fl.data(),fl.size())||!listing(fi,fl,outer))return false;
    field_fs=want[0].offset;
    index_maps();
    // The fields by number: mapdata.fs holds "maplist", a name a line.
    int part[3]={-1,-1,-1};static const char* const tails[3]={"\\field\\mapdata.fs","\\field\\mapdata.fi","\\field\\mapdata.fl"};
    for(size_t k=0;k<outer.names.size();++k)for(int j=0;j<3;++j)if(ends(outer.names[k],tails[j]))part[j]=int(k);
    if(part[0]<0||part[1]<0||part[2]<0)return false;
    std::vector<BYTE> fs,list;Archive inner;
    if(!unpack(outer.files[part[0]],field_fs,nullptr,fs)||!unpack(outer.files[part[1]],field_fs,nullptr,fi)||!unpack(outer.files[part[2]],field_fs,nullptr,fl)||!listing(fi,fl,inner))return false;
    for(size_t k=0;k<inner.names.size();++k)if(ends(inner.names[k],"maplist")){
        if(!unpack(inner.files[k],0,&fs,list))return false;
        std::string name;
        for(size_t i=0;i<=list.size();++i){
            const char c=i<list.size()?char(list[i]):'\n';
            if(c=='\r')continue;
            if(c=='\n'){lower(name);map_names.push_back(name);name.clear();continue;}
            name+=c;
        }
    }
    return !map_names.empty();
}
// The picture of a field: 24 palettes of 256 colours, then 256 rows of 1664 palette entries (13 stretches of 128).
static bool read_mim(const std::string& name,std::vector<BYTE>& mim){
    size_t part[3];static const char* const kinds[3]={".fs",".fi",".fl"};
    for(int j=0;j<3;++j){
        const auto found=outer_by_name.find(name+kinds[j]);
        if(found==outer_by_name.end())return false;
        part[j]=found->second;
    }
    std::vector<BYTE> fs,fi,fl;Archive inner;
    if(!unpack(outer.files[part[0]],field_fs,nullptr,fs)||!unpack(outer.files[part[1]],field_fs,nullptr,fi)||!unpack(outer.files[part[2]],field_fs,nullptr,fl)||!listing(fi,fl,inner))return false;
    const std::string suffix=name+".mim";
    for(size_t k=0;k<inner.names.size();++k)if(ends(inner.names[k],suffix.c_str()))
        return inner.files[k].size==438272&&unpack(inner.files[k],0,&fs,mim);
    return false;
}
static void open(){
    state=0;
    if(!hd_pack_installed.load())return;
    FILE* f=fopen("FF8_texbg.idx","rb");if(!f)return;
    struct{char magic[8];uint32_t fields,pictures,stored;} head{};
    bool ok=fread(&head,sizeof(head),1,f)==1&&!memcmp(head.magic,"FF8TXBG1",8)&&head.fields<4096&&head.pictures<(1u<<20);
    if(ok){
        fields.resize(head.fields);pictures.resize(head.pictures);slots.resize(size_t(head.pictures)*256);
        ok=fread(fields.data(),sizeof(Field),head.fields,f)==head.fields&&fread(pictures.data(),4,head.pictures,f)==head.pictures&&
            fread(slots.data(),4,slots.size(),f)==slots.size();
        for(const Field& field:fields)if(uint64_t(field.first)+field.count>head.pictures)ok=false;
    }
    fclose(f);
    if(ok){dat=CreateFileA("FF8_texbg.dat",GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_RANDOM_ACCESS,nullptr);ok=dat!=INVALID_HANDLE_VALUE;}
    if(!ok){log("backgrounds: the pack could not be read\n");fields.clear();pictures.clear();slots.clear();return;}
    if(map_names.empty()&&!open_game()){log("backgrounds: the game's field files could not be read (main.zzz)\n");return;}
    state=1;
    char line[160];snprintf(line,sizeof(line),"backgrounds: pack with %u fields, %u pages, %u tiles; the game has %u fields\n",head.fields,head.pictures,head.stored,(unsigned)map_names.size());log(line);
}
// ---- the field the game is in ----
// A stretch of the field's picture read as 8 bits or as 4: the pictures of the pack that are that stretch
// under one palette or another, and the tiles any of them has.
struct Group{int page,eight;std::vector<int> members;bool used[HP*HP];int tiles;};
struct Sharp{GLuint detail=0,base=0,texture=0;GLint source=0;unsigned stamp=0,seen=0;bool levels=false,built=false;};
struct Known{int field=-1;unsigned stamp=0;int group=-1,picture=-1;};
static bool active=false;       // the game is showing a field (not a battle, the world map or a menu over them)
static int field_now=-2;static const Field* field=nullptr;static std::vector<Group> groups;
// Keep the current picture and three recent rooms (1.67 MiB total).
// Never cache live palette colours, replacement textures or GPU handles.
struct MapImage {std::string name;std::vector<BYTE> bytes;};
static std::array<MapImage,4> recent;
static const auto& mim=recent.front().bytes;
static FILETIME archive_time{};
static bool select_mim(const std::string& name){
    if(name.empty())return false;
    FILETIME modified{};
    if(!GetFileTime(zzz,nullptr,nullptr,&modified)||CompareFileTime(&archive_time,&modified)){
        recent={};archive_time=modified;
    }
    auto it=std::find_if(recent.begin(),recent.end(),[&](const MapImage& page){return page.name==name;});
    if(it==recent.end()){
        it=recent.end()-1;
        it->name.clear();
        if(!read_mim(name,it->bytes))return false;
        it->name=name;
    }
    std::rotate(recent.begin(),it,it+1);
    return true;
}
static std::unordered_map<GLint,Known> known;static std::unordered_map<GLint,Sharp> sharps;
static std::unordered_map<GLint,unsigned> stamps;static unsigned frame_number=0,built_this_frame=0,passes=0,made=0;
static std::vector<GLint> wanted;
// The switch of the backgrounds, which is not the one of the 3D textures.
static bool on(){return display_settings.hd_backgrounds&&hd_pack_installed.load(std::memory_order_relaxed);}
static void touched(GLint id){if(state>0)++stamps[id];}
static void drop(){
    for(auto& s:sharps){if(s.second.texture){hd_stale(s.second.texture);real_delete_textures(1,&s.second.texture);}if(s.second.detail)real_delete_textures(1,&s.second.detail);if(s.second.base)real_delete_textures(1,&s.second.base);}
    sharps.clear();known.clear();wanted.clear();
}
// The pack is about to change on disk (a newer one was downloaded): let go of it, to be opened again.
static void release(){
    drop();field=nullptr;field_now=-2;groups.clear();recent={};fields.clear();pictures.clear();slots.clear();
    if(dat!=INVALID_HANDLE_VALUE){CloseHandle(dat);dat=INVALID_HANDLE_VALUE;}
    state=-1;
}
static GLuint program=0,smooth_program=0,difference=0;static bool program_tried=false;
static void canvas_lost();
static void context_lost(){
    canvas_lost();sharps.clear();known.clear();wanted.clear();stamps.clear();
    field=nullptr;field_now=-2;groups.clear();recent={};active=false;
    program=smooth_program=difference=0;program_tried=false;
}
static inline unsigned entry_of(const Group& g,int u,int v){
    const BYTE* row=mim.data()+12288+size_t(v)*1664+size_t(g.page)*128;
    if(g.eight)return row[u];
    const BYTE b=row[u>>1];return u&1?b>>4:b&15;
}
static void enter(int id){
    field_now=id;field=nullptr;groups.clear();drop();
    if(id<0||size_t(id)>=map_names.size())return;
    const std::string& name=map_names[id];
    size_t lo=0,hi=fields.size();
    while(lo<hi){const size_t mid=(lo+hi)/2;if(strncmp(fields[mid].name,name.c_str(),12)<0)lo=mid+1;else hi=mid;}
    if(lo>=fields.size()||strncmp(fields[lo].name,name.c_str(),12))return;
    const double began=hd_now();
    if(!select_mim(name)){char line[96];snprintf(line,sizeof(line),"backgrounds: the picture of %s could not be read\n",name.c_str());log(line);return;}
    field=&fields[lo];
    for(uint32_t p=field->first;p<field->first+field->count;++p){
        const Picture& picture=pictures[p];Group* group=nullptr;
        for(Group& g:groups)if(g.page==picture.page&&g.eight==picture.eight)group=&g;
        if(!group){groups.push_back(Group{picture.page,picture.eight,{},{},0});group=&groups.back();}
        group->members.push_back(int(p));
        for(int i=0;i<HP*HP;++i)if(slots[size_t(p)*256+i]!=0xFFFFFFFFu){
            // a tile past the end of the picture is not the field's
            if(picture.eight&&picture.page*128+(i%HP)*HT+HT>1664)continue;
            if(!group->used[i]){group->used[i]=true;++group->tiles;}
        }
    }
    char line[160];snprintf(line,sizeof(line),"backgrounds: field %d %s, %u pages of the pack in %u stretches, read in %.1f ms\n",id,name.c_str(),field->count,(unsigned)groups.size(),(hd_now()-began)*1000);log(line);
}
// Is the page that stretch of the field? Every palette entry must have one colour over the field's tiles.
// colours: what each entry has in the page (BGRA), seen: which entries the tiles use.
static bool matches(const Group& g,const BYTE* page,uint32_t* colours,bool* seen){
    memset(seen,0,256);int different=0;
    for(int i=0;i<HP*HP;++i){
        if(!g.used[i])continue;
        const int x0=(i%HP)*HT,y0=(i/HP)*HT;
        for(int y=y0;y<y0+HT;++y){
            const uint32_t* texel=(const uint32_t*)(page+(size_t(y)*256+x0)*4);
            for(int x=x0;x<x0+HT;++x,++texel){
                const unsigned e=entry_of(g,x,y);
                if(!seen[e]){seen[e]=true;colours[e]=*texel;++different;}
                else if(colours[e]!=*texel)return false;
            }
        }
    }
    // a drawing of a few entries could be anything
    int distinct=0;uint32_t first=0;bool any=false;
    for(int e=0;e<256&&distinct<2;++e)if(seen[e]){if(!any){any=true;first=colours[e];++distinct;}else if(colours[e]!=first)++distinct;}
    return different>=8&&distinct>=2;
}
static unsigned recognised=0;
static void identify(Known& k,const BYTE* page){
    uint32_t colours[256];bool seen[256];int found=-1;
    if(k.group>=0&&size_t(k.group)<groups.size()&&matches(groups[k.group],page,colours,seen))found=k.group;
    else for(size_t g=0;g<groups.size()&&found<0;++g)if(int(g)!=k.group&&matches(groups[g],page,colours,seen))found=int(g);
    if(found<0){k.group=k.picture=-1;return;}
    if(found==k.group&&k.picture>=0)return;                 // the same stretch as before: the palette it was taken for stays
    // Which of the stretch's palettes the page has: the nearest in colour.
    const Group& g=groups[found];long best=-1;int chosen=g.members[0];
    for(int p:g.members){
        const uint16_t* palette=(const uint16_t*)(mim.data()+size_t(8+pictures[p].palette)*512);long distance=0;
        for(int e=0;e<(g.eight?256:16);++e){
            if(!seen[e])continue;
            const BYTE* c=(const BYTE*)&colours[e];const unsigned v=palette[e];
            distance+=abs(int(c[2])-int((v&31)*255/31))+abs(int(c[1])-int((v>>5&31)*255/31))+abs(int(c[0])-int((v>>10&31)*255/31));
        }
        if(best<0||distance<best){best=distance;chosen=p;}
    }
    k.group=found;k.picture=chosen;
    if(recognised<400){++recognised;char line[160];snprintf(line,sizeof(line),"backgrounds: a page is stretch %d read as %d bits, taken for palette %d of %u (%d tiles)\n",g.page,g.eight?8:4,pictures[chosen].palette,(unsigned)g.members.size(),g.tiles);log(line);}
}
// The pack's tiles of a page (alpha 255 where there is one) and their colour at the page's own size (the mean of
// every 4x4). A tile the chosen palette's picture lacks comes from another palette's.
static bool tiles_of(const Known& k,std::vector<BYTE>& out,std::vector<BYTE>& small){
    const Group& g=groups[k.group];const int side=HT*HS;
    out.assign(size_t(HD)*HD*4,0);small.assign(256*256*4,0);
    // Pack order follows occupied tiles, including across unused squares.
    // Select the palette fallback first so only adjacent file offsets share a read.
    struct Tile {uint32_t data;int place;};
    Tile tiles[HP*HP];int count=0;
    for(int i=0;i<HP*HP;++i){
        uint32_t data=slots[size_t(k.picture)*256+i];
        for(size_t m=0;m<g.members.size()&&data==0xFFFFFFFFu;++m)data=slots[size_t(g.members[m])*256+i];
        if(data!=0xFFFFFFFFu)tiles[count++]={data,i};
    }
    // One page bounds the scratch space, even for a fully contiguous pack.
    static std::vector<BYTE> run(HP*HP*HTILE);
    int first=0,end=0;
    for(int t=0;t<count;++t){
        if(t==end){
            first=t;++end;
            while(end<count&&tiles[end].data==tiles[end-1].data+1)++end;
            LARGE_INTEGER where;where.QuadPart=LONGLONG(tiles[first].data)*LONGLONG(HTILE);
            const DWORD bytes=DWORD((end-first)*HTILE);DWORD got=0;
            if(!SetFilePointerEx(dat,where,nullptr,FILE_BEGIN)||!ReadFile(dat,run.data(),bytes,&got,nullptr)||got!=bytes)return false;
        }
        const int i=tiles[t].place;
        const BYTE* block=run.data()+(t-first)*HTILE;
        BYTE* corner=out.data()+(size_t(i/HP)*side*HD+size_t(i%HP)*side)*4;
        for(int by=0;by<HB;++by)for(int bx=0;bx<HB;++bx,block+=10){
            // Pack the four BGRA colours once. The blue and red sums fit
            // in separate 16-bit lanes (16 * 255 + 8), so no carry crosses.
            uint32_t colour[4]={255,255,255,255};
            for(int c=0;c<3;++c){
                const unsigned a=block[c],b=block[3+c];
                colour[0]=colour[0]*256+a;colour[1]=colour[1]*256+b;
                colour[2]=colour[2]*256+(2*a+b+1)/3;colour[3]=colour[3]*256+(a+2*b+1)/3;
            }
            unsigned rb=0x00080008u,green=0x00000800u;
            for(int y=0;y<4;++y){
                uint32_t row[4];unsigned bits=block[6+y];
                for(int x=0;x<4;++x,bits>>=2){
                    const uint32_t v=row[x]=colour[bits&3];
                    rb+=v&0x00ff00ffu;green+=v&0x0000ff00u;
                }
                memcpy(corner+(size_t(by*4+y)*HD+bx*4)*4,row,sizeof(row));
            }
            BYTE* m=small.data()+(size_t((i/HP)*HT+by)*256+(i%HP)*HT+bx)*4;
            const uint32_t mean=0xff000000u|((rb>>4)&0x00ff00ffu)|((green>>4)&0x0000ff00u);
            memcpy(m,&mean,4);
        }
    }
    return true;
}
static GLint live_at=-1,detail_at=-1,base_at=-1,smooth_live_at=-1,smooth_base_at=-1;
static bool prepare(){
    if(program_tried)return program!=0;
    program_tried=true;
    const auto create_shader=(PFNGLCREATESHADERPROC)wglGetProcAddress("glCreateShader");const auto set_source=(PFNGLSHADERSOURCEPROC)wglGetProcAddress("glShaderSource");
    const auto compile=(PFNGLCOMPILESHADERPROC)wglGetProcAddress("glCompileShader");const auto shader_iv=(PFNGLGETSHADERIVPROC)wglGetProcAddress("glGetShaderiv");
    const auto create_program=(PFNGLCREATEPROGRAMPROC)wglGetProcAddress("glCreateProgram");const auto attach=(PFNGLATTACHSHADERPROC)wglGetProcAddress("glAttachShader");
    const auto link=(PFNGLLINKPROGRAMPROC)wglGetProcAddress("glLinkProgram");const auto program_iv=(PFNGLGETPROGRAMIVPROC)wglGetProcAddress("glGetProgramiv");
    if(!create_shader||!set_source||!compile||!shader_iv||!create_program||!attach||!link||!program_iv){log("backgrounds: no shaders on this card\n");return false;}
    const char* vertex="#version 120\nvoid main(){gl_Position=gl_Vertex;gl_TexCoord[0]=gl_MultiTexCoord0;}\n";
    // First, at the page's own size: what the page differs from the tiles' own colour there, smoothed over a few
    // texels of the same tile (a tile's neighbours in the page are not its neighbours on the screen) and taken from
    // solid texels only. Smoothed, because a texel of the game's picture is not the mean of the sharp texels in
    // its place: adding the bare difference would stamp the old picture's staircase edges on the sharp one. What
    // is left is the colour the game gives the page now (a palette that moves, a scene lit another way).
    const char* first="#version 120\nuniform sampler2D live,base;\n"
        "void main(){vec2 p=floor(gl_TexCoord[0].xy*256.0);vec2 tile=floor(p/16.0)*16.0;vec3 sum=vec3(0.0);float weight=0.0;\n"
        "for(int y=-4;y<=4;++y)for(int x=-4;x<=4;++x){vec2 q=p+vec2(float(x),float(y));\n"
        "if(q.x<tile.x||q.y<tile.y||q.x>tile.x+15.0||q.y>tile.y+15.0)continue;vec2 c=(q+0.5)/256.0;\n"
        "vec4 l=texture2D(live,c),b=texture2D(base,c);float w=exp(-float(x*x+y*y)/8.0)*step(0.001,l.a)*step(0.5,b.a);\n"
        "sum+=(l.rgb-b.rgb)*w;weight+=w;}\n"
        "gl_FragColor=weight>0.0?vec4(sum/weight*0.5+0.5,1.0):vec4(0.5,0.5,0.5,0.0);}\n";
    // Then, at the sharp size. Where the pack has the tile: the tile plus that difference, stretched inside the
    // tile. Elsewhere the page itself, stretched the same way. Transparency is the page's own, with a smooth outline.
    const char* fragment="#version 120\nuniform sampler2D live,detail,base;\n"
        "void main(){vec2 uv=gl_TexCoord[0].xy;vec2 tile=floor(uv*16.0)*16.0;vec2 t=clamp(uv*256.0-0.5,tile,tile+15.0);\n"
        "vec2 b=floor(t),f=t-b,n=min(b+1.0,tile+15.0);\n"
        "vec2 c00=(b+0.5)/256.0,c10=(vec2(n.x,b.y)+0.5)/256.0,c01=(vec2(b.x,n.y)+0.5)/256.0,c11=(n+0.5)/256.0;\n"
        "vec4 p00=texture2D(live,c00),p10=texture2D(live,c10),p01=texture2D(live,c01),p11=texture2D(live,c11);\n"
        "float w00=(1.0-f.x)*(1.0-f.y),w10=f.x*(1.0-f.y),w01=(1.0-f.x)*f.y,w11=f.x*f.y;\n"
        "float alpha=p00.a*w00+p10.a*w10+p01.a*w01+p11.a*w11,most=max(max(p00.a,p10.a),max(p01.a,p11.a));\n"
        "float s00=w00*step(0.001,p00.a),s10=w10*step(0.001,p10.a),s01=w01*step(0.001,p01.a),s11=w11*step(0.001,p11.a),solid=s00+s10+s01+s11;\n"
        "vec4 sharp=texture2D(detail,uv);vec3 colour=vec3(0.0);\n"
        "if(sharp.a>0.5){vec4 d00=texture2D(base,c00),d10=texture2D(base,c10),d01=texture2D(base,c01),d11=texture2D(base,c11);\n"
        "float e00=w00*d00.a,e10=w10*d10.a,e01=w01*d01.a,e11=w11*d11.a,known=e00+e10+e01+e11;colour=sharp.rgb;\n"
        "if(known>0.0)colour+=((d00.rgb*e00+d10.rgb*e10+d01.rgb*e01+d11.rgb*e11)/known-0.5)*2.0;}\n"
        "else if(solid>0.0)colour=(p00.rgb*s00+p10.rgb*s10+p01.rgb*s01+p11.rgb*s11)/solid;\n"
        "gl_FragColor=vec4(clamp(colour,0.0,1.0),alpha*2.0>=most?most:0.0);}\n";
    const auto build=[&](const char* source)->GLuint{
        GLint ok=0,ok2=0,linked=0;
        const GLuint vs=create_shader(GL_VERTEX_SHADER),fs=create_shader(GL_FRAGMENT_SHADER);
        set_source(vs,1,&vertex,nullptr);compile(vs);set_source(fs,1,&source,nullptr);compile(fs);
        shader_iv(vs,GL_COMPILE_STATUS,&ok);shader_iv(fs,GL_COMPILE_STATUS,&ok2);
        const GLuint made_program=create_program();attach(made_program,vs);attach(made_program,fs);link(made_program);program_iv(made_program,GL_LINK_STATUS,&linked);
        return ok&&ok2&&linked?made_program:0;
    };
    const GLuint one=build(first),two=build(fragment);
    if(!one||!two){log("backgrounds: the shader of the sharp pages did not build\n");return false;}
    program=two;live_at=pGetUniformLocation(program,"live");detail_at=pGetUniformLocation(program,"detail");base_at=pGetUniformLocation(program,"base");
    smooth_program=one;smooth_live_at=pGetUniformLocation(one,"live");smooth_base_at=pGetUniformLocation(one,"base");
    return true;
}
// The game paints a field's background on a canvas of its own, 320 by 240, and stretches that over the screen:
// a sharp page drawn there loses what it has. So the canvas (the colour and depth textures of the framebuffer
// the tiles are drawn to) is made four times as large while sharp pages are in use, and every draw and clear
// that goes to it has its viewport and scissor box enlarged the same. The game samples the canvas by fractions
// of its size, so nothing else changes. A canvas goes back to its size when the sharp pages stop.
struct Canvas{GLint colour=0,depth=0,w=0,h=0,colour_format=0,depth_format=0;bool large=false,failed=false;};
static std::unordered_map<GLint,Canvas> canvases;static int canvases_large=0;static GLint canvas_seen=0;
static void canvas_size(const Canvas& c,int scale){
    GLint before=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&before);
    glBindTexture(GL_TEXTURE_2D,c.colour);forget_target_shapes();real_tex_image(GL_TEXTURE_2D,0,c.colour_format,c.w*scale,c.h*scale,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    if(c.depth){
        const bool stencil=c.depth_format==0x88F0||c.depth_format==0x84F9||c.depth_format==0x8CAD;
        glBindTexture(GL_TEXTURE_2D,c.depth);
        real_tex_image(GL_TEXTURE_2D,0,c.depth_format,c.w*scale,c.h*scale,0,stencil?0x84F9:GL_DEPTH_COMPONENT,stencil?0x84FA:GL_UNSIGNED_INT,nullptr);
    }
    glBindTexture(GL_TEXTURE_2D,before);
}
// A sharp page is being drawn to this framebuffer: is it a canvas to enlarge?
static void canvas_note(){
    GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    if(!fbo||canvases.count(fbo))return;
    Canvas c;GLint type=0,viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
    pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,0x8CD0,&type);
    if(type==GL_TEXTURE)pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&c.colour);
    c.failed=true;
    if(c.colour>0){
        GLint before=0,stencil_type=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&before);
        glBindTexture(GL_TEXTURE_2D,c.colour);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&c.w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&c.h);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&c.colour_format);
        pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,0x8D00,0x8CD0,&type);pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,0x8D20,0x8CD0,&stencil_type);
        bool plain=type==0;
        if(type==GL_TEXTURE){
            GLint dw=0,dh=0,stencil=0;
            pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,0x8D00,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&c.depth);
            if(stencil_type)pGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,0x8D20,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&stencil);
            glBindTexture(GL_TEXTURE_2D,c.depth);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&dw);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&dh);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&c.depth_format);
            plain=dw==c.w&&dh==c.h&&(!stencil_type||stencil==c.depth);
        }else if(stencil_type)plain=false;
        glBindTexture(GL_TEXTURE_2D,before);
        // only a small canvas the tiles fill whole, with textures this code can make again
        if(plain&&c.w>=256&&c.w<=640&&c.h>=192&&c.h<=480&&!viewport[0]&&!viewport[1]&&viewport[2]==c.w&&viewport[3]==c.h)c.failed=false;
    }
    canvases[fbo]=c;
    if(!c.failed)canvas_seen=fbo;
    static int lines=0;
    if(lines<12){++lines;char line[160];snprintf(line,sizeof(line),"backgrounds: tiles are drawn to a framebuffer of %d by %d%s\n",c.w,c.h,c.failed?", left as it is":", a canvas to enlarge");log(line);}
}
// At the frame's end: canvases take the size the next frame needs.
static void canvas_frame(bool sharp){
    if(canvases.empty())return;
    static const auto status=(GLenum(APIENTRY*)(GLenum))wglGetProcAddress("glCheckFramebufferStatus");
    GLint drawn=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawn);
    for(auto& item:canvases){
        Canvas& c=item.second;if(c.failed||c.large==sharp)continue;
        if(!glIsTexture(c.colour)||(c.depth&&!glIsTexture(c.depth))){c.failed=true;if(c.large){c.large=false;--canvases_large;}continue;}
        while(glGetError()!=GL_NO_ERROR){}
        canvas_size(c,sharp?HS:1);
        pBindFramebuffer(GL_DRAW_FRAMEBUFFER,item.first);
        const bool whole=glGetError()==GL_NO_ERROR&&status&&status(GL_DRAW_FRAMEBUFFER)==0x8CD5;
        if(sharp&&!whole){canvas_size(c,1);c.failed=true;log("backgrounds: the canvas could not be enlarged\n");continue;}
        c.large=sharp;canvases_large+=sharp?1:-1;
        log(sharp?"backgrounds: canvas enlarged\n":"backgrounds: canvas back to its size\n");
    }
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawn);
}
static void canvas_lost(){canvases.clear();canvases_large=0;}
static void canvas_forget(GLint id){
    for(auto it=canvases.begin();it!=canvases.end();){
        if(it->second.colour==id||it->second.depth==id){if(it->second.large)--canvases_large;it=canvases.erase(it);}else ++it;
    }
}
// Keeps the followed state (fixed_cache) right when the rectangles change behind it.
static void rects_changed(const GLint* viewport,const GLint* box);
// Around a draw or a clear: what goes to an enlarged canvas covers it at its new size.
struct CanvasScale{
    GLint viewport[4],box[4];bool on=false,scissor=false;
    CanvasScale(){
        if(!canvases_large)return;
        GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);if(!fbo)return;
        const auto at=canvases.find(fbo);if(at==canvases.end()||!at->second.large)return;
        const Canvas& c=at->second;
        glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[0]+viewport[2]>c.w||viewport[1]+viewport[3]>c.h)return;      // already set for the large canvas
        on=true;glViewport(viewport[0]*HS,viewport[1]*HS,viewport[2]*HS,viewport[3]*HS);
        scissor=glIsEnabled(GL_SCISSOR_TEST)!=GL_FALSE;
        if(scissor){glGetIntegerv(GL_SCISSOR_BOX,box);glScissor(box[0]*HS,box[1]*HS,box[2]*HS,box[3]*HS);}
        follow(HS);
    }
    ~CanvasScale(){
        if(!on)return;
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        if(scissor)glScissor(box[0],box[1],box[2],box[3]);
        follow(1);
    }
    void follow(int scale)const{
        GLint v[4],b[4];for(int i=0;i<4;++i){v[i]=viewport[i]*scale;b[i]=scissor?box[i]*scale:0;}
        rects_changed(v,scissor?b:nullptr);
    }
    CanvasScale(const CanvasScale&)=delete;CanvasScale& operator=(const CanvasScale&)=delete;
};
// A draw samples `bound`: its sharp page if it is one of the field's and the page is ready. Leaves it bound.
static GLuint page(GLint bound){
    if(state<=0||!field||!active||!on())return 0;
    const auto last=hd_last.find(bound);const auto before=known.find(bound);
    if(before==known.end()&&(last==hd_last.end()||!last->second))return 0;          // not a page the game uploaded whole
    const auto stamp_at=stamps.find(bound);const unsigned stamp=stamp_at==stamps.end()?0:stamp_at->second;
    Known& k=before!=known.end()?before->second:known[bound];
    if(k.field!=field_now||k.stamp!=stamp){
        if(k.field!=field_now)k.group=k.picture=-1;
        if(last!=hd_last.end()&&last->second)identify(k,last->second->data());       // written in part: what it was stays
        k.field=field_now;k.stamp=stamp;
    }
    if(k.group<0)return 0;
    Sharp& s=sharps[bound];s.seen=frame_number;
    if(!s.built||s.stamp!=stamp||s.source!=k.picture){
        bool listed=false;for(GLint id:wanted)if(id==bound)listed=true;
        if(!listed)wanted.push_back(bound);
    }
    if(!s.built)return 0;
    canvas_note();
    glBindTexture(GL_TEXTURE_2D,s.texture);return s.texture;
}
// At the frame's end: the sharp pages the frame asked for are made or brought up to date.
static void frame(int displayed_field){
    if(state<0)open();
    if(state<=0){canvas_frame(false);return;}
    ++frame_number;built_this_frame=0;
    active=displayed_field>=0;
    if(active&&displayed_field!=field_now)enter(displayed_field);
    canvas_frame(on()&&field&&active);
    if(!on()||!field){wanted.clear();return;}
    // sharp pages nothing has drawn for a while: the game deleted their page
    if(!(frame_number%300))for(auto it=sharps.begin();it!=sharps.end();){
        if(frame_number-it->second.seen>600){
            if(it->second.texture){hd_stale(it->second.texture);real_delete_textures(1,&it->second.texture);}
            if(it->second.detail)real_delete_textures(1,&it->second.detail);if(it->second.base)real_delete_textures(1,&it->second.base);
            known.erase(it->first);stamps.erase(it->first);it=sharps.erase(it);
        }else ++it;
    }
    if(wanted.empty())return;
    GLint pbo=0,pack=0;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
    if(pbo||pack||!prepare()){wanted.clear();return;}
    GLint before=0,drawn=0,active=0,row=0,align=4,skip_rows=0,skip_pixels=0,first=0,second=0,third=0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&before);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawn);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skip_rows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skip_pixels);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    pActiveTexture(GL_TEXTURE2);glGetIntegerv(GL_TEXTURE_BINDING_2D,&third);pActiveTexture(GL_TEXTURE1);glGetIntegerv(GL_TEXTURE_BINDING_2D,&second);pActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&first);
    static GLuint fbo=0;if(!fbo)pGenFramebuffers(1,&fbo);
    static const auto levels=(void(APIENTRY*)(GLenum))wglGetProcAddress("glGenerateMipmap");
    static const auto uniform_i=(PFNGLUNIFORM1IPROC)wglGetProcAddress("glUniform1i");
    pBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
    if(!difference){
        // the smoothed difference, at the page's size: in half floats where the card draws to them
        static const auto status=(GLenum(APIENTRY*)(GLenum))wglGetProcAddress("glCheckFramebufferStatus");
        glGenTextures(1,&difference);glBindTexture(GL_TEXTURE_2D,difference);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        real_tex_image(GL_TEXTURE_2D,0,0x881A,256,256,0,GL_RGBA,GL_FLOAT,nullptr);
        pFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,difference,0);
        if(glGetError()!=GL_NO_ERROR||!status||status(GL_DRAW_FRAMEBUFFER)!=0x8CD5)
            real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        while(glGetError()!=GL_NO_ERROR){}
    }
    if(uniform_i){pUseProgram(smooth_program);uniform_i(smooth_live_at,0);uniform_i(smooth_base_at,2);pUseProgram(program);uniform_i(live_at,0);uniform_i(detail_at,1);uniform_i(base_at,2);}
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_CULL_FACE);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_FALSE);
    static std::vector<BYTE> detail,small;
    std::vector<GLint> later;
    for(GLint id:wanted){
        const auto at=known.find(id);if(at==known.end()||at->second.group<0||at->second.field!=field_now||!glIsTexture(id)||!uniform_i)continue;
        const Known& k=at->second;Sharp& s=sharps[id];
        if(!s.detail||s.source!=k.picture){
            // a few a frame: reading and working out a page's tiles takes a few milliseconds
            if(built_this_frame>=3){later.push_back(id);continue;}
            ++built_this_frame;
            if(!tiles_of(k,detail,small))continue;
            const bool fresh=!s.detail;
            if(fresh){glGenTextures(1,&s.detail);glGenTextures(1,&s.base);}
            for(int which=0;which<2;++which){
                glBindTexture(GL_TEXTURE_2D,which?s.base:s.detail);
                if(fresh){
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                }
                if(which)real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,256,256,0,0x80E1,GL_UNSIGNED_BYTE,small.data());
                else real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,HD,HD,0,0x80E1,GL_UNSIGNED_BYTE,detail.data());
            }
            s.source=k.picture;
        }
        if(!s.texture){
            GLint magnify=GL_LINEAR,wrap_s=0x812F,wrap_t=0x812F;
            glBindTexture(GL_TEXTURE_2D,id);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&magnify);
            if(!made)log(magnify==GL_LINEAR?"backgrounds: the game stretches its pages smoothly\n":"backgrounds: the game stretches its pages texel by texel\n");glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&wrap_s);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&wrap_t);
            glGenTextures(1,&s.texture);glBindTexture(GL_TEXTURE_2D,s.texture);
            real_tex_image(GL_TEXTURE_2D,0,GL_RGBA8,HD,HD,0,0x80E1,GL_UNSIGNED_BYTE,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,magnify);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap_s);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap_t);
            s.levels=false;
            if(levels&&magnify==GL_LINEAR){levels(GL_TEXTURE_2D);GLint half=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,1,GL_TEXTURE_WIDTH,&half);s.levels=half==HD/2;}
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,s.levels?GL_LINEAR_MIPMAP_LINEAR:magnify);
            ++made;
        }
        pActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,s.base);pActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,s.detail);pActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,id);
        pFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,difference,0);
        pUseProgram(smooth_program);glViewport(0,0,256,256);
        glBegin(GL_QUADS);glTexCoord2f(0,0);glVertex2f(-1,-1);glTexCoord2f(1,0);glVertex2f(1,-1);glTexCoord2f(1,1);glVertex2f(1,1);glTexCoord2f(0,1);glVertex2f(-1,1);glEnd();
        pFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.texture,0);
        pActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,difference);pActiveTexture(GL_TEXTURE0);
        pUseProgram(program);glViewport(0,0,HD,HD);
        glBegin(GL_QUADS);glTexCoord2f(0,0);glVertex2f(-1,-1);glTexCoord2f(1,0);glVertex2f(1,-1);glTexCoord2f(1,1);glVertex2f(1,1);glTexCoord2f(0,1);glVertex2f(-1,1);glEnd();
        hd_stale(s.texture);
        if(s.levels){glBindTexture(GL_TEXTURE_2D,s.texture);levels(GL_TEXTURE_2D);}
        s.stamp=k.stamp;s.built=true;++passes;
    }
    wanted.swap(later);
    pFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
    pActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,third);pActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,second);pActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,first);
    glPopAttrib();
    pActiveTexture(active);pUseProgram(before);pBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawn);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,row);glPixelStorei(GL_UNPACK_ALIGNMENT,align);glPixelStorei(GL_UNPACK_SKIP_ROWS,skip_rows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skip_pixels);
    if(!(frame_number%1800)){char line[160];snprintf(line,sizeof(line),"backgrounds: %u sharp pages made, %u kept, brought up to date %u times\n",made,(unsigned)sharps.size(),passes);log(line);}
}
}
