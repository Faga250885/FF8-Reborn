// The optional pack of sharper textures, fetched from its row in the menu. A worker reads the
// list on the main branch, downloads the release's pieces in order, checks each against the
// list and appends it to the file it belongs to. A small record next to the game lets a later
// session carry on where this one stopped. The four files take their real names only when all
// of them are complete, so the renderer never opens half a pack. A pack already installed is
// renewed the same way when the list names a higher number: the pieces whose checksum the
// installed files already hold are copied from them, the others downloaded, and the old pack
// stays in use until the new one is whole.
namespace texture_pack {
using State=retro_panel::TextureState;
static std::atomic<State> state{retro_panel::texture_absent};
static std::atomic<unsigned> revision{0},received_kib{0},total_kib{0};
// busy: a worker is alive. wanted: the player asked for the download. stop: asked to pause.
static std::atomic<bool> busy{false},wanted{false},stop{false};
static SRWLOCK detail_lock=SRWLOCK_INIT;
static wchar_t message[128]{};
static std::wstring folder;
static bool resume=false,presented=false;
// The number of the installed pack (0: none) and whether the list names a higher one.
static unsigned have=0;
static std::atomic<bool> outdated{false};
struct Paused {};

static void say(State value,const std::wstring& text=L""){
    AcquireSRWLockExclusive(&detail_lock);
    lstrcpynW(message,text.c_str(),int(std::size(message)));
    ReleaseSRWLockExclusive(&detail_lock);
    state.store(value,std::memory_order_release);
    revision.fetch_add(1,std::memory_order_release);
}
static State status(){return state.load(std::memory_order_acquire);}
static void progress(unsigned& received,unsigned& total){
    received=received_kib.load(std::memory_order_relaxed);
    total=total_kib.load(std::memory_order_relaxed);
}
static void detail(wchar_t* out,size_t capacity){
    if(!out||!capacity)return;
    AcquireSRWLockShared(&detail_lock);
    lstrcpynW(out,message,int(std::min<size_t>(capacity,std::size(message))));
    ReleaseSRWLockShared(&detail_lock);
}
static std::wstring wide(const std::string& ascii){return {ascii.begin(),ascii.end()};}
static std::wstring file(unsigned index,bool part){
    return folder+wide(texture_feed::names[index])+(part?L".part":L"");
}
static std::wstring record_path(){return folder+L"FF8_texhd.download";}
static uint64_t length(const std::wstring& path){
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data)||(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return 0;
    return (uint64_t(data.nFileSizeHigh)<<32)|data.nFileSizeLow;
}
static bool installed(){
    for(unsigned i=0;i<texture_feed::file_count;++i)if(!length(file(i,false)))return false;
    return true;
}
static unsigned receipt(){
    update_slots::Handle note(update_slots::open_read(folder+L"FF8_texhd.txt"));
    char text[65];DWORD count=0;unsigned number=0;
    if(!note.valid()||!ReadFile(note.value,text,sizeof(text)-1,&count,nullptr))return 0;
    std::string_view rest(text,count),item;
    return texture_feed::line(rest,item)&&item=="FF8-Reborn-textures-1"&&texture_feed::line(rest,item)&&texture_feed::number(item,number)?number:0;
}
// What the row shows when nothing is being fetched.
static State idle(){
    return !installed()?retro_panel::texture_absent:outdated.load()?retro_panel::texture_update:retro_panel::texture_installed;
}
// A piece of the new pack as the installed files hold it, if they do.
static bool reuse(const texture_feed::Pack& pack,unsigned piece,std::vector<unsigned char>& bytes){
    const auto where=pack.place(piece);
    update_slots::Handle old(update_slots::open_read(file(where.file,false)));
    LARGE_INTEGER at;at.QuadPart=LONGLONG(where.offset);
    bytes.resize(size_t(where.size));DWORD count=0;
    return old.valid()&&SetFilePointerEx(old.value,at,nullptr,FILE_BEGIN)&&
        ReadFile(old.value,bytes.data(),DWORD(bytes.size()),&count,nullptr)&&count==bytes.size()&&
        update_slots::sha256(bytes.data(),bytes.size())==pack.hashes[piece];
}
static bool read_record(texture_feed::Progress& out){
    update_slots::Handle record(update_slots::open_read(record_path()));
    char text[257];DWORD count=0;
    return record.valid()&&ReadFile(record.value,text,sizeof(text),&count,nullptr)&&
        texture_feed::decode({text,count},out);
}
static void write_record(const texture_feed::Progress& progress){
    const auto text=progress.encode();
    update_slots::write_atomic(record_path(),text.data(),DWORD(text.size()),true);
}

struct Origin {const wchar_t* list;const wchar_t* pieces;INTERNET_PORT port;DWORD flags;};
static Origin origin(){
#ifdef GEO_TEXTURE_TEST_ORIGIN
    // A test build reads the list and the pieces from this computer, over plain HTTP.
    wchar_t port[8]{};
    GetEnvironmentVariableW(L"FF8_TEXTURE_TEST_PORT",port,DWORD(std::size(port)));
    return {L"127.0.0.1",L"127.0.0.1",INTERNET_PORT(_wtoi(port)),0};
#else
    return {L"raw.githubusercontent.com",L"github.com",INTERNET_DEFAULT_HTTPS_PORT,WINHTTP_FLAG_SECURE};
#endif
}
// One whole response in memory: the list, or a piece of at most texture_feed::max_piece. There
// is no limit on the time a piece takes, only on how long the connection may stay silent.
static std::vector<unsigned char> get(const wchar_t* host,const std::wstring& path,size_t limit,
                                      bool show=false,uint64_t before=0){
    const Origin from=origin();
    mod_update::HttpHandle session(WinHttpOpen(L"FF8-Reborn-Updater/1",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.h||!WinHttpSetTimeouts(session.h,5000,8000,8000,20000))
        throw std::runtime_error("No connection to GitHub. Try again.");
    mod_update::HttpHandle server(WinHttpConnect(session.h,host,from.port,0));
    if(!server.h)throw std::runtime_error("No connection to GitHub. Try again.");
    mod_update::HttpHandle request(WinHttpOpenRequest(server.h,L"GET",path.c_str(),nullptr,
        WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,from.flags|WINHTTP_FLAG_REFRESH));
    if(!request.h)throw std::runtime_error("No connection to GitHub. Try again.");
    DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects))||
       !WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request.h,nullptr))throw std::runtime_error("No connection to GitHub. Try again.");
    DWORD status_code=0,size=sizeof(status_code);
    if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status_code,&size,WINHTTP_NO_HEADER_INDEX)||status_code!=200)
        throw std::runtime_error("Couldn't download the HD textures. Try again.");
    DWORD announced=0;size=sizeof(announced);
    const bool known=WinHttpQueryHeaders(request.h,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&announced,&size,WINHTTP_NO_HEADER_INDEX)!=FALSE;
    if(known&&(!announced||announced>limit))throw std::runtime_error("Couldn't download the HD textures. Try again.");
    std::vector<unsigned char> result;
    result.reserve(known?announced:0);
    unsigned char buffer[64*1024];
    for(;;){
        if(stop.load(std::memory_order_relaxed))throw Paused{};
        DWORD bytes=0;
        if(!WinHttpReadData(request.h,buffer,sizeof(buffer),&bytes))
            throw std::runtime_error("Download interrupted. Try again.");
        if(!bytes)break;
        if(bytes>limit-result.size())throw std::runtime_error("Couldn't download the HD textures. Try again.");
        result.insert(result.end(),buffer,buffer+bytes);
        if(show)received_kib.store(unsigned((before+result.size())/1024),std::memory_order_relaxed);
    }
    if(result.empty()||(known&&result.size()!=announced))throw std::runtime_error("Download interrupted. Try again.");
    return result;
}
static void append(const std::wstring& path,uint64_t offset,const std::vector<unsigned char>& bytes){
    update_slots::Handle part(CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,nullptr));
    LARGE_INTEGER where;where.QuadPart=LONGLONG(offset);
    DWORD written=0;
    update_slots::check(part.valid()&&SetFilePointerEx(part.value,where,nullptr,FILE_BEGIN)&&
        WriteFile(part.value,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size()&&
        SetEndOfFile(part.value)&&FlushFileBuffers(part.value),"Cannot write to the game folder.");
}
// Every file is complete: they take their names, and the renderer is told.
static void finish(const texture_feed::Pack& pack){
    for(unsigned i=0;i<texture_feed::file_count;++i)if(length(file(i,true))!=pack.sizes[i]){
        DeleteFileW(record_path().c_str());
        throw std::runtime_error("Couldn't download the HD textures. Try again.");
    }
    // The renderer lets go of the pack it has open, on its own thread, before the files change.
    const bool renewed=hd_pack_installed.exchange(false);
    if(renewed){hd_refresh.store(true);for(int wait=0;wait<50&&hd_refresh.load();++wait)Sleep(100);}
    struct Back {bool on;~Back(){if(on){hd_pack_installed.store(true);hd_refresh.store(true);}}} back{renewed};
    for(unsigned i=0;i<texture_feed::file_count;++i){
        bool moved=false;
        for(int tries=0;tries<10&&!moved;++tries){
            moved=MoveFileExW(file(i,true).c_str(),file(i,false).c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
            if(!moved)Sleep(200);
        }
        update_slots::check(moved,"Cannot write to the game folder.");
    }
    DeleteFileW(record_path().c_str());
    const std::string receipt="FF8-Reborn-textures-1\n"+std::to_string(pack.number)+"\n";
    try{update_slots::write_atomic(folder+L"FF8_texhd.txt",receipt.data(),DWORD(receipt.size()),true);}catch(const std::exception&){}
    have=pack.number;outdated.store(false);back.on=false;
    hd_pack_installed.store(true);
    hd_refresh.store(true);
}
static void attempt(){
    texture_feed::Progress record;
    bool asked=false,recorded=false;
    try{
        const Origin from=origin();
        const auto list=get(from.list,L"/Faga250885/FF8-Reborn/main/updates/textures.txt",128*1024);
        texture_feed::Pack pack;
        if(!texture_feed::parse({reinterpret_cast<const char*>(list.data()),list.size()},pack))
            throw std::runtime_error("HD textures need a newer FF8 Reborn.");
        // Without a request this was only to learn the size the row announces.
        asked=wanted.exchange(false);
        if(!asked){
            if(status()==retro_panel::texture_absent){
                total_kib.store(unsigned(pack.total/1024),std::memory_order_relaxed);
                revision.fetch_add(1,std::memory_order_release);
            }else if(status()==retro_panel::texture_installed&&pack.number>have){
                outdated.store(true);say(retro_panel::texture_update);
            }
            return;
        }
        // With a pack installed only a newer one is fetched; what an older session left of this one is dropped.
        const bool renew=installed();
        if(renew&&pack.number<=have){
            for(unsigned i=0;i<texture_feed::file_count;++i)DeleteFileW(file(i,true).c_str());
            DeleteFileW(record_path().c_str());
            outdated.store(false);say(retro_panel::texture_installed);return;
        }
        const std::string identity=update_slots::sha256(list.data(),list.size());
        recorded=read_record(record)&&texture_feed::belongs(record,pack,identity);
        for(unsigned i=0;recorded&&i<texture_feed::file_count;++i)
            if(length(file(i,true))<pack.complete(i,record.done))recorded=false;
        if(!recorded){
            for(unsigned i=0;i<texture_feed::file_count;++i)DeleteFileW(file(i,true).c_str());
            record=texture_feed::Progress{identity,pack.count(),0,pack.total,0,false};
        }
        record.paused=false;
        total_kib.store(unsigned(pack.total/1024),std::memory_order_relaxed);
        received_kib.store(unsigned(record.received/1024),std::memory_order_relaxed);
        ULARGE_INTEGER space{};
        if(GetDiskFreeSpaceExW(folder.c_str(),&space,nullptr,nullptr)&&
           space.QuadPart<pack.total-record.received+(64u<<20))
            throw std::runtime_error("Not enough free disk space for the download.");
        write_record(record);
        recorded=true;
        say(retro_panel::texture_downloading);
        const std::wstring release=L"/Faga250885/FF8-Reborn/releases/download/"+wide(pack.tag())+L"/";
        for(unsigned piece=record.done;piece<record.pieces;++piece){
            const auto where=pack.place(piece);
            std::vector<unsigned char> bytes;
            if(stop.load(std::memory_order_relaxed))throw Paused{};
            if(!renew||!reuse(pack,piece,bytes))for(unsigned tries=0;;++tries){
                try{
                    bytes=get(from.pieces,release+wide(pack.asset(piece)),size_t(where.size),true,record.received);
                    if(bytes.size()==where.size&&update_slots::sha256(bytes.data(),bytes.size())==pack.hashes[piece])break;
                    throw std::runtime_error("Couldn't download the HD textures. Try again.");
                }catch(const std::exception&){
                    if(tries==2)throw;
                    received_kib.store(unsigned(record.received/1024),std::memory_order_relaxed);
                    for(int wait=0;wait<20;++wait){
                        if(stop.load(std::memory_order_relaxed))throw Paused{};
                        Sleep(100);
                    }
                }
            }
            append(file(where.file,true),where.offset,bytes);
            record.done=piece+1;record.received+=where.size;
            received_kib.store(unsigned(record.received/1024),std::memory_order_relaxed);
            if(record.done<record.pieces)write_record(record);
        }
        say(retro_panel::texture_verifying);
        finish(pack);
        say(retro_panel::texture_installed);
    }catch(const Paused&){
        if(!asked)asked=wanted.exchange(false);
        if(recorded){
            // Only whole pieces are kept: the row shows what the next session starts from.
            received_kib.store(unsigned(record.received/1024),std::memory_order_relaxed);
            record.paused=true;
            try{write_record(record);}catch(const std::exception&){}
        }
        if(asked)say(recorded?retro_panel::texture_paused:idle());
    }catch(const std::exception& error){
        if(!asked)asked=wanted.exchange(false);
        log("HD textures: ");log(error.what());log("\n");
        if(recorded)received_kib.store(unsigned(record.received/1024),std::memory_order_relaxed);
        if(asked)say(retro_panel::texture_error,menu_locale::text(wide(error.what()).c_str()));
    }catch(...){
        if(!asked)asked=wanted.exchange(false);
        if(asked)say(retro_panel::texture_error,menu_locale::text(L"Couldn't download the HD textures. Try again."));
    }
}
// A request can arrive while the worker is on its way out: it looks once more before leaving.
static DWORD WINAPI work(void*){
    for(;;){
        attempt();
        busy.store(false);
        if(!wanted.load()||busy.exchange(true))return 0;
    }
}
static void launch(){
    if(busy.exchange(true))return;
    HANDLE worker=CreateThread(nullptr,0,work,nullptr,0,nullptr);
    if(worker){CloseHandle(worker);return;}
    busy.store(false);
    if(wanted.exchange(false))say(retro_panel::texture_error,menu_locale::text(L"Couldn't download the HD textures. Try again."));
}
// The row's Enter / A, on the game's thread: start or resume, or pause what is running.
static void action(){
    const State now=status();
    if(now==retro_panel::texture_downloading){stop.store(true);return;}
    if(now!=retro_panel::texture_absent&&now!=retro_panel::texture_paused&&now!=retro_panel::texture_error&&
       now!=retro_panel::texture_update)return;
    stop.store(false);
    wanted.store(true);
    say(retro_panel::texture_checking);
    launch();
}
// A download the last session left running carries on by itself; one the player paused waits.
// With no pack and no download the list is read once, for the size the row announces.
static void on_first_present(){
    if(presented||folder.empty())return;
    presented=true;
    const State now=status();
    if(now==retro_panel::texture_paused&&resume)action();
    else if(now==retro_panel::texture_absent||now==retro_panel::texture_installed)launch();
}
// What the game folder holds when the game starts.
static void setup_state(){
    texture_feed::Progress record;
    if(installed()){
        // A pack with no readable note of its number is the first one.
        have=receipt();if(!have)have=1;
        hd_pack_installed.store(true);
        state.store(retro_panel::texture_installed);
    }
    if(read_record(record)){
        received_kib.store(unsigned(record.received/1024));
        total_kib.store(unsigned(record.total/1024));
        resume=!record.paused;
        state.store(retro_panel::texture_paused);
    }
}
static void setup(HMODULE self){
    try{folder=update_slots::Paths(self).directory;}catch(const std::exception&){return;}
    setup_state();
    retro_panel::texture_status=status;
    retro_panel::texture_action=action;
    retro_panel::texture_detail=detail;
    retro_panel::texture_progress=progress;
}
}
