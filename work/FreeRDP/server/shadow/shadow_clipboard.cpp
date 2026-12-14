// WinHomeDesk RDP clipboard bridge. Apache-2.0.
// Clipboard/OLE work runs on a dedicated STA. Channel callbacks never call OLE.
#include <freerdp/config.h>
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>
#include <freerdp/server/shadow.h>
#include <freerdp/server/cliprdr.h>
#include <freerdp/channels/cliprdr.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>
#include <string>
#include <map>
#include <set>
#include <cstdio>
#include "shadow_clipboard_image.h"
#include "shadow_clipboard_normalize.h"

namespace whdclip {
constexpr UINT APPLY = WM_APP + 71;
constexpr UINT RETRY = WM_APP + 72;
constexpr size_t MAX_TEXT = 16 * 1024 * 1024, MAX_FILES = 4096, CHUNK = 1024 * 1024;
struct File {
    FILEDESCRIPTORW descriptor{};
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};
struct Snapshot { std::vector<BYTE> text; std::vector<std::shared_ptr<File>> files; Images images; };
struct FileLease;
struct Formats { UINT32 text=0, files=0; UINT64 generation=0; DWORD sequence=0; std::shared_ptr<FileLease> lease; std::map<UINT,UINT> images; bool deferredText=false; };
static bool cellFormat(const char* name) {
    if(!name)return false;
    for(const char* tag:{"Biff12","Biff8","Biff5","Biff4","Biff3","Biff","XML Spreadsheet","XML Spreadsheet 2003","Sylk","CSV"})
        if(!_stricmp(name,tag))return true;
    return false;
}
// Inspect names only. Asking Excel to render a preview can be expensive.
static bool localCells() {
    for(UINT id=EnumClipboardFormats(0);id;id=EnumClipboardFormats(id)){
        char name[128]{};
        if(id>=0xc000&&GetClipboardFormatNameA(id,name,sizeof(name))&&cellFormat(name))return true;
    }
    return false;
}
struct State {
    CliprdrServerContext* channel=nullptr;
    std::mutex send, data;
    std::atomic<bool> requesting{false};
    UINT32 leaseSerial=0;
    HANDLE stopped=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE reply=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HWND window=nullptr;
    HANDLE thread=nullptr;
    std::atomic<bool> active{false}, poisoned{false};
    std::atomic<UINT64> generation{0}, pendingOffer{0};
    DWORD responseTimeout=15000;
    UINT descriptor=RegisterClipboardFormatW(CFSTR_FILEDESCRIPTORW);
    UINT contents=RegisterClipboardFormatW(CFSTR_FILECONTENTS);
    UINT effect=RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
    UINT png=RegisterClipboardFormatW(L"PNG");
    size_t responseLimit=MAX_TEXT;
    UINT32 serial=0, expectedStream=0;
    int pending=0;
    bool responseOK=false;
    std::vector<BYTE> response;
    std::shared_ptr<Snapshot> local=std::make_shared<Snapshot>();
    std::map<UINT32,std::shared_ptr<Snapshot>> locked;
    ~State(){CloseHandle(stopped);CloseHandle(reply);CloseHandle(ready);}
};
struct Bridge { std::shared_ptr<State> state; };
static State& state(CliprdrServerContext* c){return *static_cast<Bridge*>(c->custom)->state;}
static void log(const char* status) { fprintf(stderr,"WinHomeDesk CLIPBOARD %s\n",status);fflush(stderr); }

// Keep the peer's file selection alive from descriptor retrieval until the
// OLE data object and all streams have been released. No lock on legacy peers.
struct FileLease {
    std::shared_ptr<State> s; UINT32 id=0;
    explicit FileLease(std::shared_ptr<State> state):s(state){}
    ~FileLease(){
        std::lock_guard<std::mutex> guard(s->send);
        if(id&&s->channel&&s->active){CLIPRDR_UNLOCK_CLIPBOARD_DATA q{};q.common.msgType=CB_UNLOCK_CLIPDATA;q.clipDataId=id;
            UINT rc=s->channel->ServerUnlockClipboardData(s->channel,&q);
            fprintf(stderr,"WinHomeDesk CLIPBOARD file-unlock id=%u send=%u\n",id,rc);fflush(stderr);}
    }
};
static bool lockFiles(const std::shared_ptr<State>& s,Formats& f){
    if(f.lease)return true;
    auto lease=std::make_shared<FileLease>(s);
    {std::lock_guard<std::mutex> guard(s->send);
     if(!s->channel||!s->active||f.generation!=s->generation)return false;
     if(!s->channel->canLockClipData)return true;
     if(!s->channel->ServerLockClipboardData||!s->channel->ServerUnlockClipboardData)return false;
     UINT32 id=++s->leaseSerial;if(!id)id=++s->leaseSerial;
     CLIPRDR_LOCK_CLIPBOARD_DATA q{};q.common.msgType=CB_LOCK_CLIPDATA;q.clipDataId=id;
     UINT rc=s->channel->ServerLockClipboardData(s->channel,&q);
     fprintf(stderr,"WinHomeDesk CLIPBOARD file-lock id=%u send=%u\n",id,rc);fflush(stderr);
     if(rc)return false;lease->id=id;}
    f.lease=std::move(lease);return true;
}
static DWORD waitReply(const std::shared_ptr<State>& s){
    HANDLE handles[]={s->stopped,s->reply};DWORD index=0;
    // Read is called through Explorer's OLE proxy in an STA. Keep COM calls
    // serviceable during the wait; never dispatch arbitrary application messages.
    HRESULT hr=CoWaitForMultipleHandles(0,s->responseTimeout,2,handles,&index);
    if(hr==S_OK)return WAIT_OBJECT_0+index;
    if(hr==RPC_S_CALLPENDING)return WAIT_TIMEOUT;
    if(hr==CO_E_NOTINITIALIZED)return WaitForMultipleObjects(2,handles,FALSE,s->responseTimeout);
    fprintf(stderr,"WinHomeDesk CLIPBOARD wait-failed hr=0x%08lx\n",(unsigned long)hr);fflush(stderr);return WAIT_FAILED;
}
struct RequestGuard {
    std::atomic<bool>& busy; bool acquired;
    explicit RequestGuard(std::atomic<bool>& value):busy(value),acquired(!value.exchange(true)){}
    ~RequestGuard(){if(acquired)busy=false;}
};

// File names received over the wire are relative names, never paths to local files.
static bool safeName(const wchar_t* raw, size_t max) {
    size_t n=0;while(n<max && raw[n])++n;
    if(!n || n==max || raw[0]==L'\\' || raw[0]==L'/')return false;
    std::wstring name(raw,n);size_t pos=0;
    while(pos<name.size()) {
        size_t end=name.find(L'\\',pos);if(end==std::wstring::npos)end=name.size();
        std::wstring part=name.substr(pos,end-pos);
        if(part.empty()||part==L"."||part==L".."||part.back()==L'.'||part.back()==L' ')return false;
        for(wchar_t ch:part)if(ch<32 || wcschr(L"/:*?\"<>|",ch))return false;
        std::wstring base=part.substr(0,part.find(L'.'));for(auto& ch:base)ch=towupper(ch);
        if(base==L"CON"||base==L"PRN"||base==L"AUX"||base==L"NUL"||
           (base.size()==4&&(base.substr(0,3)==L"COM"||base.substr(0,3)==L"LPT")&&base[3]>=L'0'&&base[3]<=L'9'))return false;
        if(end==name.size())return true;
        pos=end+1;if(pos==name.size())return false;
    }
    return false;
}
// Copy only the terminated text, never unused bytes in a clipboard allocation.
static std::vector<BYTE> readText(HGLOBAL handle) {
    std::vector<BYTE> result;size_t size=handle?GlobalSize(handle):0;
    if(size<2||size>MAX_TEXT)return result;
    auto* text=static_cast<const wchar_t*>(GlobalLock(handle));if(!text)return result;
    size_t count=0;while(count<size/2&&text[count])++count;
    if(count*2+2<=MAX_TEXT){result.resize(count*2+2,0);memcpy(result.data(),text,count*2);}
    GlobalUnlock(handle);return result;
}
static bool addFile(Snapshot& snap,const std::wstring& path,const std::wstring& relative,unsigned depth,HANDLE stop=nullptr) {
    if(stop&&WaitForSingleObject(stop,0)==WAIT_OBJECT_0)return false;
    if(depth>32||snap.files.size()>=MAX_FILES||!safeName(relative.c_str(),relative.size()+1)||relative.size()>=MAX_PATH)return false;
    auto f=std::make_shared<File>();
    f->handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f->handle==INVALID_HANDLE_VALUE)return false;
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(f->handle,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    auto& d=f->descriptor;d.dwFlags=FD_ATTRIBUTES|FD_FILESIZE|FD_WRITESTIME|FD_UNICODE;
    d.dwFileAttributes=info.dwFileAttributes;d.nFileSizeHigh=info.nFileSizeHigh;d.nFileSizeLow=info.nFileSizeLow;
    d.ftLastWriteTime=info.ftLastWriteTime;wcscpy_s(d.cFileName,relative.c_str());snap.files.push_back(f);
    if(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) {
        WIN32_FIND_DATAW entry{};HANDLE find=FindFirstFileW((path+L"\\*").c_str(),&entry);
        if(find==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
        bool ok=true;
        do { if(!wcscmp(entry.cFileName,L".")||!wcscmp(entry.cFileName,L".."))continue;
            if(!addFile(snap,path+L"\\"+entry.cFileName,relative+L"\\"+entry.cFileName,depth+1,stop)){ok=false;break;}
        }while(FindNextFileW(find,&entry));
        if(ok && GetLastError()!=ERROR_NO_MORE_FILES)ok=false;
        FindClose(find);return ok;
    }
    return true;
}
static std::vector<BYTE> descriptors(const Snapshot& snap) {
    std::vector<BYTE> bytes(4+snap.files.size()*sizeof(FILEDESCRIPTORW));
    UINT32 count=(UINT32)snap.files.size();memcpy(bytes.data(),&count,4);
    for(size_t i=0;i<snap.files.size();++i)memcpy(bytes.data()+4+i*sizeof(FILEDESCRIPTORW),&snap.files[i]->descriptor,sizeof(FILEDESCRIPTORW));
    return bytes;
}
static bool validDescriptors(const std::vector<BYTE>& bytes) {
    if(bytes.size()<4)return false;UINT32 count=0;memcpy(&count,bytes.data(),4);
    if(!count||count>MAX_FILES||bytes.size()!=4+count*sizeof(FILEDESCRIPTORW))return false;
    std::set<std::wstring> names;
    for(UINT32 i=0;i<count;++i) {
        FILEDESCRIPTORW d{};memcpy(&d,bytes.data()+4+i*sizeof(d),sizeof(d));
        if(!safeName(d.cFileName,MAX_PATH)||((d.dwFlags&FD_ATTRIBUTES)&&(d.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)))return false;
        std::wstring name=d.cFileName;for(auto& ch:name)ch=towlower(ch);
        if(!names.insert(name).second)return false;
    }
    return true;
}
static bool fetch(const std::shared_ptr<State>& s,UINT64 generation,UINT format,UINT index,
                  UINT64 offset,UINT amount,std::vector<BYTE>& result,UINT fileFlags=FILECONTENTS_RANGE,const std::shared_ptr<FileLease>& lease={},size_t limit=MAX_TEXT) {
    RequestGuard single(s->requesting);
    if(!single.acquired){log("request-busy; paste again");return false;}
    if((format&&s->poisoned)||!s->active||generation!=s->generation){log("request-rejected stale/disconnected or waiting for late format reply");return false;}
    ResetEvent(s->reply);
    {std::lock_guard<std::mutex> lock(s->data);s->pending=format?1:2;s->expectedStream=++s->serial;s->response.clear();s->responseOK=false;s->responseLimit=std::min(limit,MAX_IMAGE);}
    UINT rc=ERROR_OPERATION_ABORTED;
    { std::lock_guard<std::mutex> lock(s->send);
      if(s->channel && WaitForSingleObject(s->stopped,0)!=WAIT_OBJECT_0) {
        if(format){CLIPRDR_FORMAT_DATA_REQUEST q{};q.common.msgType=CB_FORMAT_DATA_REQUEST;q.requestedFormatId=format;rc=s->channel->ServerFormatDataRequest(s->channel,&q);}
        else {CLIPRDR_FILE_CONTENTS_REQUEST q{};q.common.msgType=CB_FILECONTENTS_REQUEST;q.streamId=s->expectedStream;q.listIndex=index;
            q.dwFlags=fileFlags;q.nPositionLow=(UINT32)offset;q.nPositionHigh=(UINT32)(offset>>32);q.cbRequested=amount;q.haveClipDataId=lease&&lease->id;q.clipDataId=lease?lease->id:0;
            rc=s->channel->ServerFileContentsRequest(s->channel,&q);}
      }
    }
    if(format) {fprintf(stderr,"WinHomeDesk CLIPBOARD request format=%u send=%u\n",format,rc);fflush(stderr);}
    else if(offset==0||rc!=0){fprintf(stderr,"WinHomeDesk CLIPBOARD file-request index=%u kind=%s stream=%u offset=%llu bytes=%u send=%u\n",index,fileFlags==FILECONTENTS_SIZE?"size":"range",s->expectedStream,(unsigned long long)offset,amount,rc);fflush(stderr);}
    DWORD wait=rc==0?waitReply(s):WAIT_FAILED;
    std::lock_guard<std::mutex> lock(s->data);s->pending=0;
    // A reply can arrive exactly as the timeout expires, before this lock.
    if(wait==WAIT_TIMEOUT&&WaitForSingleObject(s->reply,0)==WAIT_OBJECT_0)wait=WAIT_OBJECT_0+1;
    if(wait==WAIT_TIMEOUT){if(format)s->poisoned=true;log(format?"format-timeout; waiting for late response, reconnect if it persists":"file-timeout; other clipboard requests remain enabled");}
    if(wait!=WAIT_OBJECT_0+1||!s->responseOK||generation!=s->generation) {fprintf(stderr,"WinHomeDesk CLIPBOARD request-failed kind=%s wait=%lu response=%u stale=%u\n",format?"format":"file",(unsigned long)wait,s->responseOK?1u:0u,generation!=s->generation?1u:0u);fflush(stderr);return false;}
    result.swap(s->response);if(format){fprintf(stderr,"WinHomeDesk CLIPBOARD received format=%u bytes=%zu\n",format,result.size());fflush(stderr);}return true;
}
class RemoteStream final:public IStream {
    std::atomic<ULONG> refs{1};std::shared_ptr<State> s;UINT64 generation,pos=0,size;UINT index;std::shared_ptr<FileLease> lease;
public:
    RemoteStream(std::shared_ptr<State> state,UINT64 gen,UINT ix,UINT64 length,std::shared_ptr<FileLease> lock={}):s(state),generation(gen),size(length),index(ix),lease(std::move(lock)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {if(!out)return E_POINTER;*out=nullptr;if(iid==IID_IUnknown||iid==IID_ISequentialStream||iid==IID_IStream){*out=this;AddRef();return S_OK;}return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE Read(void* out,ULONG count,ULONG* got) override {
        if(got)*got=0;if(count&&!out)return STG_E_INVALIDPOINTER;ULONG total=0;
        while(total<count&&pos<size) {
            UINT want=(UINT)std::min<UINT64>(std::min<size_t>(count-total,CHUNK),size-pos);std::vector<BYTE> bytes;
            if(!fetch(s,generation,0,index,pos,want,bytes,FILECONTENTS_RANGE,lease)||bytes.empty()||bytes.size()>want){fprintf(stderr,"WinHomeDesk CLIPBOARD file-read-failed index=%u offset=%llu requested=%u received=%zu\n",index,(unsigned long long)pos,want,bytes.size());fflush(stderr);return STG_E_READFAULT;}
            memcpy(static_cast<BYTE*>(out)+total,bytes.data(),bytes.size());pos+=bytes.size();total+=(ULONG)bytes.size();if(got)*got=total;
        }
        return total==count?S_OK:S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER move,DWORD origin,ULARGE_INTEGER* result) override {
        UINT64 base=origin==STREAM_SEEK_SET?0:origin==STREAM_SEEK_CUR?pos:origin==STREAM_SEEK_END?size:UINT64_MAX;
        if(base==UINT64_MAX||(move.QuadPart<0 && UINT64(-(move.QuadPart+1))+1>base)||
           (move.QuadPart>=0 && UINT64(move.QuadPart)>UINT64_MAX-base))return STG_E_INVALIDFUNCTION;
        pos=base+move.QuadPart;if(result)result->QuadPart=pos;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG* stat,DWORD) override{if(!stat)return E_POINTER;*stat={};stat->type=STGTY_STREAM;stat->cbSize.QuadPart=size;stat->grfMode=STGM_READ;return S_OK;}
    HRESULT STDMETHODCALLTYPE Clone(IStream** out) override {if(!out)return E_POINTER;auto* other=new RemoteStream(s,generation,index,size,lease);other->pos=pos;*out=other;return S_OK;}
    HRESULT STDMETHODCALLTYPE CopyTo(IStream* dest,ULARGE_INTEGER count,ULARGE_INTEGER* read,ULARGE_INTEGER* written) override {
        if(read)read->QuadPart=0;if(written)written->QuadPart=0;if(!dest)return E_POINTER;
        std::vector<BYTE> buffer(CHUNK);UINT64 total=0;
        while(total<count.QuadPart) {ULONG got=0,put=0;HRESULT hr=Read(buffer.data(),(ULONG)std::min<UINT64>(CHUNK,count.QuadPart-total),&got);
            if(FAILED(hr))return hr;if(!got)return S_FALSE;hr=dest->Write(buffer.data(),got,&put);if(FAILED(hr))return hr;
            total+=got;if(read)read->QuadPart=total;if(written)written->QuadPart+=put;if(put!=got)return STG_E_WRITEFAULT;
        }return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(const void*,ULONG,ULONG*)override{return STG_E_ACCESSDENIED;}
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER)override{return STG_E_ACCESSDENIED;}
    HRESULT STDMETHODCALLTYPE Commit(DWORD)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE Revert()override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD)override{return STG_E_INVALIDFUNCTION;}
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD)override{return STG_E_INVALIDFUNCTION;}
};
static HRESULT globalMedium(const void* bytes,size_t length,STGMEDIUM* medium) {
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,length?length:1);if(!h)return E_OUTOFMEMORY;
    void* ptr=GlobalLock(h);if(!ptr){GlobalFree(h);return E_OUTOFMEMORY;}if(length)memcpy(ptr,bytes,length);GlobalUnlock(h);
    medium->tymed=TYMED_HGLOBAL;medium->u.hGlobal=h;medium->pUnkForRelease=nullptr;return S_OK;
}
class RemoteData final:public IDataObject {
    std::atomic<ULONG> refs{1};std::shared_ptr<State> s;Formats formats;std::vector<BYTE> fileList,textData;Images imageData;
    std::atomic<unsigned> imageReads{0};
public:
    RemoteData(std::shared_ptr<State> state,Formats f,std::vector<BYTE> text={},std::vector<BYTE> files={},Images images={}):s(state),formats(f),fileList(std::move(files)),textData(std::move(text)),imageData(std::move(images)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override {if(!out)return E_POINTER;*out=nullptr;if(iid==IID_IUnknown||iid==IID_IDataObject){*out=this;AddRef();return S_OK;}return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* f)override {
        if(!f)return E_POINTER;if(f->dwAspect!=DVASPECT_CONTENT)return DV_E_DVASPECT;
        if(imageData.count(f->cfFormat))return (f->tymed&TYMED_HGLOBAL)&&f->lindex==-1?S_OK:DV_E_FORMATETC;
        if(f->cfFormat==s->contents&&formats.files)return(f->tymed&TYMED_ISTREAM)&&f->lindex>=-1?S_OK:DV_E_FORMATETC;
        if((f->cfFormat==CF_UNICODETEXT&&formats.text)||(formats.files&&(f->cfFormat==s->descriptor||f->cfFormat==s->effect)))return(f->tymed&TYMED_HGLOBAL)?S_OK:DV_E_TYMED;
        return DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* f,STGMEDIUM* medium)override {
        if(!medium)return E_POINTER;*medium={};HRESULT hr=QueryGetData(f);
        if(f&&!imageData.empty()&&imageReads.fetch_add(1)<8){fprintf(stderr,"WinHomeDesk CLIPBOARD image-render format=%u medium=%lu index=%ld query=0x%08lx\n",f->cfFormat,(unsigned long)f->tymed,(long)f->lindex,(unsigned long)hr);fflush(stderr);}
        if(FAILED(hr))return hr;
        if(!s->active)return DV_E_FORMATETC;
        auto image=imageData.find(f->cfFormat);
        if(image!=imageData.end())return globalMedium(image->second->data(),image->second->size(),medium);
        // Cached text is an immutable snapshot. A new format notification must
        // not break readers still holding this object (including another RDP peer).
        if(f->cfFormat==CF_UNICODETEXT){
            if(textData.empty()){
                std::vector<BYTE> value;
                if(!fetch(s,formats.generation,formats.text,0,0,0,value)||value.size()%2||
                   formats.generation!=s->generation||!s->active)return E_FAIL;
                size_t end=0;
                while(end<value.size()&&(value[end]||value[end+1]))end+=2;
                if(end==value.size())return E_FAIL;
                value.resize(end+2);
                textData=std::move(value);
                if(formats.deferredText)log("Unicode text rendered on demand");
            }
            if(textData.size()<2||textData.size()%2||textData[textData.size()-1]||textData[textData.size()-2])return E_FAIL;return globalMedium(textData.data(),textData.size(),medium);}
        if(formats.generation!=s->generation)return DV_E_FORMATETC;
        if(f->cfFormat==s->effect){DWORD effect=DROPEFFECT_COPY;return globalMedium(&effect,4,medium);}
        if(fileList.empty()){if(!fetch(s,formats.generation,formats.files,0,0,0,fileList)||!validDescriptors(fileList)){fileList.clear();return E_FAIL;}}
        if(f->cfFormat==s->descriptor)return globalMedium(fileList.data(),fileList.size(),medium);
        UINT32 count=0;memcpy(&count,fileList.data(),4);if(f->lindex<0||(UINT32)f->lindex>=count)return DV_E_LINDEX;
        FILEDESCRIPTORW d{};memcpy(&d,fileList.data()+4+f->lindex*sizeof(d),sizeof(d));
        const bool directory=(d.dwFlags&FD_ATTRIBUTES)&&(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY);
        UINT64 size=directory?0:((UINT64)d.nFileSizeHigh<<32)|d.nFileSizeLow;
        // FILEDESCRIPTOR fields are optional. A missing FD_FILESIZE requires
        // a protocol size query, not rejection of a valid Explorer file.
        if(!directory&&!(d.dwFlags&FD_FILESIZE)){
            std::vector<BYTE> bytes;
            if(!fetch(s,formats.generation,0,(UINT)f->lindex,0,8,bytes,FILECONTENTS_SIZE,formats.lease)||bytes.size()!=8){log("file-size unavailable or malformed");return STG_E_READFAULT;}
            memcpy(&size,bytes.data(),8);
        }
        fprintf(stderr,"WinHomeDesk CLIPBOARD file-open index=%ld flags=0x%08lx size=%llu directory=%u\n",(long)f->lindex,(unsigned long)d.dwFlags,(unsigned long long)size,directory?1u:0u);fflush(stderr);
        medium->tymed=TYMED_ISTREAM;medium->u.pstm=new RemoteStream(s,formats.generation,(UINT)f->lindex,size,formats.lease);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction,IEnumFORMATETC** out)override {
        if(!out)return E_POINTER;*out=nullptr;if(direction!=DATADIR_GET)return E_NOTIMPL;
        FORMATETC list[7]{};UINT n=0;
        auto add=[&](UINT format,DWORD medium,LONG index){list[n++]={(CLIPFORMAT)format,nullptr,DVASPECT_CONTENT,index,medium};};
        if(formats.text)add(CF_UNICODETEXT,TYMED_HGLOBAL,-1);
        if(imageData.count(s->png))add(s->png,TYMED_HGLOBAL,-1);
        for(const auto& image:imageData)if(image.first!=s->png)add(image.first,TYMED_HGLOBAL,-1);
        if(formats.files){add(s->descriptor,TYMED_HGLOBAL,-1);add(s->contents,TYMED_ISTREAM,-1);add(s->effect,TYMED_HGLOBAL,-1);}
        return SHCreateStdEnumFmtEtc(n,list,out);
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*,STGMEDIUM*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*,FORMATETC* out)override{if(out)out->ptd=nullptr;return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*,STGMEDIUM*,BOOL)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*,DWORD,IAdviseSink*,DWORD*)override{return OLE_E_ADVISENOTSUPPORTED;}
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD)override{return OLE_E_ADVISENOTSUPPORTED;}
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**)override{return OLE_E_ADVISENOTSUPPORTED;}
};
// Resolve small format data BEFORE publishing a delayed-rendering OLE object.
// Preload ordinary copies. Mixed spreadsheet offers use delayed rendering.
static bool prepare(const std::shared_ptr<State>& s,Formats& f,std::vector<BYTE>& text,std::vector<BYTE>& files,Images* images=nullptr) {
    if(f.deferredText){text.clear();files.clear();if(images)images->clear();return true;}
    bool offered=f.text||f.files||!f.images.empty();
    if(f.text&&(!fetch(s,f.generation,f.text,0,0,0,text)||text.size()<2||text.size()%2||text[text.size()-1]||text[text.size()-2])){f.text=0;text.clear();}
    if(f.files&&(!lockFiles(s,f)||!fetch(s,f.generation,f.files,0,0,0,files)||!validDescriptors(files))){f.files=0;files.clear();f.lease.reset();}
    if(images){
        images->clear();size_t total=0;
        for(auto i=f.images.begin();i!=f.images.end();){
            std::vector<BYTE> bytes;size_t length=0;
            if(fetch(s,f.generation,i->second,0,0,0,bytes,FILECONTENTS_RANGE,{},MAX_IMAGE))length=imageLength(i->first,s->png,bytes.data(),bytes.size());
            if(!length||length>MAX_IMAGES-total){log("image rejected (unsupported, invalid, oversized or unavailable)");i=f.images.erase(i);continue;}
            bytes.resize(length);total+=length;(*images)[i->first]=std::make_shared<const std::vector<BYTE>>(std::move(bytes));++i;
        }
    }
    return !offered||f.text||f.files||(images&&!images->empty());
}
struct Window {
    std::shared_ptr<State> s;IDataObject* remote=nullptr;DWORD sequence=0;bool applying=false;
    std::unique_ptr<Formats> incoming;
    std::vector<BYTE> text,files;
    Images images,originalImages;
    bool prepared=false;
    unsigned attempts=0;
    bool imageFlush=false;
    unsigned flushAttempts=0;
};
static void cancelImageFlush(Window& w){w.imageFlush=false;w.flushAttempts=0;KillTimer(w.s->window,3);}
static HRESULT publishNativeImages(Window& w){
    // Gather cached HGLOBALs before opening/emptying the clipboard. This path is
    // only called for image offers without files; it never requests file streams.
    struct Rendered {
        IEnumFORMATETC* formats=nullptr;STGMEDIUM data[4]{};UINT ids[4]{};unsigned count=0;
        ~Rendered(){if(formats)formats->Release();for(auto& m:data)if(m.tymed)ReleaseStgMedium(&m);}
    } rendered;
    HRESULT hr=w.remote->EnumFormatEtc(DATADIR_GET,&rendered.formats);if(FAILED(hr))return hr;
    FORMATETC f{};ULONG got=0;
    while((hr=rendered.formats->Next(1,&f,&got))==S_OK){
        if(f.ptd){CoTaskMemFree(f.ptd);return DV_E_FORMATETC;}
        if(rendered.count==4||f.tymed!=TYMED_HGLOBAL||
           (f.cfFormat!=w.s->png&&f.cfFormat!=CF_DIB&&f.cfFormat!=CF_DIBV5&&f.cfFormat!=CF_UNICODETEXT))return DV_E_FORMATETC;
        auto& m=rendered.data[rendered.count];hr=w.remote->GetData(&f,&m);if(FAILED(hr))return hr;
        if(m.tymed!=TYMED_HGLOBAL||!m.u.hGlobal||m.pUnkForRelease)return DV_E_TYMED;
        rendered.ids[rendered.count++]=f.cfFormat;
    }
    if(hr!=S_FALSE||!rendered.count)return E_FAIL;
    if(!OpenClipboard(w.s->window))return CLIPBRD_E_CANT_OPEN;
    // Recheck under the OS clipboard lock; never empty a newer user's copy.
    if(!w.s->active||GetClipboardSequenceNumber()!=w.sequence){CloseClipboard();return S_FALSE;}
    if(!EmptyClipboard()){CloseClipboard();return CLIPBRD_E_CANT_EMPTY;}
    hr=S_OK;
    for(unsigned i=0;i<rendered.count;++i){
        auto& m=rendered.data[i];
        if(!SetClipboardData(rendered.ids[i],m.u.hGlobal)){hr=CLIPBRD_E_CANT_SET;break;}
        // Windows now owns this allocation, including on a later partial failure.
        m={};
    }
    w.sequence=GetClipboardSequenceNumber(); // capture while still locked
    if(!CloseClipboard()&&SUCCEEDED(hr))hr=CLIPBRD_E_CANT_CLOSE;
    return hr;
}
static void materializeImages(Window& w){
    if(!w.imageFlush)return;
    // Never flush somebody else's newer copy. File objects never enter this path:
    // flushing their delayed streams would download whole files into memory.
    if(!w.s->active||!w.remote||GetClipboardSequenceNumber()!=w.sequence){cancelImageFlush(w);return;}
    w.applying=true;HRESULT hr=publishNativeImages(w);w.applying=false;
    if(hr==S_FALSE){cancelImageFlush(w);return;}
    if(SUCCEEDED(hr)){
        cancelImageFlush(w);
        log("image clipboard native-published (Windows-owned PNG/DIB ready)");
    }else if(++w.flushAttempts<20){
        SetTimer(w.s->window,3,100,nullptr);
        fprintf(stderr,"WinHomeDesk CLIPBOARD image materialize retry=%u hr=0x%08lx\n",w.flushAttempts,(unsigned long)hr);fflush(stderr);
    }else{
        fprintf(stderr,"WinHomeDesk CLIPBOARD image materialize failed after retries hr=0x%08lx\n",(unsigned long)hr);fflush(stderr);cancelImageFlush(w);
    }
}
static void advertise(Window& w) {
    auto s=w.s;if(!s->active||s->pendingOffer.load()!=0||w.applying)return;
    UINT64 generation=s->generation.load();
    if(w.remote&&OleIsCurrentClipboard(w.remote)==S_OK)return;
    DWORD sequence=GetClipboardSequenceNumber();if(sequence==w.sequence)return;
    if(!OpenClipboard(s->window)){SetTimer(s->window,1,100,nullptr);return;}
    // Native image publication replaces our OLE object. Windows may synthesize
    // additional formats after CloseClipboard, so sequence equality alone is
    // insufficient. Check ownership while locked, including sibling STA windows.
    HWND owner=GetClipboardOwner();DWORD ownerPid=0;
    if(owner)GetWindowThreadProcessId(owner,&ownerPid);
    if((owner&&(owner==s->window||ownerPid==GetCurrentProcessId()))||
       !s->active||s->pendingOffer.load()||generation!=s->generation){
        CloseClipboard();return;
    }
    auto snapshot=std::make_shared<Snapshot>();std::vector<std::wstring> paths;
    const bool cells=IsClipboardFormatAvailable(CF_UNICODETEXT)&&localCells();
    if(IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        snapshot->text=readText(GetClipboardData(CF_UNICODETEXT));
    }
    size_t imageBytes=0;
    if(!cells)for(UINT format:{s->png,UINT(CF_DIBV5),UINT(CF_DIB)})if(format&&IsClipboardFormatAvailable(format)){
        auto bytes=readImage(GetClipboardData(format),format,s->png);
        if(bytes&&bytes->size()<=MAX_IMAGES-imageBytes){imageBytes+=bytes->size();snapshot->images[format]=std::move(bytes);}
        else log("local image skipped (unsupported, invalid or oversized)");
    }
    if(IsClipboardFormatAvailable(CF_HDROP)) {
        HDROP drop=(HDROP)GetClipboardData(CF_HDROP);UINT count=drop?DragQueryFileW(drop,0xFFFFFFFF,nullptr,0):0;
        if(count<=MAX_FILES)for(UINT i=0;i<count;++i){UINT n=DragQueryFileW(drop,i,nullptr,0);if(n==0||n>32760)continue;std::vector<wchar_t> path(n+1);DragQueryFileW(drop,i,path.data(),n+1);paths.emplace_back(path.data());}
    }
    sequence=GetClipboardSequenceNumber(); // includes local delayed rendering
    CloseClipboard();
    for(const auto& path:paths){size_t last=path.find_last_of(L"\\/");if(!addFile(*snapshot,path,path.substr(last==std::wstring::npos?0:last+1),0,s->stopped)){snapshot->files.clear();log("file snapshot unavailable (limit, access or reparse point)");break;}}
    if(!snapshot->files.empty()&&!validDescriptors(descriptors(*snapshot))){snapshot->files.clear();log("file list has conflicting names");}
    if(sequence!=GetClipboardSequenceNumber()){SetTimer(s->window,1,100,nullptr);return;}
    if(!s->active||s->pendingOffer.load()||!s->generation.compare_exchange_strong(generation,generation+1))return;
    w.sequence=sequence;
    if(w.remote){w.remote->Release();w.remote=nullptr;}
    {std::lock_guard<std::mutex> lock(s->data);s->local=snapshot;}
    CLIPRDR_FORMAT formats[6]{};UINT n=0;
    if(!snapshot->text.empty())formats[n++].formatId=CF_UNICODETEXT;
    for(const auto& image:snapshot->images)formats[n++]={image.first,image.first==s->png?const_cast<char*>("PNG"):nullptr};
    std::lock_guard<std::mutex> lock(s->send);
    if(!s->channel||!s->active||s->pendingOffer.load()||s->generation!=generation+1)return;
    if(!snapshot->files.empty()&&s->channel->streamFileClipEnabled){formats[n++]={s->descriptor,const_cast<char*>("FileGroupDescriptorW")};formats[n++]={s->contents,const_cast<char*>("FileContents")};}
    if(!n)return;
    fprintf(stderr,"WinHomeDesk CLIPBOARD local text=%u files=%zu images=%zu image-bytes=%zu\n",snapshot->text.empty()?0u:1u,snapshot->files.size(),snapshot->images.size(),imageBytes);fflush(stderr);
    CLIPRDR_FORMAT_LIST list{};list.common.msgType=CB_FORMAT_LIST;list.numFormats=n;list.formats=formats;
    if(s->channel->ServerFormatList(s->channel,&list)!=0){w.sequence=sequence-1;SetTimer(s->window,1,100,nullptr);log("local announce failed; retry scheduled");}
}
static void discardIncoming(Window& w) {
    if(w.incoming){UINT64 expected=w.incoming->generation;w.s->pendingOffer.compare_exchange_strong(expected,0);}
    w.incoming.reset();w.text.clear();w.files.clear();w.images.clear();w.originalImages.clear();w.prepared=false;w.attempts=0;
    KillTimer(w.s->window,2);
}
static void applyIncoming(Window& w) {
    auto s=w.s;if(!w.incoming||w.applying)return;
    auto& f=*w.incoming;
    if(!f.text&&!f.files&&f.images.empty()){discardIncoming(w);return;}
    if(!s->active||f.generation!=s->generation){discardIncoming(w);return;}
    if(GetClipboardSequenceNumber()!=f.sequence){
        log("local copy changed while receiving; keeping newer clipboard");discardIncoming(w);advertise(w);return;
    }
    // Format replies carry no request ID. Never reuse a timed-out slot until
    // its late reply is drained. Local copies remain allowed during that wait.
    if(s->poisoned){UINT64 expected=f.generation;s->pendingOffer.compare_exchange_strong(expected,0);return;}
    s->pendingOffer=f.generation;
    if(!w.prepared){
        Formats attempt=f;
        if(!prepare(s,attempt,w.text,w.files,&w.images)){
            if(s->poisoned){UINT64 expected=f.generation;s->pendingOffer.compare_exchange_strong(expected,0);return;}
            if(++w.attempts<8){SetTimer(s->window,2,150,nullptr);return;}
            log("incoming offer unavailable after retries; clipboard preserved");discardIncoming(w);advertise(w);return;
        }
        // Keep the offered bytes for echo comparison. Normalization adds formats
        // and changes bytes; comparing only that output can erase Excel's original
        // rich clipboard when the same copy returns through another RDP session.
        w.originalImages=w.images;
        // Match the successful browser decode/re-copy path without a helper page.
        // Never transform or flush mixed file offers; their streams stay lazy.
        if(!attempt.files&&!w.images.empty()){
            UINT width=0,height=0;HRESULT hr=normalizeImages(w.images,s->png,width,height);
            if(SUCCEEDED(hr))fprintf(stderr,"WinHomeDesk CLIPBOARD image normalized PNG+DIB width=%u height=%u\n",width,height);
            else fprintf(stderr,"WinHomeDesk CLIPBOARD image normalize unavailable hr=0x%08lx; original formats retained\n",(unsigned long)hr);
            fflush(stderr);
        }
        f=std::move(attempt);w.prepared=true;
    }
    if(!s->active||f.generation!=s->generation){discardIncoming(w);return;}
    if(GetClipboardSequenceNumber()!=f.sequence){discardIncoming(w);advertise(w);return;}
    // Keep ownership for identical snapshots to avoid echoes across RDP sessions.
    bool identical=false;
    if(!f.deferredText&&(f.text||!w.images.empty())&&!f.files&&OpenClipboard(s->window)){
        if(GetClipboardSequenceNumber()==f.sequence){
            identical=!IsClipboardFormatAvailable(CF_HDROP)&&!IsClipboardFormatAvailable(s->descriptor);
            if(f.text)identical=identical&&IsClipboardFormatAvailable(CF_UNICODETEXT)&&(readText(GetClipboardData(CF_UNICODETEXT))==w.text);
            const auto sameImages=[&](const Images& expected){
                if(expected.empty())return w.images.empty();
                for(const auto& image:expected){
                    auto local=IsClipboardFormatAvailable(image.first)?readImage(GetClipboardData(image.first),image.first,s->png):nullptr;
                    if(!local||*local!=*image.second)return false;
                }
                return true;
            };
            if(identical&&!w.images.empty())identical=sameImages(w.originalImages)||sameImages(w.images);
            // GetClipboardData can render a delayed format and change the sequence.
            // While open, no other caller can replace the clipboard. Do not treat
            // our own rendering as a newer user copy and drop the incoming image.
            f.sequence=GetClipboardSequenceNumber();
        }
        CloseClipboard();
    }
    if(f.generation!=s->generation){discardIncoming(w);return;}
    if(GetClipboardSequenceNumber()!=f.sequence){discardIncoming(w);advertise(w);return;}
    if(identical){log(w.images.empty()?"identical text echo suppressed":"identical image/text echo suppressed");discardIncoming(w);return;}
    auto* object=new RemoteData(s,f,w.text,w.files,w.images);
    w.applying=true;HRESULT hr=OleSetClipboard(object);w.applying=false;
    if(SUCCEEDED(hr)){
        cancelImageFlush(w);
        if(w.remote)w.remote->Release();w.remote=object;w.sequence=GetClipboardSequenceNumber();
        if(!w.images.empty()&&!f.files){w.imageFlush=true;materializeImages(w);}
        else log(f.deferredText?"text deferred (no image request)":"incoming clipboard published (format data ready)");
        discardIncoming(w);
    }else{
        object->Release();
        if(++w.attempts<20){SetTimer(s->window,2,100,nullptr);log("publish busy; retry scheduled");}
        else{fprintf(stderr,"WinHomeDesk CLIPBOARD publish-failed after retries hr=0x%08lx\n",(unsigned long)hr);fflush(stderr);discardIncoming(w);advertise(w);}
    }
}
static LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    auto* w=(Window*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    if(msg==WM_NCCREATE){w=(Window*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)w);}
    if(!w)return DefWindowProcW(hwnd,msg,wp,lp);
    if(msg==WM_TIMER&&wp==3){KillTimer(hwnd,3);materializeImages(*w);return 0;}
    if(msg==RETRY||(msg==WM_TIMER&&wp==2)){KillTimer(hwnd,2);applyIncoming(*w);return 0;}
    if(msg==WM_CLIPBOARDUPDATE||(msg==WM_TIMER&&wp==1)){KillTimer(hwnd,1);advertise(*w);return 0;}
    if(msg==APPLY){
        std::unique_ptr<Formats> f((Formats*)lp);auto s=w->s;
        if(!s->active||f->generation!=s->generation)return 0;
        discardIncoming(*w);w->incoming=std::move(f);applyIncoming(*w);
        return 0;
    }
    if(msg==WM_CLOSE){DestroyWindow(hwnd);return 0;}
    if(msg==WM_DESTROY){RemoveClipboardFormatListener(hwnd);PostQuitMessage(0);return 0;}
    return DefWindowProcW(hwnd,msg,wp,lp);
}
static DWORD WINAPI clipboardThread(void* arg) {
    auto s=*static_cast<std::shared_ptr<State>*>(arg);Window w{s};
    HRESULT hr=OleInitialize(nullptr);if(FAILED(hr)){SetEvent(s->ready);return 1;}
    WNDCLASSW cls{};cls.lpfnWndProc=windowProc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"WinHomeDeskClipboard037";
    RegisterClassW(&cls);s->window=CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,&w);
    w.sequence=GetClipboardSequenceNumber();
    if(s->window&&!AddClipboardFormatListener(s->window)){DestroyWindow(s->window);s->window=nullptr;}SetEvent(s->ready);
    MSG msg{};if(s->window&&WaitForSingleObject(s->stopped,0)==WAIT_OBJECT_0)DestroyWindow(s->window);
    if(s->window)while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    // Do not flush remote files on disconnect; pending streams fail through stopped.
    discardIncoming(w);
    cancelImageFlush(w);
    if(w.remote){if(OleIsCurrentClipboard(w.remote)==S_OK)OleSetClipboard(nullptr);w.remote->Release();}
    while(PeekMessageW(&msg,nullptr,APPLY,APPLY,PM_REMOVE))delete (Formats*)msg.lParam;
    OleUninitialize();return 0;
}
static UINT onCapabilities(CliprdrServerContext* c,const CLIPRDR_CAPABILITIES*) {
    auto& s=state(c);s.active=true;fprintf(stderr,"WinHomeDesk CLIPBOARD ready text=Unicode images=DIB/DIBV5/PNG files=streamed-copy lock=%u\n",c->canLockClipData?1u:0u);fflush(stderr);return 0;
}
static Formats offeredFormats(State& s,const CLIPRDR_FORMAT_LIST* list,bool streamFiles) {
    Formats formats;auto* f=&formats;bool cells=false;
    for(UINT32 i=0;i<list->numFormats;++i){auto& x=list->formats[i];if(x.formatId==CF_UNICODETEXT)f->text=x.formatId;
        if(x.formatId>=0xc000&&cellFormat(x.formatName))cells=true;
        if(x.formatId==CF_DIB||x.formatId==CF_DIBV5)f->images[x.formatId]=x.formatId;
        if(s.png&&x.formatId>=0xC000&&x.formatName&&!strcmp(x.formatName,"PNG"))f->images[s.png]=x.formatId;
        if(streamFiles&&x.formatName&&!strcmp(x.formatName,"FileGroupDescriptorW"))f->files=x.formatId;}
    // RDCMan may filter out Excel's private formats. Treat a Unicode + DIB
    // offer as values too. Never downgrade a failed text request to a picture.
    if(f->text&&!f->files&&(cells||f->images.count(CF_DIB)||f->images.count(CF_DIBV5))){
        f->images.clear();f->deferredText=true;
        log(cells?"spreadsheet offer: Unicode on demand":"mixed text/bitmap offer: Unicode on demand");
    }
    return formats;
}
static UINT onList(CliprdrServerContext* c,const CLIPRDR_FORMAT_LIST* list) {
    auto& s=state(c);auto f=std::make_unique<Formats>(offeredFormats(s,list,c->streamFileClipEnabled));
    fprintf(stderr,"WinHomeDesk CLIPBOARD remote text=%u files=%u images=%zu\n",f->text?1u:0u,f->files?1u:0u,f->images.size());fflush(stderr);
    f->generation=++s.generation;f->sequence=GetClipboardSequenceNumber();s.pendingOffer=f->generation;
    // Retain the last advertised snapshot for in-flight peer requests. Receiving
    // a new offer is not itself a successful replacement of the OS clipboard.
    CLIPRDR_FORMAT_LIST_RESPONSE response{};response.common.msgType=CB_FORMAT_LIST_RESPONSE;response.common.msgFlags=CB_RESPONSE_OK;
    {std::lock_guard<std::mutex> lock(s.send);(void)c->ServerFormatListResponse(c,&response);}
    if(PostMessageW(s.window,APPLY,0,(LPARAM)f.get()))f.release();else{s.pendingOffer=0;log("incoming clipboard queue failed");}return 0;
}
static UINT onDataRequest(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST* request) {
    auto& s=state(c);std::vector<BYTE> bytes;
    {std::lock_guard<std::mutex> lock(s.data);if(request->requestedFormatId==CF_UNICODETEXT)bytes=s.local->text;
        else if(request->requestedFormatId==s.descriptor&&!s.local->files.empty())bytes=descriptors(*s.local);
        else {auto i=s.local->images.find(request->requestedFormatId);if(i!=s.local->images.end())bytes=*i->second;}}
    CLIPRDR_FORMAT_DATA_RESPONSE response{};response.common.msgType=CB_FORMAT_DATA_RESPONSE;response.common.msgFlags=bytes.empty()?CB_RESPONSE_FAIL:CB_RESPONSE_OK;
    response.common.dataLen=(UINT32)bytes.size();response.requestedFormatData=bytes.data();
    std::lock_guard<std::mutex> lock(s.send);return c->ServerFormatDataResponse(c,&response);
}
static UINT onDataResponse(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_RESPONSE* response) {
    auto& s=state(c);std::lock_guard<std::mutex> lock(s.data);
    if(s.pending!=1){if(s.poisoned.exchange(false)){log("late format reply drained; retry latest offer");if(s.window)PostMessageW(s.window,RETRY,0,0);}return 0;}s.responseOK=(response->common.msgFlags&CB_RESPONSE_OK)&&response->common.dataLen<=s.responseLimit&&(!response->common.dataLen||response->requestedFormatData);
    if(s.responseOK&&response->common.dataLen)s.response.assign(response->requestedFormatData,response->requestedFormatData+response->common.dataLen);
    SetEvent(s.reply);return 0;
}
static UINT onFileRequest(CliprdrServerContext* c,const CLIPRDR_FILE_CONTENTS_REQUEST* request) {
    auto& s=state(c);std::shared_ptr<Snapshot> snap;
    {std::lock_guard<std::mutex> lock(s.data);if(request->haveClipDataId){auto it=s.locked.find(request->clipDataId);if(it!=s.locked.end())snap=it->second;}else snap=s.local;}
    std::vector<BYTE> bytes;bool ok=false;
    if(snap&&request->listIndex<snap->files.size()) {
        auto f=snap->files[request->listIndex];UINT64 size=((UINT64)f->descriptor.nFileSizeHigh<<32)|f->descriptor.nFileSizeLow;
        if(request->dwFlags==FILECONTENTS_SIZE){bytes.resize(8);memcpy(bytes.data(),&size,8);ok=true;}
        else if(request->dwFlags==FILECONTENTS_RANGE&&request->cbRequested<=CHUNK&&!(f->descriptor.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) {
            UINT64 offset=((UINT64)request->nPositionHigh<<32)|request->nPositionLow;
            if(offset<=size&&offset<=INT64_MAX){LARGE_INTEGER pos{};pos.QuadPart=(LONGLONG)offset;DWORD got=0;
                bytes.resize((size_t)std::min<UINT64>(size-offset,request->cbRequested));
                ok=bytes.empty()||(SetFilePointerEx(f->handle,pos,nullptr,FILE_BEGIN)&&ReadFile(f->handle,bytes.data(),(DWORD)bytes.size(),&got,nullptr));bytes.resize(got);}
        }
    }
    CLIPRDR_FILE_CONTENTS_RESPONSE response{};response.common.msgType=CB_FILECONTENTS_RESPONSE;response.common.msgFlags=ok?CB_RESPONSE_OK:CB_RESPONSE_FAIL;
    response.streamId=request->streamId;response.cbRequested=(UINT32)bytes.size();response.requestedData=bytes.data();
    std::lock_guard<std::mutex> lock(s.send);return c->ServerFileContentsResponse(c,&response);
}
static UINT onFileResponse(CliprdrServerContext* c,const CLIPRDR_FILE_CONTENTS_RESPONSE* response) {
    auto& s=state(c);std::lock_guard<std::mutex> lock(s.data);if(s.pending!=2||s.expectedStream!=response->streamId){fprintf(stderr,"WinHomeDesk CLIPBOARD file-response-unmatched stream=%u expected=%u pending=%d\n",response->streamId,s.expectedStream,s.pending);fflush(stderr);return 0;}
    s.responseOK=(response->common.msgFlags&CB_RESPONSE_OK)&&response->cbRequested<=CHUNK;
    if(!s.responseOK){fprintf(stderr,"WinHomeDesk CLIPBOARD file-response-rejected stream=%u flags=0x%04x bytes=%u\n",response->streamId,response->common.msgFlags,response->cbRequested);fflush(stderr);}
    if(s.responseOK&&response->cbRequested)s.response.assign(response->requestedData,response->requestedData+response->cbRequested);
    SetEvent(s.reply);return 0;
}
static UINT onLock(CliprdrServerContext* c,const CLIPRDR_LOCK_CLIPBOARD_DATA* request) {
    auto& s=state(c);std::lock_guard<std::mutex> lock(s.data);if(s.locked.size()<8)s.locked.emplace(request->clipDataId,s.local);return 0;
}
static UINT onUnlock(CliprdrServerContext* c,const CLIPRDR_UNLOCK_CLIPBOARD_DATA* request) {
    auto& s=state(c);std::lock_guard<std::mutex> lock(s.data);s.locked.erase(request->clipDataId);return 0;
}
} // namespace
extern "C" void whd_clipboard_stop(rdpShadowClient* client) {
    using namespace whdclip;auto* bridge=(Bridge*)client->surfaceClipboard;if(!bridge)return;client->surfaceClipboard=nullptr;
    auto s=bridge->state;s->active=false;SetEvent(s->stopped);
    CliprdrServerContext* channel=nullptr;{std::lock_guard<std::mutex> lock(s->send);channel=s->channel;s->channel=nullptr;}
    if(channel){channel->Stop(channel);cliprdr_server_context_free(channel);}
    if(s->thread){if(s->window)PostMessageW(s->window,WM_CLOSE,0,0);WaitForSingleObject(s->thread,INFINITE);CloseHandle(s->thread);}
    delete bridge;
}
extern "C" BOOL whd_clipboard_start(rdpShadowClient* client) {
    using namespace whdclip;if(client->surfaceClipboard)return TRUE;
    const char* enabled=getenv("WINHOME_DESK_CLIPBOARD");
    if(!enabled||strcmp(enabled,"1")||!client->surfaceAppAuthenticated||!client->mayView||!client->mayInteract)return TRUE;
    if(!WTSVirtualChannelManagerIsChannelJoined(client->vcm,CLIPRDR_SVC_CHANNEL_NAME)){log("client-disabled");return TRUE;}
    auto* bridge=new Bridge{std::make_shared<State>()};client->surfaceClipboard=bridge;auto s=bridge->state;
    s->thread=CreateThread(nullptr,0,clipboardThread,&bridge->state,0,nullptr);
    if(!s->stopped||!s->reply||!s->ready||!s->thread||WaitForSingleObject(s->ready,10000)!=WAIT_OBJECT_0||!s->window){whd_clipboard_stop(client);return FALSE;}
    auto* c=cliprdr_server_context_new(client->vcm);if(!c){whd_clipboard_stop(client);return FALSE;}
    s->channel=c;c->custom=bridge;c->rdpcontext=&client->context;c->autoInitializationSequence=TRUE;
    c->useLongFormatNames=TRUE;c->streamFileClipEnabled=TRUE;c->fileClipNoFilePaths=TRUE;c->canLockClipData=TRUE;c->hasHugeFileSupport=TRUE;
    c->ClientCapabilities=onCapabilities;c->ClientFormatList=onList;c->ClientFormatDataRequest=onDataRequest;c->ClientFormatDataResponse=onDataResponse;
    c->ClientFileContentsRequest=onFileRequest;c->ClientFileContentsResponse=onFileResponse;c->ClientLockClipboardData=onLock;c->ClientUnlockClipboardData=onUnlock;
    if(c->Start(c)!=0){whd_clipboard_stop(client);return FALSE;}return TRUE;
}
