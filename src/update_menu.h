// The first game presentation starts a background feed check, and a quiet one
// follows every half hour for as long as the game is open. Downloading
// and staging an offered build require an explicit action in the panel.
namespace mod_update {
using State=retro_panel::UpdateState;
static std::atomic<State> state{retro_panel::update_idle};
static std::atomic<unsigned> revision{0};
static SRWLOCK detail_lock=SRWLOCK_INIT;
static wchar_t message[128]{};
static std::atomic<unsigned> received_bytes{0},total_bytes{0};
static HMODULE renderer=nullptr;
static update_feed::Release offered;
static bool startup_checked=false;
static wchar_t available_tag[33]{};

static void say(State value,const std::wstring& text){
    AcquireSRWLockExclusive(&detail_lock);
    lstrcpynW(message,text.c_str(),int(sizeof(message)/sizeof(*message)));
    ReleaseSRWLockExclusive(&detail_lock);
    state.store(value,std::memory_order_release);
    revision.fetch_add(1,std::memory_order_release);
}
static State status(){return state.load(std::memory_order_acquire);}
// The worker publishes offered before setting update_available. A new check
// or download is started only by the same game thread which reads it here.
static unsigned available_build(){return status()==retro_panel::update_available?offered.build:0;}
static void download_bytes(unsigned& received,unsigned& total){
    received=received_bytes.load(std::memory_order_relaxed);
    total=total_bytes.load(std::memory_order_relaxed);
}
static void detail(wchar_t* out,size_t capacity){
    if(!out||!capacity)return;
    AcquireSRWLockShared(&detail_lock);
    lstrcpynW(out,message,int(std::min<size_t>(capacity,128)));
    ReleaseSRWLockShared(&detail_lock);
}
static std::wstring wide(const std::string& ascii){return {ascii.begin(),ascii.end()};}
static std::wstring available_version(){
    wchar_t tag[33]{};
    AcquireSRWLockShared(&detail_lock);
    lstrcpynW(tag,available_tag,33);
    ReleaseSRWLockShared(&detail_lock);
    return tag;
}

struct HttpHandle {
    HINTERNET h;
    explicit HttpHandle(HINTERNET handle):h(handle){}
    ~HttpHandle(){if(h)WinHttpCloseHandle(h);}
    HttpHandle(const HttpHandle&)=delete;
    HttpHandle& operator=(const HttpHandle&)=delete;
};
static std::vector<unsigned char> fetch(const wchar_t* host,const std::wstring& path,size_t limit,bool show_progress=false){
    HttpHandle session(WinHttpOpen(L"FF8-Reborn-Updater/1",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.h||!WinHttpSetTimeouts(session.h,5000,8000,8000,15000))
        throw std::runtime_error("Network unavailable");
    HttpHandle server(WinHttpConnect(session.h,host,INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!server.h)throw std::runtime_error("Could not connect to GitHub");
    HttpHandle request(WinHttpOpenRequest(server.h,L"GET",path.c_str(),nullptr,
        WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH));
    if(!request.h)throw std::runtime_error("Could not create HTTPS request");
    DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects))||
       !WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request.h,nullptr))throw std::runtime_error("Check your connection to GitHub");
    DWORD status_code=0,size=sizeof(status_code);
    if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status_code,&size,WINHTTP_NO_HEADER_INDEX)||status_code!=200)
        throw std::runtime_error("Update unavailable on GitHub");
    DWORD length=0;size=sizeof(length);
    bool known_size=WinHttpQueryHeaders(request.h,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&length,&size,WINHTTP_NO_HEADER_INDEX)!=FALSE;
    if(known_size&&(!length||length>limit))throw std::runtime_error("Unexpected update size");
    if(show_progress)total_bytes.store(known_size?length:0,std::memory_order_relaxed);
    std::vector<unsigned char> result;
    if(known_size)result.reserve(length);
    unsigned char buffer[16*1024];
    const auto started=GetTickCount64();
    for(;;){
        DWORD bytes=0;
        if(GetTickCount64()-started>180000||!WinHttpReadData(request.h,buffer,sizeof(buffer),&bytes))
            throw std::runtime_error("Download interrupted. Try again.");
        if(!bytes)break;
        if(bytes>limit-result.size())throw std::runtime_error("Unexpected update size");
        if(known_size&&bytes>length-result.size())throw std::runtime_error("Invalid download length. Try again.");
        result.insert(result.end(),buffer,buffer+bytes);
        if(show_progress)received_bytes.store(unsigned(result.size()),std::memory_order_relaxed);
    }
    if(result.empty()||(known_size&&result.size()!=length))throw std::runtime_error("Incomplete download. Try again.");
    return result;
}

