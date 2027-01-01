// ---- the engine's draw list: an ordering table whose entries point at pool
// nodes; each node names a primitive and continues through the primitive's
// tag (low 24 bits) and its own byte at +0x16 (high 8 bits) ----
static unsigned unlink(uint32_t list,const std::vector<std::pair<uint32_t,uint32_t>>& ranges){
    uint32_t at=list,previous=0;bool previous_node=false;unsigned removed=0;
    for(unsigned n=0;n<0x20000&&at;++n){
        if(at>=pool_base&&at<pool_base+pool_size){
            const uint32_t prim=rd32(at);uint32_t tag=0;BYTE high=0;
            if(!prim||!native_pose::fetch(prim,&tag,4)||!native_pose::fetch(at+0x16,&high,1))break;
            const bool last=(tag&0xffffff)==0xffffff;
            const uint32_t next=(uint32_t(high)<<24)|(tag&0xffffff);
            bool drop=false;for(const auto& r:ranges)drop|=prim>=r.first&&prim<r.second;
            if(drop&&previous){
                if(previous_node){
                    const uint32_t owner=rd32(previous);
                    wr32(owner,(rd32(owner)&0xff000000u)|(tag&0xffffff));store(previous+0x16,&high,1);
                } else wr32(previous,next);
                ++removed;
            } else {previous=at;previous_node=true;}
            if(last)break;
            at=next;
        } else {
            uint32_t next=0;if(!native_pose::fetch(at,&next,4))break;
            previous=at;previous_node=false;
            if((next&0xffffff)==0xffffff)break;
            at=next;
        }
    }
    return removed;
}
// The engine has room for this many nodes in a frame. One more and it leaves the whole frame
// undrawn: the screen goes black while the battle runs on.
static constexpr uint32_t node_size=0x18,pool_nodes=pool_size/node_size;
static uint32_t nodes_used(){const uint32_t at=rd32(pool_at);return at>=pool_base?(at-pool_base)/node_size:0;}
// Moves the nodes still in the list to the start of the pool, in the list's own order, over those
// that were taken out of it. Returns where the free part begins, or 0 with nothing changed.
static uint32_t compact(uint32_t list){
    struct Node {BYTE bytes[node_size];uint32_t prim;};
    static std::vector<Node> nodes;nodes.clear();
    // The word of the ordering table that leads to each run of nodes, and the run's first node.
    static std::vector<std::pair<uint32_t,uint32_t>> words;words.clear();
    uint32_t at=list,word=0;bool after_node=false,ended=false;
    for(unsigned n=0;n<0x20000&&at;++n){
        if(at>=pool_base&&at<pool_base+pool_size){
            if((at-pool_base)%node_size||nodes.size()>=pool_nodes)return 0;
            Node node;uint32_t tag=0;
            if(!native_pose::fetch(at,node.bytes,node_size))return 0;
            memcpy(&node.prim,node.bytes,4);
            if(!node.prim||!native_pose::fetch(node.prim,&tag,4))return 0;
            if(!after_node){if(!word)return 0;words.push_back({word,uint32_t(nodes.size())});}
            const uint32_t next=(uint32_t(node.bytes[0x16])<<24)|(tag&0xffffff);
            nodes.push_back(node);after_node=true;
            if((tag&0xffffff)==0xffffff){ended=true;break;}
            at=next;
        } else {
            uint32_t next=0;if(!native_pose::fetch(at,&next,4))return 0;
            word=at;after_node=false;
            if((next&0xffffff)==0xffffff){ended=true;break;}
            at=next;
        }
    }
    if(!ended)return 0;
    const auto place=[](size_t i){return uint32_t(pool_base)+uint32_t(i)*node_size;};
    for(const auto& w:words)wr32(w.first,place(w.second));
    // A node that led to another node now leads to the one after it; one that led to the ordering table still does.
    size_t run=1;
    for(size_t i=0;i+1<nodes.size();++i){
        if(run<words.size()&&words[run].second==i+1){++run;continue;}
        const uint32_t next=place(i+1);Node& node=nodes[i];
        wr32(node.prim,(rd32(node.prim)&0xff000000u)|(next&0xffffff));node.bytes[0x16]=BYTE(next>>24);
    }
    for(size_t i=0;i<nodes.size();++i)store(place(i),nodes[i].bytes,node_size);
    return place(nodes.size());
}
// A frame that still fills the pool is drawn with the pieces that had room.
static void keep_drawable(){
    if(nodes_used()<pool_nodes)return;
    wr32(pool_at,pool_base+(pool_nodes-1)*node_size);
    static bool told=false;if(!told){told=true;log("engine battle: more pieces than the engine has room for, drawn without the last ones\n");}
}
