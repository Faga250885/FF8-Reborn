#pragma once
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

// The optional pack of sharper textures is six files next to the game: four for the 3D (the first pack) and
// two for the pre-rendered backgrounds of the fields. A release publishes
// them cut into pieces of one size, named <file>.<three digits>. The list on the main branch
// gives each file's size and the SHA-256 of every piece, file after file. Its release tag
// follows from the pack's number, so the list cannot point anywhere else.
namespace texture_feed {
constexpr const char* names[]={"FF8_texhd.idx","FF8_texhd.dat","FF8_texhd_parts.idx","FF8_texhd_parts.dat","FF8_texbg.idx","FF8_texbg.dat"};
constexpr unsigned file_count=6;
// The files a pack had before the backgrounds: a game folder that holds them has a pack, perhaps an older one.
constexpr unsigned base_count=4;
// The list of six files has its own name and its own first line: a mod that knows four files goes on reading
// the list it understands (updates/textures.txt), which stays at the last pack of four.
constexpr const char* list_title="FF8-Reborn-textures-2";
constexpr uint64_t min_piece=1u<<20,max_piece=64u<<20,max_file=8ull<<30;
constexpr unsigned max_pieces=999;

struct Pack {
    unsigned number=0;
    uint64_t piece=0,total=0;
    uint64_t sizes[file_count]{};
    std::vector<std::string> hashes;
    unsigned pieces(unsigned file)const{return unsigned((sizes[file]+piece-1)/piece);}
    unsigned count()const{unsigned n=0;for(unsigned i=0;i<file_count;++i)n+=pieces(i);return n;}
    // The file a piece belongs to, where it starts there and how long it is.
    struct Place {unsigned file,index;uint64_t offset,size;};
    Place place(unsigned piece_number)const{
        unsigned file=0;
        while(file+1<file_count&&piece_number>=pieces(file))piece_number-=pieces(file++);
        const uint64_t offset=uint64_t(piece_number)*piece;
        return {file,piece_number,offset,sizes[file]-offset<piece?sizes[file]-offset:piece};
    }
    // How much of a file the first pieces of the pack complete.
    uint64_t complete(unsigned file,unsigned done)const{
        for(unsigned i=0;i<file;++i){if(done<=pieces(i))return 0;done-=pieces(i);}
        return done>=pieces(file)?sizes[file]:uint64_t(done)*piece;
    }
    std::string tag()const{return "textures-"+std::to_string(number);}
    std::string asset(unsigned piece_number)const{
        const auto where=place(piece_number);
        char digits[8];snprintf(digits,sizeof(digits),".%03u",where.index);
        return std::string(names[where.file])+digits;
    }
};

template<class Number> inline bool number(std::string_view value,Number& out){
    if(value.empty()||(value.size()>1&&value.front()=='0'))return false;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),out);
    return parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size();
}
inline bool line(std::string_view& text,std::string_view& out){
    const size_t end=text.find('\n');
    if(end==text.npos)return false;
    out=text.substr(0,end);
    if(!out.empty()&&out.back()=='\r')out.remove_suffix(1);
    text.remove_prefix(end+1);
    return true;
}
inline bool hash(std::string_view value){
    return value.size()==64&&value.find_first_not_of("0123456789abcdef")==value.npos;
}

inline bool parse(std::string_view text,Pack& pack){
    if(text.empty()||text.size()>128*1024)return false;
    Pack read;std::string_view item;
    if(!line(text,item)||item!=list_title||!line(text,item)||!number(item,read.number)||!read.number||
       !line(text,item)||!number(item,read.piece)||read.piece<min_piece||read.piece>max_piece)return false;
    for(unsigned i=0;i<file_count;++i){
        const std::string_view name=names[i];
        if(!line(text,item)||item.size()<name.size()+2||item.substr(0,name.size())!=name||item[name.size()]!=' '||
           !number(item.substr(name.size()+1),read.sizes[i])||!read.sizes[i]||read.sizes[i]>max_file)return false;
        read.total+=read.sizes[i];
    }
    const unsigned count=read.count();
    if(count>max_pieces)return false;
    read.hashes.reserve(count);
    for(unsigned i=0;i<count;++i){
        if(!line(text,item)||!hash(item))return false;
        read.hashes.emplace_back(item);
    }
    if(!text.empty())return false;
    pack=std::move(read);
    return true;
}

// What a download has completed, kept next to the game between sessions. It belongs to one
// list: a different list starts over.
struct Progress {
    std::string list;            // SHA-256 of the list the pieces came from
    unsigned pieces=0,done=0;
    uint64_t total=0,received=0;
    bool paused=false;
    std::string encode()const{
        return "FF8-Reborn-texture-download-1\n"+list+"\n"+std::to_string(pieces)+"\n"+std::to_string(done)+"\n"+
            std::to_string(total)+"\n"+std::to_string(received)+"\n"+(paused?"paused\n":"active\n");
    }
};
inline bool decode(std::string_view text,Progress& progress){
    if(text.size()>256)return false;
    Progress read;std::string_view item;
    if(!line(text,item)||item!="FF8-Reborn-texture-download-1"||!line(text,item)||!hash(item))return false;
    read.list=std::string(item);
    if(!line(text,item)||!number(item,read.pieces)||!read.pieces||read.pieces>max_pieces||
       !line(text,item)||!number(item,read.done)||read.done>=read.pieces||
       !line(text,item)||!number(item,read.total)||!read.total||read.total>file_count*max_file||
       !line(text,item)||!number(item,read.received)||read.received>=read.total||
       !line(text,item)||(item!="paused"&&item!="active")||!text.empty())return false;
    read.paused=item=="paused";
    progress=std::move(read);
    return true;
}
inline bool belongs(const Progress& progress,const Pack& pack,const std::string& list){
    if(progress.list!=list||progress.pieces!=pack.count()||progress.total!=pack.total)return false;
    uint64_t bytes=0;
    for(unsigned i=0;i<file_count;++i)bytes+=pack.complete(i,progress.done);
    return bytes==progress.received;
}
}