static update_feed::Release latest_release(){
    const auto bytes=fetch(L"raw.githubusercontent.com",
        L"/Faga250885/FF8-Reborn/main/updates/"+wide(update_version::channel)+L".txt",512);
    update_feed::Release latest;
    if(!update_feed::parse({reinterpret_cast<const char*>(bytes.data()),bytes.size()},update_version::channel,latest))
        throw std::runtime_error("Invalid release information");
    return latest;
}
static void offer(update_feed::Release latest){
    offered=std::move(latest);
    const auto tag=wide(offered.tag);
    AcquireSRWLockExclusive(&detail_lock);
    lstrcpynW(available_tag,tag.c_str(),33);
    ReleaseSRWLockExclusive(&detail_lock);
    say(retro_panel::update_available,wide(update_version::tag)+L"  →  "+tag);
}

// The half-hourly check. Its worker only leaves what it found in recheck_found; the game thread,
// the one that starts manual checks and downloads, takes it when neither is under way. Nothing is
// shown while it looks, nor when there is no connection or nothing new.
constexpr double recheck_every=30*60;
enum Recheck { recheck_none, recheck_running, recheck_new, recheck_done };
static std::atomic<int> recheck{recheck_none};
static update_feed::Release recheck_found;
static double checked_at=0;
static double seconds(){return GetTickCount64()/1000.;}
static bool remind=false;
static unsigned recheck_newer_than=update_version::build;
static DWORD WINAPI recheck_work(void*){
    int result=recheck_done;
    try{
        auto latest=latest_release();
        if(latest.build>recheck_newer_than){recheck_found=std::move(latest);result=recheck_new;}
    }catch(const std::exception& error){
        log("Update recheck: ");log(error.what());log("\n");
    }catch(...){}
    recheck.store(result,std::memory_order_release);
    return 0;
}
static bool between_updates(){
    const State s=status();
    return s==retro_panel::update_idle||s==retro_panel::update_current||s==retro_panel::update_error||s==retro_panel::update_available;
}
static void settle_recheck(){
    const int result=recheck.load(std::memory_order_acquire);
    if(result!=recheck_new&&result!=recheck_done)return;
    if(result==recheck_new&&between_updates()){offer(std::move(recheck_found));remind=true;}
    recheck.store(recheck_none,std::memory_order_relaxed);
}
static bool recheck_due(double time,double every=recheck_every){
    return time-checked_at>=every&&recheck.load(std::memory_order_acquire)==recheck_none&&between_updates();
}
// True once for each recheck that found a release: its notice and cue are given again.
static bool take_reminder(){const bool now_due=remind;remind=false;return now_due;}

