#define GEO_TEST
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include "../src/update_feed.h"
#include "../src/update_slots.h"
#include "../src/texture_feed.h"
#include "../src/geometry.cpp"

// Run the real download of the optional texture pack against an in-memory server and a
// folder of its own: a whole download, a pause and its resumption, a damaged piece, a server
// that stays damaged, a list that changed in between and a disk without room.
namespace transport {
using namespace geo;
using namespace geo::retro_panel;
static std::map<std::wstring,std::vector<unsigned char>> served;
static std::vector<std::wstring> requested;
static const std::vector<unsigned char>* body=nullptr;
static DWORD position=0;
static std::wstring damage_once,damage_always,pause_in;
static ULONGLONG free_space=1ull<<40;
static HINTERNET WinHttpOpen(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,DWORD){return (HINTERNET)1;}
static BOOL WinHttpSetTimeouts(HINTERNET,int,int,int,int){return TRUE;}
static HINTERNET WinHttpConnect(HINTERNET,LPCWSTR,INTERNET_PORT,DWORD){return (HINTERNET)2;}
static HINTERNET WinHttpOpenRequest(HINTERNET,LPCWSTR,LPCWSTR path,LPCWSTR,LPCWSTR,LPCWSTR*,DWORD){
    requested.push_back(path);
    const auto found=served.find(path);
    body=found==served.end()?nullptr:&found->second;position=0;
    return (HINTERNET)3;
}
static BOOL WinHttpCloseHandle(HINTERNET){return TRUE;}
static BOOL WinHttpSetOption(HINTERNET,DWORD,LPVOID,DWORD){return TRUE;}
static BOOL WinHttpSendRequest(HINTERNET,LPCWSTR,DWORD,LPVOID,DWORD,DWORD,DWORD_PTR){return TRUE;}
static BOOL WinHttpReceiveResponse(HINTERNET,LPVOID){return TRUE;}
static BOOL WinHttpQueryHeaders(HINTERNET,DWORD what,LPCWSTR,LPVOID result,LPDWORD,LPDWORD){
    if(what==(WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER)){*(DWORD*)result=body?200:404;return TRUE;}
    *(DWORD*)result=DWORD(body->size());return TRUE;
}
static void on_read();
static BOOL WinHttpReadData(HINTERNET,LPVOID out,DWORD capacity,LPDWORD bytes){
    on_read();
    *bytes=std::min<DWORD>(capacity,DWORD(body->size())-position);
    if(*bytes)memcpy(out,body->data()+position,*bytes);
    const std::wstring& path=requested.back();
    if(*bytes&&!position&&(path==damage_always||path==damage_once)){
        static_cast<unsigned char*>(out)[0]^=0x55;
        if(path==damage_once)damage_once.clear();
    }
    position+=*bytes;return TRUE;
}
// Exact parameter types, so this is chosen over the system function the arguments also name.
static BOOL GetDiskFreeSpaceExW(const wchar_t*,ULARGE_INTEGER* available,std::nullptr_t,std::nullptr_t){
    available->QuadPart=free_space;return TRUE;
}
static void Sleep(DWORD){}
#include "../src/update_menu.h"
#include "../src/texture_pack.h"
static void on_read(){
    // The player presses Enter / A on the row in the middle of this piece.
    if(!pause_in.empty()&&requested.back()==pause_in&&position){pause_in.clear();texture_pack::action();}
}

static const std::wstring list_path=L"/Faga250885/FF8-Reborn/main/updates/textures2.txt";
static std::wstring release=L"/Faga250885/FF8-Reborn/releases/download/textures-7/";
static unsigned pack_number=7;
static std::vector<unsigned char> content[texture_feed::file_count];
static std::wstring asset(unsigned file,unsigned index){
    wchar_t digits[8];swprintf(digits,std::size(digits),L".%03u",index);
    return release+texture_pack::wide(texture_feed::names[file])+digits;
}
// A pack of nine pieces of one mebibyte: one, three, one and two of them, and one for each file of the backgrounds.
static void publish(unsigned char seed){
    served.clear();
    const size_t piece=1u<<20,sizes[]={100,2*piece+piece/2,10,piece+1,7,9};
    release=L"/Faga250885/FF8-Reborn/releases/download/textures-"+std::to_wstring(pack_number)+L"/";
    std::string list=std::string(texture_feed::list_title)+"\n"+std::to_string(pack_number)+"\n1048576\n",hashes;
    for(unsigned file=0;file<texture_feed::file_count;++file){
        content[file].resize(sizes[file]);
        for(size_t i=0;i<sizes[file];++i)content[file][i]=static_cast<unsigned char>(seed+file*31+i*7+(i>>9));
        list+=std::string(texture_feed::names[file])+" "+std::to_string(sizes[file])+"\n";
        for(size_t offset=0,index=0;offset<sizes[file];offset+=piece,++index){
            const size_t size=std::min(piece,sizes[file]-offset);
            std::vector<unsigned char> bytes(content[file].begin()+offset,content[file].begin()+offset+size);
            hashes+=::update_slots::sha256(bytes.data(),bytes.size())+"\n";
            served[asset(file,unsigned(index))]=std::move(bytes);
        }
    }
    list+=hashes;
    served[list_path].assign(list.begin(),list.end());
}
static std::vector<unsigned char> on_disk(const std::wstring& path){
    ::update_slots::Handle file(::update_slots::open_read(path));
    if(!file.valid())return {};
    std::vector<unsigned char> bytes(::update_slots::file_size(file.value));DWORD read=0;
    demand(bytes.empty()||(ReadFile(file.value,bytes.data(),DWORD(bytes.size()),&read,nullptr)&&read==bytes.size()),"read back");
    return bytes;
}
static bool exists(const std::wstring& path){return GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;}
static void clean(){
    for(unsigned i=0;i<texture_feed::file_count;++i){
        DeleteFileW(texture_pack::file(i,false).c_str());DeleteFileW(texture_pack::file(i,true).c_str());
    }
    DeleteFileW(texture_pack::record_path().c_str());DeleteFileW((texture_pack::folder+L"FF8_texhd.txt").c_str());
    hd_pack_installed=false;hd_refresh=false;
    texture_pack::state=texture_absent;texture_pack::received_kib=0;texture_pack::total_kib=0;
    texture_pack::busy=false;texture_pack::wanted=false;texture_pack::stop=false;texture_pack::have=0;texture_pack::outdated=false;
    requested.clear();damage_once.clear();damage_always.clear();pause_in.clear();free_space=1ull<<40;
}
// What the worker does for one press of Enter / A, on this thread.
static void press(){
    texture_pack::stop=false;texture_pack::wanted=true;
    texture_pack::say(texture_checking);
    texture_pack::attempt();
}
static void complete(const char* what){
    demand(texture_pack::status()==texture_installed&&hd_pack_installed&&hd_refresh,what);
    for(unsigned i=0;i<texture_feed::file_count;++i){
        demand(on_disk(texture_pack::file(i,false))==content[i],what);
        demand(!exists(texture_pack::file(i,true)),what);
    }
    demand(!exists(texture_pack::record_path()),what);
    const auto receipt=on_disk(texture_pack::folder+L"FF8_texhd.txt");
    demand(std::string(receipt.begin(),receipt.end())=="FF8-Reborn-textures-1\n"+std::to_string(pack_number)+"\n",what);
    demand(texture_pack::installed(),what);
}
}

