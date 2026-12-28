#pragma once

namespace bug_report {
// Public report endpoint. The destination mailbox is configured on the server.
static constexpr wchar_t default_endpoint[]=L"https://ff8-reborn-player-reports.faga12.workers.dev/reports";
// Keep the session header (build and engine) even if the log is unusually long.
static std::string snapshot(const char* path){
    std::unique_ptr<FILE,decltype(&fclose)> file(fopen(path,"rb"),fclose);
    if(!file||_fseeki64(file.get(),0,SEEK_END))return {};
    const auto size=_ftelli64(file.get());
    if(size<=0||_fseeki64(file.get(),0,SEEK_SET))return {};
    // The header also keeps the graphics driver and the first GL errors.
    constexpr size_t limit=48*1024, header=8*1024;
    std::string data(static_cast<size_t>(std::min<__int64>(limit,size)),'\0');
    if(size<=limit)data.resize(fread(data.data(),1,data.size(),file.get()));
    else{
        data.resize(fread(data.data(),1,header,file.get()));
        data+="\n[...]\n";
        if(!_fseeki64(file.get(),header-static_cast<__int64>(limit),SEEK_END)){
            const size_t offset=data.size();
            data.resize(offset+limit-header);
            data.resize(offset+fread(data.data()+offset,1,limit-header,file.get()));
        }
    }
    return data;
}

static std::string escaped(const std::string& input){
    std::string out;
    for(const unsigned char c:input){
        if(c=='<')out+="&lt;";
        else if(c=='&')out+="&amp;";
        else if(c>=32||c=='\n'||c=='\r'||c=='\t')out+=static_cast<char>(c);
    }
    return out;
}

static bool launch(){
    wchar_t temp[MAX_PATH]{},draft[MAX_PATH]{};
    const DWORD n=GetTempPathW(MAX_PATH,temp);
    if(!n||n>=MAX_PATH)return false;
    const std::wstring dir=std::wstring(temp)+L"FF8-Reborn";
    if(dir.size()+24>=MAX_PATH)return false;
    if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    if(!GetTempFileNameW(dir.c_str(),L"F8R",0,draft))return false;
    const std::wstring page=dir+L"\\report.html";
    // Use the same locally bundled typeface as the Windows and Deck installers.
    static const unsigned char menu_font[]={
#embed "../installer/FF8Menu.ttf"
    };
    wchar_t address[512]{};
    GetPrivateProfileStringW(L"Support",L"ReportURL",default_endpoint,address,512,retro_ini_path.c_str());
    char endpoint[2048]{};
    WideCharToMultiByte(CP_UTF8,0,address,-1,endpoint,sizeof(endpoint),nullptr,nullptr);
    std::string html="<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>";
    // An inline font also works with the opaque origin of a local HTML form.
    html+="<style>@font-face{font-family:Reborn;src:url(data:font/ttf;base64,";
    static constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for(size_t i=0;i<sizeof(menu_font);i+=3){
        unsigned bits=unsigned(menu_font[i])<<16;
        if(i+1<sizeof(menu_font))bits|=unsigned(menu_font[i+1])<<8;
        if(i+2<sizeof(menu_font))bits|=menu_font[i+2];
        html+=alphabet[bits>>18];html+=alphabet[(bits>>12)&63];
        html+=i+1<sizeof(menu_font)?alphabet[(bits>>6)&63]:'=';
        html+=i+2<sizeof(menu_font)?alphabet[bits&63]:'=';
    }
    html+=") format('truetype');font-display:swap}</style>";
    const auto field=[&](const char* id,const std::string& value){
        html+="<textarea hidden id=";html+=id;html+=">";html+=escaped(value);html+="</textarea>";
    };
    field("current",snapshot("FF8_geometry.log"));
    field("previous",snapshot("FF8_geometry.previous.log"));
    DWORD folder_size=GetCurrentDirectoryW(0,nullptr);
    std::wstring folder(folder_size,L'\0');
    if(folder_size){
        DWORD count=GetCurrentDirectoryW(folder_size,folder.data());
        folder.resize(count<folder_size?count:0);
    }
#ifdef GEO_STEAM_DECK
    if(folder.rfind(L"Z:\\",0)==0||folder.rfind(L"z:\\",0)==0){
        folder.erase(0,2);
        std::replace(folder.begin(),folder.end(),L'\\',L'/');
    }
#endif
    int bytes=WideCharToMultiByte(CP_UTF8,0,folder.data(),int(folder.size()),nullptr,0,nullptr,nullptr);
    std::string folder_utf8(bytes,'\0');
    if(bytes)WideCharToMultiByte(CP_UTF8,0,folder.data(),int(folder.size()),folder_utf8.data(),bytes,nullptr,nullptr);
    field("logFolder",folder_utf8);
    field("endpoint",endpoint);
    field("build",std::string(update_version::channel)+" "+update_version::tag);
    field("language",std::to_string(static_cast<int>(menu_locale::language)));
    html+=
#include "bug_report_form.inc"
    ;
    FILE* f=_wfopen(draft,L"wb");
    bool ok=false;
    if(f){
        const bool written=fwrite(html.data(),1,html.size(),f)==html.size();
        ok=fclose(f)==0&&written&&MoveFileExW(draft,page.c_str(),MOVEFILE_REPLACE_EXISTING);
    }
    if(!ok){DeleteFileW(draft);return false;}
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",page.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32;
}

// A fatal fault leaves a note in the log: what failed, where (module and offset) and the code
// addresses on the stack. The log of a session that closed by itself then says why, and the
// next session's report carries it. Written with plain file calls: nothing here allocates.
namespace crash_note {
static volatile LONG notes=0;
static void where(char* out,size_t size,const void* address){
    MEMORY_BASIC_INFORMATION info{};char file[MAX_PATH]{};
    if(VirtualQuery(address,&info,sizeof(info))&&info.AllocationBase&&info.Type==MEM_IMAGE&&
       GetModuleFileNameA(static_cast<HMODULE>(info.AllocationBase),file,MAX_PATH)){
        const char* name=file;for(const char* p=file;*p;++p)if(*p=='\\'||*p=='/')name=p+1;
        snprintf(out,size,"%s+0x%x",name,unsigned(static_cast<const BYTE*>(address)-static_cast<const BYTE*>(info.AllocationBase)));
    }else snprintf(out,size,"0x%p",address);
}
static void write(HANDLE file,const char* text){DWORD done=0;WriteFile(file,text,DWORD(strlen(text)),&done,nullptr);}
static LONG CALLBACK note(EXCEPTION_POINTERS* e){
    const DWORD code=e->ExceptionRecord->ExceptionCode;
    const bool fatal=code==EXCEPTION_ACCESS_VIOLATION||code==EXCEPTION_ILLEGAL_INSTRUCTION||code==EXCEPTION_STACK_OVERFLOW||
        code==EXCEPTION_INT_DIVIDE_BY_ZERO||code==EXCEPTION_PRIV_INSTRUCTION||code==EXCEPTION_IN_PAGE_ERROR||
        code==EXCEPTION_ARRAY_BOUNDS_EXCEEDED||code==0xC0000409u||code==0xC0000374u;
    if(!fatal||InterlockedIncrement(&notes)>3)return EXCEPTION_CONTINUE_SEARCH;
    const HANDLE file=CreateFileA("FF8_geometry.log",FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return EXCEPTION_CONTINUE_SEARCH;
    char line[320],at[160];
    where(at,sizeof(at),e->ExceptionRecord->ExceptionAddress);
    const CONTEXT& c=*e->ContextRecord;
    snprintf(line,sizeof(line),"crash note: exception %08lx at %s, thread %lu",code,at,GetCurrentThreadId());write(file,line);
    if((code==EXCEPTION_ACCESS_VIOLATION||code==EXCEPTION_IN_PAGE_ERROR)&&e->ExceptionRecord->NumberParameters>=2){
        const auto kind=e->ExceptionRecord->ExceptionInformation[0];
        snprintf(line,sizeof(line),", %s address %08lx",kind==1?"writing":kind==8?"executing":"reading",
                 static_cast<unsigned long>(e->ExceptionRecord->ExceptionInformation[1]));write(file,line);
    }
    snprintf(line,sizeof(line),"\ncrash note: eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx\n",
             c.Eax,c.Ebx,c.Ecx,c.Edx,c.Esi,c.Edi,c.Ebp,c.Esp);write(file,line);
    // Code addresses left on the stack, nearest first: the callers, give or take stale entries.
    if(code!=EXCEPTION_STACK_OVERFLOW){
        const DWORD* stack=reinterpret_cast<const DWORD*>(c.Esp&~3u);int found=0;
        MEMORY_BASIC_INFORMATION span{};
        if(VirtualQuery(stack,&span,sizeof(span))&&span.State==MEM_COMMIT&&!(span.Protect&(PAGE_GUARD|PAGE_NOACCESS))){
            const DWORD* end=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(span.BaseAddress)+span.RegionSize);
            if(end-stack>1024)end=stack+1024;
            for(const DWORD* p=stack;p<end&&found<28;++p){
                MEMORY_BASIC_INFORMATION code_span{};
                if(*p<0x10000||!VirtualQuery(reinterpret_cast<const void*>(*p),&code_span,sizeof(code_span))||code_span.Type!=MEM_IMAGE||
                   code_span.State!=MEM_COMMIT||!(code_span.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))continue;
                where(at,sizeof(at),reinterpret_cast<const void*>(*p));
                snprintf(line,sizeof(line),"crash note: stack +%03x %s\n",unsigned((p-stack)*4),at);write(file,line);++found;
            }
        }
    }
    CloseHandle(file);
    return EXCEPTION_CONTINUE_SEARCH;
}
// First in line, from the moment the mod is loaded.
static const void* const installed=AddVectoredExceptionHandler(1,note);
}

#if defined(GEO_STEAM_DECK) && defined(GEO_NATIVE_CAPTURE)
// On the Deck there is no browser to show a form in Game Mode: the report goes straight from the
// game. It carries the build, this session's log and, when there is one, the previous session's.
namespace direct {
enum State { idle, sending, sent, failed };
static std::atomic<int> state{idle};
static const wchar_t* note(){
    switch(state.load(std::memory_order_acquire)){
    case sending:return L"Sending…";
    case sent:return L"Sent";
    case failed:return L"Not sent";
    default:return nullptr;
    }
}
static void set(State next){state.store(next,std::memory_order_release);mod_update::revision.fetch_add(1,std::memory_order_release);}
static std::string json(const std::string& text){
    std::string out;out.reserve(text.size()+text.size()/8);
    char code[8];
    for(const unsigned char c:text){
        if(c=='"')out+="\\\"";else if(c=='\\')out+="\\\\";else if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else if(c=='\t')out+="\\t";
        else if(c<32){snprintf(code,sizeof(code),"\\u%04x",c);out+=code;}
        else if(c<128)out+=static_cast<char>(c);
        else out+='?';       // the logs are ASCII; anything else would have to be valid UTF-8 for the server
    }
    return out;
}
static bool post(const std::string& body){
    wchar_t address[512]{};
    GetPrivateProfileStringW(L"Support",L"ReportURL",default_endpoint,address,512,retro_ini_path.c_str());
    URL_COMPONENTS parts{};parts.dwStructSize=sizeof(parts);
    wchar_t host[256]{},path[512]{};
    parts.lpszHostName=host;parts.dwHostNameLength=255;parts.lpszUrlPath=path;parts.dwUrlPathLength=511;
    if(!WinHttpCrackUrl(address,0,0,&parts))return false;
    const bool secure=parts.nScheme==INTERNET_SCHEME_HTTPS;
#ifndef GEO_QA_FULL
    if(!secure)return false;      // test builds may post to a local plain server
#endif
    mod_update::HttpHandle session(WinHttpOpen(L"FF8-Reborn-Report/1",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.h||!WinHttpSetTimeouts(session.h,5000,8000,15000,20000))return false;
    mod_update::HttpHandle server(WinHttpConnect(session.h,host,parts.nPort,0));
    if(!server.h)return false;
    mod_update::HttpHandle request(WinHttpOpenRequest(server.h,L"POST",path,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,secure?WINHTTP_FLAG_SECURE:0));
    if(!request.h)return false;
    DWORD redirects=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects))||
       !WinHttpSendRequest(request.h,L"Content-Type: application/json\r\n",DWORD(-1),const_cast<char*>(body.data()),DWORD(body.size()),DWORD(body.size()),0)||
       !WinHttpReceiveResponse(request.h,nullptr))return false;
    DWORD status_code=0,size=sizeof(status_code);
    return WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status_code,&size,WINHTTP_NO_HEADER_INDEX)&&status_code==202;
}
static std::string report(const char* category,const char* session,const std::string& log_text,const char* description){
    return std::string("{\"category\":\"")+category+"\",\"session\":\""+session+"\",\"build\":\""+update_version::channel+" "+update_version::tag+
        "\",\"name\":\"\",\"email\":\"\",\"description\":\""+description+"\",\"log\":\""+json(log_text)+"\"}";
}
static DWORD WINAPI work(void*){
    bool ok=false;
    try{
        // The previous session first: it is the one that closed by itself, if any did.
        const std::string previous=snapshot("FF8_geometry.previous.log"),current=snapshot("FF8_geometry.log");
        const bool crashed=previous.find("crash note:")!=std::string::npos;
        if(!previous.empty())ok=post(report(crashed?"crash":"other","previous",previous,
            crashed?"Sent from the Steam Deck menu. The previous session ended with a crash note.":"Sent from the Steam Deck menu: previous session."));
        if(!current.empty())ok=post(report("other","current",current,"Sent from the Steam Deck menu: this session."))||ok;
    }catch(...){ok=false;}
    if(FILE* f=fopen("FF8_geometry.log","a")){fputs(ok?"report: sent from the menu\n":"report: could not be sent\n",f);fclose(f);}
    set(ok?sent:failed);
    return 0;
}
static void open(){
#ifdef GEO_QA_FULL
    // Test builds only: a deliberate fault, to check the crash note.
    if(GetFileAttributesA("FF8_geometry_crash_test.enabled")!=INVALID_FILE_ATTRIBUTES){volatile int* nowhere=reinterpret_cast<int*>(8);*nowhere=1;}
#endif
    int expected=state.load(std::memory_order_acquire);
    if(expected==sending||!state.compare_exchange_strong(expected,sending))return;
    mod_update::revision.fetch_add(1,std::memory_order_release);
    const HANDLE worker=CreateThread(nullptr,0,work,nullptr,0,nullptr);
    if(worker)CloseHandle(worker);else set(failed);
}
static const bool wired=(retro_panel::report_note=note,true);
}
static void open(){direct::open();}
#else
static void open(){
    if(!launch())MessageBoxW(nullptr,menu_locale::text(L"Could not open the report form."),L"FF8 Reborn",MB_OK|MB_ICONERROR);
}
#endif
}
