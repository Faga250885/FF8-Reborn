#pragma once
// Included in engine_rate. The height of the world map's ground, read from the pieces the engine has
// loaded around the walker. The map is 128 by 96 blocks of 2048 units. Four by four of them make a
// segment, kept whole in a slot of 0x9000 bytes; a list names the segments that are in memory.
// A block is a count of triangles and one of corners, the triangles (16 bytes, the first three are
// corner numbers) and the corners (x, height, z: 8 bytes). Up is negative, as in the whole map.
namespace world_terrain {
static constexpr uint32_t segments=0x2040340,slots=0xc75d04;
static constexpr int block_size=2048;
struct Corner {int16_t x,h,z,extra;};
struct Block {
    int index=-1;bool loaded=false;int triangles=0,corners=0;
    BYTE triangle[256][16];Corner corner[256];
};
static Block blocks[12];static unsigned used=0;
// The pieces in memory change as the walker moves: they are looked up again on every tick.
static void begin(){used=0;}
static int wrap(int value,int size){value%=size;return value<0?value+size:value;}
// x and y are the walker's coordinates (203EE80 and 203EE84).
static int block_index(int x,int y){
    return wrap(x+0x60000,0x40000)/block_size+128*(wrap(y+0x48000,0x30000)/block_size);
}
static const Block* block(int index){
    for(unsigned i=0;i<used;++i)if(blocks[i].index==index)return blocks[i].loaded?&blocks[i]:nullptr;
    if(used==std::size(blocks))return nullptr;
    Block& b=blocks[used++];b.index=index;b.loaded=false;
    const int column=index%128,line=index/128,segment=line/4*32+column/4,part=column%4+4*(line%4);
    uint32_t node=0,base=0,offset=0;
    if(!native_pose::fetch(segments,&node,4)||!native_pose::fetch(slots,&base,4)||!base)return nullptr;
    for(int n=0;n<64&&node;++n){
        int16_t id=0;uint32_t next=0;BYTE slot=0;
        if(!native_pose::fetch(node,&next,4)||!native_pose::fetch(node+4,&id,2)||!native_pose::fetch(node+10,&slot,1))return nullptr;
        if(id!=segment){node=next;continue;}
        const uint32_t at=base+slot*0x9000u;BYTE count[2]{};
        if(!native_pose::fetch(at+4+4*part,&offset,4)||offset<0x44||offset>=0x9000-4||!native_pose::fetch(at+offset,count,2))return nullptr;
        b.triangles=count[0];b.corners=count[1];
        const uint32_t size=4+16u*b.triangles+8u*b.corners;
        if(!b.triangles||!b.corners||offset+size>0x9000||!native_pose::fetch(at+offset+4,b.triangle,16u*b.triangles)||
           !native_pose::fetch(at+offset+4+16*b.triangles,b.corner,8u*b.corners))return nullptr;
        b.loaded=true;return &b;
    }
    return nullptr;
}
// The highest ground at a place; false where its piece of the map is not in memory.
static bool height(double x,double y,double& result){
    const int column=int(std::floor(x)),line=int(std::floor(y));
    const Block* b=block(block_index(column,line));
    if(!b)return false;
    // Inside a block x goes from 0 to 2048 and z, which grows the other way than y, from 0 to -2048.
    const double u=wrap(column,block_size)+(x-column),v=-(wrap(line,block_size)+(y-line));
    bool found=false;
    for(int i=0;i<b->triangles;++i){
        const BYTE* t=b->triangle[i];
        if(t[0]>=b->corners||t[1]>=b->corners||t[2]>=b->corners)continue;
        const Corner &p=b->corner[t[0]],&q=b->corner[t[1]],&r=b->corner[t[2]];
        if(u<std::min({p.x,q.x,r.x})-1||u>std::max({p.x,q.x,r.x})+1||v<std::min({p.z,q.z,r.z})-1||v>std::max({p.z,q.z,r.z})+1)continue;
        const double area=double(q.x-p.x)*(r.z-p.z)-double(r.x-p.x)*(q.z-p.z);
        if(std::abs(area)<1)continue; // a wall seen from above
        const double a=((q.x-u)*(r.z-v)-(r.x-u)*(q.z-v))/area,c=((p.x-u)*(q.z-v)-(q.x-u)*(p.z-v))/area,d=1-a-c;
        if(a<-1e-3||c<-1e-3||d<-1e-3)continue;
        const double h=a*p.h+d*q.h+c*r.h;
        if(!found||h<result)result=h;
        found=true;
    }
    return found;
}
}
