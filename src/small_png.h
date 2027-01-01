// Just enough PNG for the pictures inside the game's own files: 8 bits a channel, RGB or RGBA, not interlaced.
namespace small_png {
struct Bits {
    const BYTE* p;size_t n,at=0;uint32_t hold=0;unsigned have=0;bool bad=false;
    unsigned take(unsigned count){
        while(have<count){if(at>=n){bad=true;return 0;}hold|=uint32_t(p[at++])<<have;have+=8;}
        const unsigned v=hold&((1u<<count)-1);hold>>=count;have-=count;return v;
    }
};
struct Codes {
    uint16_t count[16]{},symbol[288]{};
    void make(const BYTE* length,unsigned n){
        memset(count,0,sizeof(count));for(unsigned i=0;i<n;++i)++count[length[i]];
        count[0]=0;uint16_t first[16]{};for(int i=1;i<15;++i)first[i+1]=uint16_t(first[i]+count[i]);
        for(unsigned i=0;i<n;++i)if(length[i])symbol[first[length[i]]++]=uint16_t(i);
    }
    int read(Bits& in)const{
        int code=0,first=0,index=0;
        for(int i=1;i<16;++i){code|=int(in.take(1));if(in.bad)return -1;const int c=count[i];if(code-c<first)return symbol[index+code-first];index+=c;first=(first+c)<<1;code<<=1;}
        return -1;
    }
};
static bool inflate(const BYTE* p,size_t n,std::vector<BYTE>& out,size_t limit){
    static const uint16_t base[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258},far_base[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const BYTE extra[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0},far_extra[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const BYTE order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    if(n<6)return false;
    Bits in{p+2,n-2};out.clear();out.reserve(limit);
    for(;;){
        const unsigned last=in.take(1),kind=in.take(2);
        if(in.bad||kind==3)return false;
        if(!kind){
            in.hold=0;in.have=0;if(in.at+4>in.n)return false;
            const size_t size=in.p[in.at]|in.p[in.at+1]<<8;in.at+=4;
            if(in.at+size>in.n||out.size()+size>limit)return false;
            out.insert(out.end(),in.p+in.at,in.p+in.at+size);in.at+=size;
        }else{
            BYTE length[320]{};Codes text,distance;unsigned a=288,b=30;
            if(kind==1){for(int i=0;i<288;++i)length[i]=i<144?8:i<256?9:i<280?7:8;for(int i=0;i<30;++i)length[288+i]=5;}
            else{
                a=in.take(5)+257;b=in.take(5)+1;const unsigned c=in.take(4)+4;if(in.bad||a>286||b>30)return false;
                BYTE small[19]{};for(unsigned i=0;i<c;++i)small[order[i]]=BYTE(in.take(3));
                Codes codes;codes.make(small,19);
                for(unsigned i=0;i<a+b;){
                    const int s=codes.read(in);if(s<0)return false;
                    if(s<16){length[i++]=BYTE(s);continue;}
                    if(s==16&&!i)return false;
                    const BYTE v=s==16?length[i-1]:0;unsigned times=s==16?3+in.take(2):s==17?3+in.take(3):11+in.take(7);
                    if(in.bad||i+times>a+b)return false;while(times--)length[i++]=v;
                }
            }
            text.make(length,a);distance.make(length+a,b);
            for(;;){
                const int s=text.read(in);if(s<0||in.bad)return false;
                if(s<256){if(out.size()>=limit)return false;out.push_back(BYTE(s));continue;}
                if(s==256)break;
                if(s>285)return false;
                const size_t size=base[s-257]+in.take(extra[s-257]);const int d=distance.read(in);if(d<0||d>29)return false;
                const size_t back=far_base[d]+in.take(far_extra[d]);if(in.bad||back>out.size()||out.size()+size>limit)return false;
                for(size_t i=0,from=out.size()-back;i<size;++i)out.push_back(out[from+i]);
            }
        }
        if(last)return true;
    }
}
struct Picture {int w=0,h=0;std::vector<BYTE> rgba;};
static bool read(const std::vector<BYTE>& file,Picture& to){
    if(file.size()<57||memcmp(file.data(),"\x89PNG\r\n\x1a\n",8))return false;
    const auto big=[&](size_t i){return uint32_t(file[i])<<24|file[i+1]<<16|file[i+2]<<8|file[i+3];};
    std::vector<BYTE> packed,flat;int channels=0;
    for(size_t at=8;at+12<=file.size();){
        const size_t n=big(at);if(n>file.size()-at-12)return false;
        if(!memcmp(&file[at+4],"IHDR",4)&&n==13){
            to.w=int(big(at+8));to.h=int(big(at+12));const int kind=file[at+17];
            if(to.w<1||to.h<1||to.w>4096||to.h>4096||file[at+16]!=8||(kind!=2&&kind!=6)||file[at+20])return false;
            channels=kind==2?3:4;
        }else if(!memcmp(&file[at+4],"IDAT",4))packed.insert(packed.end(),file.begin()+at+8,file.begin()+at+8+n);
        at+=n+12;
    }
    if(!channels)return false;
    const size_t line=size_t(to.w)*channels;
    if(!inflate(packed.data(),packed.size(),flat,(line+1)*to.h)||flat.size()!=(line+1)*to.h)return false;
    to.rgba.assign(size_t(to.w)*to.h*4,255);
    for(int y=0;y<to.h;++y){
        BYTE* row=&flat[(line+1)*y];const int kind=*row++;const BYTE* up=y?row-line-1:nullptr;
        if(kind>4)return false;
        for(size_t i=0;i<line;++i){
            const int a=i>=size_t(channels)?row[i-channels]:0,b=up?up[i]:0,c=up&&i>=size_t(channels)?up[i-channels]:0;int guess=0;
            if(kind==1)guess=a;else if(kind==2)guess=b;else if(kind==3)guess=(a+b)/2;
            else if(kind==4){const int p=a+b-c,pa=std::abs(p-a),pb=std::abs(p-b),pc=std::abs(p-c);guess=pa<=pb&&pa<=pc?a:pb<=pc?b:c;}
            row[i]=BYTE(row[i]+guess);
        }
        for(int x=0;x<to.w;++x)memcpy(&to.rgba[(size_t(y)*to.w+x)*4],row+size_t(x)*channels,channels);
    }
    return true;
}
}
