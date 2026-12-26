#include <cassert>
#include <cstdio>
#include "../src/texture_feed.h"

// The list of the optional texture pack and the record of an unfinished download.
int main(){
    using namespace texture_feed;
    const std::string head="FF8-Reborn-textures-2\n3\n1048576\n";
    const std::string files="FF8_texhd.idx 10\nFF8_texhd.dat 1048577\nFF8_texhd_parts.idx 1048576\nFF8_texhd_parts.dat 5\nFF8_texbg.idx 7\nFF8_texbg.dat 9\n";
    std::string hashes;
    for(char c:{'a','b','c','d','e','1','2'})hashes+=std::string(64,c)+"\n";
    Pack pack;
    assert(parse(head+files+hashes,pack));
    assert(pack.number==3&&pack.piece==1048576&&pack.total==10+1048577+1048576+5+7+9&&pack.count()==7);
    assert(pack.tag()=="textures-3");
    auto where=pack.place(0);assert(where.file==0&&where.index==0&&where.offset==0&&where.size==10);
    where=pack.place(1);assert(where.file==1&&where.index==0&&where.offset==0&&where.size==1048576);
    where=pack.place(2);assert(where.file==1&&where.index==1&&where.offset==1048576&&where.size==1);
    where=pack.place(3);assert(where.file==2&&where.index==0&&where.size==1048576);
    where=pack.place(4);assert(where.file==3&&where.index==0&&where.size==5);
    assert(pack.asset(0)=="FF8_texhd.idx.000"&&pack.asset(2)=="FF8_texhd.dat.001"&&pack.asset(4)=="FF8_texhd_parts.dat.000");
    assert(pack.complete(0,0)==0&&pack.complete(0,1)==10&&pack.complete(1,1)==0&&pack.complete(1,2)==1048576);
    assert(pack.complete(1,3)==1048577&&pack.complete(2,3)==0&&pack.complete(3,4)==0&&pack.complete(3,5)==5);
    assert(pack.hashes[4]==std::string(64,'e'));
    where=pack.place(5);assert(where.file==4&&where.index==0&&where.size==7);
    where=pack.place(6);assert(where.file==5&&where.index==0&&where.size==9);
    assert(pack.asset(5)=="FF8_texbg.idx.000"&&pack.asset(6)=="FF8_texbg.dat.000"&&pack.complete(5,6)==0&&pack.complete(5,7)==9);

    // Lines may end the way Windows writes them.
    std::string windows=head+files+hashes;
    for(size_t at=0;(at=windows.find('\n',at))!=windows.npos;at+=2)windows.insert(at,"\r");
    assert(parse(windows,pack));

    Pack untouched;untouched.number=77;
    const auto refused=[&](const std::string& text){return !parse(text,untouched)&&untouched.number==77;};
    assert(refused(""));
    assert(refused("FF8-Reborn-textures-1\n3\n1048576\n"+files+hashes));   // the list of four files is another list
    assert(refused("FF8-Reborn-textures-2\n0\n1048576\n"+files+hashes));
    assert(refused("FF8-Reborn-textures-2\n03\n1048576\n"+files+hashes));
    assert(refused("FF8-Reborn-textures-2\n3\n1048575\n"+files+hashes));
    assert(refused("FF8-Reborn-textures-2\n3\n134217728\n"+files+hashes));
    assert(refused(head+files+hashes.substr(65)));
    assert(refused(head+files+hashes+std::string(64,'f')+"\n"));
    assert(refused(head+files+hashes+"\n"));
    assert(refused(head+files+hashes.substr(0,hashes.size()-1)));
    assert(refused(head+files+std::string(64,'A')+"\n"+hashes.substr(65)));
    assert(refused(head+"FF8_texhd.dat 1048577\nFF8_texhd.idx 10\nFF8_texhd_parts.idx 1048576\nFF8_texhd_parts.dat 5\nFF8_texbg.idx 7\nFF8_texbg.dat 9\n"+hashes));
    assert(refused(head+"..\\libvgmstream.dll 10\nFF8_texhd.dat 1048577\nFF8_texhd_parts.idx 1048576\nFF8_texhd_parts.dat 5\nFF8_texbg.idx 7\nFF8_texbg.dat 9\n"+hashes));
    assert(refused(head+"FF8_texhd.idx 0\nFF8_texhd.dat 1048577\nFF8_texhd_parts.idx 1048576\nFF8_texhd_parts.dat 5\nFF8_texbg.idx 7\nFF8_texbg.dat 9\n"+hashes.substr(65)));
    assert(refused(head+"FF8_texhd.idx 10 \nFF8_texhd.dat 1048577\nFF8_texhd_parts.idx 1048576\nFF8_texhd_parts.dat 5\nFF8_texbg.idx 7\nFF8_texbg.dat 9\n"+hashes));
    assert(refused(head+"FF8_texhd.idx 9999999999999\nFF8_texhd.dat 1048577\nFF8_texhd_parts.idx 1048576\nFF8_texhd_parts.dat 5\nFF8_texbg.idx 7\nFF8_texbg.dat 9\n"+hashes));

    const std::string identity(64,'9');
    Progress progress{identity,7,2,pack.total,10+1048576,true};
    Progress read;
    assert(decode(progress.encode(),read));
    assert(read.list==identity&&read.pieces==7&&read.done==2&&read.total==pack.total&&read.received==10+1048576&&read.paused);
    assert(belongs(read,pack,identity));
    assert(!belongs(read,pack,std::string(64,'8')));
    read.received+=1;assert(!belongs(read,pack,identity));
    progress.paused=false;progress.done=0;progress.received=0;
    assert(decode(progress.encode(),read)&&!read.paused&&read.done==0&&belongs(read,pack,identity));
    // A record never claims a finished download, and a damaged one is not believed.
    progress.done=7;assert(!decode(progress.encode(),read));
    progress.done=2;progress.received=progress.total;assert(!decode(progress.encode(),read));
    progress.received=10;
    assert(!decode(progress.encode()+"x",read));
    assert(!decode(progress.encode().substr(1),read));
    assert(!decode("",read));
    puts("Texture list: sizes, pieces, places, refusals and the download record OK");
}