int main(){
    using namespace geo;
    using namespace geo::retro_panel;
    using namespace transport;
    wchar_t temp[MAX_PATH],name[MAX_PATH];
    demand(GetTempPathW(MAX_PATH,temp)&&GetTempFileNameW(temp,L"f8t",0,name),"test directory name");
    demand(DeleteFileW(name)&&CreateDirectoryW(name,nullptr),"folder of its own");
    texture_pack::folder=std::wstring(name)+L"\\";
    publish(1);

    // Asking only for the size: nothing is written.
    clean();
    texture_pack::attempt();
    unsigned received=0,total=0;texture_pack::progress(received,total);
    demand(texture_pack::status()==texture_absent&&total==(100+2621440+10+1048577+7+9)/1024&&requested.size()==1,"size of the pack");
    demand(!exists(texture_pack::record_path())&&!exists(texture_pack::file(0,true)),"asking the size writes nothing");

    // A whole download.
    clean();press();
    complete("whole download");
    demand(requested.size()==10,"the list and nine pieces");
    texture_pack::progress(received,total);demand(received==total,"all of it received");

    // Paused inside the second piece of the large file, then resumed: the finished pieces stay.
    clean();pause_in=asset(1,1);press();
    demand(texture_pack::status()==texture_paused&&!hd_pack_installed,"paused");
    texture_feed::Progress record;
    demand(texture_pack::read_record(record)&&record.paused&&record.done==2&&record.received==100+1048576,"record of the pause");
    demand(texture_pack::length(texture_pack::file(1,true))==1048576&&!exists(texture_pack::file(1,false)),"only whole pieces are kept");
    texture_pack::progress(received,total);demand(received==(100+1048576)/1024,"progress of the pause");
    requested.clear();press();
    complete("resumed download");
    demand(requested.size()==8&&requested[1]==asset(1,1),"resumed at the piece it stopped in");

    // One damaged piece is fetched again.
    clean();damage_once=asset(3,0);press();
    complete("damaged piece");
    demand(requested.size()==11,"one piece twice");

    // A piece that stays damaged ends in an error after three tries, and a later press goes on.
    clean();damage_always=asset(1,2);press();
    demand(texture_pack::status()==texture_error&&!hd_pack_installed&&!texture_pack::installed(),"error reported");
    demand(requested.size()==1+3+3,"three tries of the bad piece");
    demand(texture_pack::read_record(record)&&!record.paused&&record.done==3,"record of the failure");
    wchar_t why[128];texture_pack::detail(why,std::size(why));
    demand(!wcscmp(why,L"Couldn't download the HD textures. Try again."),"reason shown");
    damage_always.clear();requested.clear();press();
    complete("download after an error");
    demand(requested.size()==7,"only what was missing");

    // The list changed between two sessions: nothing of the old download is used.
    clean();pause_in=asset(1,2);press();
    demand(texture_pack::status()==texture_paused,"paused before the change");
    publish(9);requested.clear();press();
    complete("download from a new list");
    demand(requested.size()==10,"started over");

    // No room on the disk: refused before anything is written.
    clean();free_space=1u<<20;press();
    demand(texture_pack::status()==texture_error&&!exists(texture_pack::record_path())&&!exists(texture_pack::file(0,true)),"disk without room");
    texture_pack::detail(why,std::size(why));
    demand(!wcscmp(why,L"Not enough free disk space for the download."),"reason of the refusal");

    // A list this version does not understand.
    clean();served[list_path][20]='9';press();
    demand(texture_pack::status()==texture_error,"unknown list");
    // No list at all, asked by the player and asked only for the size.
    clean();served.erase(list_path);press();
    demand(texture_pack::status()==texture_error,"no list");
    clean();texture_pack::attempt();
    demand(texture_pack::status()==texture_absent,"a failed size request stays silent");

    // A newer pack is published while pack 7 is installed: the row offers it, the old pack stays in
    // use, and only the piece that changed is downloaded.
    clean();served.clear();publish(1);press();
    complete("pack 7 installed");
    const auto old_large=content[1];
    texture_pack::state=texture_absent;texture_pack::have=0;texture_pack::setup_state();
    demand(texture_pack::status()==texture_installed&&texture_pack::have==7,"installed pack and its number read at start");
    pack_number=8;publish(1);
    content[1][1048576+5]^=0x40;       // inside the second piece of the large file
    {
        std::vector<unsigned char> bytes(content[1].begin()+1048576,content[1].begin()+2*1048576);
        std::string list(served[list_path].begin(),served[list_path].end());
        std::vector<unsigned char> before(old_large.begin()+1048576,old_large.begin()+2*1048576);
        // The first two pieces of that file hold the same bytes: the second of the two equal lines.
        const std::string was=::update_slots::sha256(before.data(),before.size());
        const size_t at=list.find(was,list.find(was)+1);
        demand(at!=list.npos,"hash of the piece in the list");
        list.replace(at,64,::update_slots::sha256(bytes.data(),bytes.size()));
        served[list_path].assign(list.begin(),list.end());served[asset(1,1)]=std::move(bytes);
    }
    requested.clear();hd_refresh=false;texture_pack::attempt();
    demand(texture_pack::status()==texture_update&&hd_pack_installed&&requested.size()==1,"newer pack offered, nothing fetched");
    demand(on_disk(texture_pack::file(1,false))==old_large,"old pack untouched");
    // Paused before the changed piece: the old pack is still the one in use.
    requested.clear();pause_in=asset(1,1);press();
    demand(texture_pack::status()==texture_paused&&hd_pack_installed&&on_disk(texture_pack::file(1,false))==old_large,"update paused, old pack in use");
    texture_pack::state=texture_absent;texture_pack::setup_state();
    demand(texture_pack::status()==texture_paused&&hd_pack_installed,"a paused update is found at the next start");
    requested.clear();hd_refresh=false;press();
    complete("updated pack");
    demand(requested.size()==2&&requested[1]==asset(1,1),"only the changed piece downloaded");
    demand(texture_pack::have==8&&!texture_pack::outdated,"number of the new pack");
    // Asking again with the same list: nothing to do.
    requested.clear();texture_pack::attempt();
    demand(texture_pack::status()==texture_installed&&requested.size()==1,"up to date");
    pack_number=7;

    clean();
    RemoveDirectoryW(name);
    puts("Texture download: whole, paused and resumed, damaged pieces, a changed list, a full disk and a newer pack OK");
}
