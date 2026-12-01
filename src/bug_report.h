#pragma once

namespace bug_report {
// Public submission alias provided by FormSubmit for the project's mailbox.
static constexpr wchar_t default_endpoint[]=L"https://formsubmit.co/119a7620e2b3886b97b38fbfde22271f";
// Keep the session header (build and engine) even if the log is unusually long.
static std::string snapshot(const char* path){
    std::unique_ptr<FILE,decltype(&fclose)> file(fopen(path,"rb"),fclose);
    if(!file||_fseeki64(file.get(),0,SEEK_END))return {};
    const auto size=_ftelli64(file.get());
    if(size<=0||_fseeki64(file.get(),0,SEEK_SET))return {};
    constexpr size_t limit=48*1024, header=2048;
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
    wchar_t address[512]{};
    GetPrivateProfileStringW(L"Support",L"ReportURL",default_endpoint,address,512,retro_ini_path.c_str());
    char endpoint[2048]{};
    WideCharToMultiByte(CP_UTF8,0,address,-1,endpoint,sizeof(endpoint),nullptr,nullptr);
    std::string html="<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>";
    const auto field=[&](const char* id,const std::string& value){
        html+="<textarea hidden id=";html+=id;html+=">";html+=escaped(value);html+="</textarea>";
    };
    field("current",snapshot("FF8_geometry.log"));
    field("previous",snapshot("FF8_geometry.previous.log"));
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
