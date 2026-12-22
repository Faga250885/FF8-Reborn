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
static void open(){
    if(!launch())MessageBoxW(nullptr,menu_locale::text(L"Could not open the report form."),L"FF8 Reborn",MB_OK|MB_ICONERROR);
}
}