static DWORD WINAPI work(void*){
    try{
        if(status()==retro_panel::update_checking){
            if(update_slots::pending(renderer,update_version::channel,update_version::build)){
                say(retro_panel::update_ready,menu_locale::text(L"Reopen FFVIII to use your update."));return 0;
            }
            auto latest=latest_release();
            if(latest.build<=update_version::build){
                say(retro_panel::update_current,menu_locale::text(L"Installed: ")+wide(update_version::tag));return 0;
            }
            offer(std::move(latest));
        }else{
            const std::wstring path=L"/Faga250885/FF8-Reborn/releases/download/"+wide(offered.tag)+
                L"/FF8-Reborn-"+wide(update_version::channel)+L".dll";
            const auto bytes=fetch(L"github.com",path,32*1024*1024,true);
            say(retro_panel::update_verifying,menu_locale::text(L"Checking the downloaded file and its checksum."));
            update_slots::stage(renderer,update_version::channel,update_version::build,offered.build,offered.sha256,bytes,
                [](){say(retro_panel::update_saving,menu_locale::text(L"Preparing the verified update for the next launch."));});
            say(retro_panel::update_ready,menu_locale::format(L"Reopen FFVIII to use {}.",wide(offered.tag)));
        }
    }catch(const std::exception& error){
        log("Update: ");log(error.what());log("\n");
        say(retro_panel::update_error,wide(error.what()));
    }catch(...){
        say(retro_panel::update_error,menu_locale::text(L"Update failed. You can try again."));
    }
    return 0;
}
static void action(){
    const State before=status();
    if(before==retro_panel::update_available){
        retro_panel::update_choice_seen=false;
        received_bytes.store(0,std::memory_order_relaxed);
        total_bytes.store(0,std::memory_order_relaxed);
        say(retro_panel::update_downloading,menu_locale::format(L"Downloading {}…",wide(offered.tag)));
    }
    else if(before==retro_panel::update_idle||before==retro_panel::update_current||before==retro_panel::update_error){
        AcquireSRWLockExclusive(&detail_lock);
        available_tag[0]=0;
        ReleaseSRWLockExclusive(&detail_lock);
        checked_at=seconds();
        say(retro_panel::update_checking,menu_locale::text(L"Checking GitHub for updates…"));
    }
    else return;
    HANDLE worker=CreateThread(nullptr,0,work,nullptr,0,nullptr);
    if(worker)CloseHandle(worker);
    else say(retro_panel::update_error,menu_locale::text(L"Could not start the update check."));
}
// Ask only the game window which owns this panel to close normally. GLFW
// receives WM_CLOSE through its original window procedure and handles exit.
static bool close_for_update(){
    if(status()!=retro_panel::update_ready||!renderer)return false;
    const HWND window=retro_panel::attached;
    DWORD owner=0;
    if(!window||retro_panel::current!=&display_settings.retro||
       GetWindowThreadProcessId(window,&owner)!=GetCurrentThreadId()||owner!=GetCurrentProcessId())return false;
    if(!update_slots::pending(renderer,update_version::channel,update_version::build)){
        say(retro_panel::update_error,menu_locale::text(L"Staged update unavailable. Check for updates again."));
        return false;
    }
    return PostMessageW(window,WM_CLOSE,0,0)!=FALSE;
}
static void on_first_present(){
    if(!renderer)return;
    if(!startup_checked){
        startup_checked=true;
        checked_at=seconds();
        if(status()==retro_panel::update_idle)action();
    }
    double every=recheck_every;
#ifdef GEO_QA_FULL
    // Test builds only: seconds between checks, with any published release taken as new.
    static const double test_every=[](){double s=0;if(FILE* f=fopen("FF8_geometry_recheck_test.enabled","r")){if(fscanf(f,"%lf",&s)!=1||s<=0)s=20;fclose(f);recheck_newer_than=1;}return s;}();
    if(test_every>0)every=test_every;
#endif
    settle_recheck();
    if(recheck_due(seconds(),every)){
        checked_at=seconds();
        recheck.store(recheck_running,std::memory_order_relaxed);
        HANDLE worker=CreateThread(nullptr,0,recheck_work,nullptr,0,nullptr);
        if(worker)CloseHandle(worker);
        else recheck.store(recheck_none,std::memory_order_relaxed);
    }
    // The worker never touches window focus. Offer once on the updater row,
    // after staging has finished and the menu is ready to accept a choice.
    if(!retro_panel::update_choice_seen&&status()==retro_panel::update_ready)
        retro_panel::offer_update_choice();
}
static void setup(HMODULE self){
    renderer=self;
    say(retro_panel::update_idle,menu_locale::text(L"Installed: ")+wide(update_version::tag));
    retro_panel::update_action=action;
    retro_panel::update_status=status;
    retro_panel::update_detail=detail;
    retro_panel::update_bytes=download_bytes;
    retro_panel::close_for_update=close_for_update;
}
}
