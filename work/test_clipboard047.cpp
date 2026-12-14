// Deterministic multi-peer and publication regression. No user's clipboard or network.
#include <windows.h>
#include <ole2.h>
#include <vector>
#include <map>
#include <cassert>
static DWORD seq=10;
static bool clipboardBusy=false, hasFiles=false;
static bool changeOnOpen=false;
static unsigned publishFailures=0,published=0,timers=0,retries=0;
static IDataObject* current=nullptr;
static HGLOBAL clipText=nullptr;
static std::map<UINT,HGLOBAL> clipImages;
static bool delayedImage=false;
static unsigned flushCalls=0,flushFailures=0;
static UINT nativeFailFormat=0;
static unsigned nativeWriteCalls=0;
static BOOL WINAPI testEmpty(){
    ++flushCalls;if(flushFailures){--flushFailures;return FALSE;}
    if(clipText){GlobalFree(clipText);clipText=nullptr;}
    for(auto& i:clipImages)GlobalFree(i.second);clipImages.clear();
    current=nullptr;hasFiles=false;++seq;return TRUE;
}
static HANDLE WINAPI testSetData(UINT format,HANDLE data){
    ++nativeWriteCalls;if(format==nativeFailFormat)return nullptr;
    if(format==CF_UNICODETEXT)clipText=data;else clipImages[format]=data;
    ++seq;return data;
}
static HRESULT WINAPI testFlush(){
    ++flushCalls;if(flushFailures){--flushFailures;return CLIPBRD_E_CANT_OPEN;}
    if(!current)return S_OK;
    IEnumFORMATETC* e=nullptr;assert(current->EnumFormatEtc(DATADIR_GET,&e)==S_OK);FORMATETC f{};ULONG got;
    while(e->Next(1,&f,&got)==S_OK){STGMEDIUM m{};assert(current->GetData(&f,&m)==S_OK&&m.tymed==TYMED_HGLOBAL&&!m.pUnkForRelease);
        if(f.cfFormat==CF_UNICODETEXT){if(clipText)GlobalFree(clipText);clipText=m.u.hGlobal;}
        else{auto i=clipImages.find(f.cfFormat);if(i!=clipImages.end())GlobalFree(i->second);clipImages[f.cfFormat]=m.u.hGlobal;}}
    e->Release();current=nullptr;++seq;return S_OK;
}
static DWORD WINAPI testSequence(){return seq;}
static HWND ownerWindow=nullptr;
static HWND WINAPI testOwner(){return ownerWindow;}
static UINT WINAPI testEnum(UINT last){
    auto i=clipImages.upper_bound(last);return i==clipImages.end()?0:i->first;
}
#define GetClipboardOwner testOwner
#define EnumClipboardFormats testEnum
static BOOL WINAPI testOpen(HWND){if(changeOnOpen){changeOnOpen=false;++seq;}return !clipboardBusy;}
static BOOL WINAPI testClose(){return TRUE;}
static BOOL WINAPI testAvailable(UINT f){return (f==CF_UNICODETEXT&&clipText)||(f==CF_HDROP&&hasFiles)||clipImages.count(f);}
static HANDLE WINAPI testData(UINT f){auto i=clipImages.find(f);if(i!=clipImages.end()&&delayedImage){delayedImage=false;++seq;}return i==clipImages.end()?(f==CF_UNICODETEXT?clipText:nullptr):i->second;}
static HRESULT WINAPI testSet(IDataObject* p){if(publishFailures){--publishFailures;return CLIPBRD_E_CANT_OPEN;}current=p;++seq;++published;return S_OK;}
static HRESULT WINAPI testCurrent(IDataObject* p){return current==p?S_OK:S_FALSE;}
static UINT_PTR WINAPI testTimer(HWND,UINT_PTR id,UINT,TIMERPROC){++timers;return id;}
static BOOL WINAPI testKill(HWND,UINT_PTR){return TRUE;}
static BOOL WINAPI testPost(HWND,UINT m,WPARAM,LPARAM){if(m==WM_APP+72)++retries;return FALSE;}
#define GetClipboardSequenceNumber testSequence
#define OpenClipboard testOpen
#define CloseClipboard testClose
#define IsClipboardFormatAvailable testAvailable
#define GetClipboardData testData
#define OleSetClipboard testSet
#define OleFlushClipboard testFlush
#define EmptyClipboard testEmpty
#define SetClipboardData testSetData
#define OleIsCurrentClipboard testCurrent
#define SetTimer testTimer
#define KillTimer testKill
#define PostMessageW testPost
#include "FreeRDP/server/shadow/shadow_clipboard.cpp"
using namespace whdclip;
static std::vector<BYTE> bytes={'N',0,'E',0,'W',0,0,0};
static bool noReply=false;
static IDataObject* peerSource=nullptr;
static unsigned requests=0;
static UINT reply(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST*){
    ++requests;if(noReply)return 0;
    std::vector<BYTE> payload=bytes;
    if(peerSource){FORMATETC f{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};assert(peerSource->GetData(&f,&m)==S_OK);auto* p=(BYTE*)GlobalLock(m.u.hGlobal);payload.assign(p,p+bytes.size());GlobalUnlock(m.u.hGlobal);ReleaseStgMedium(&m);}
    CLIPRDR_FORMAT_DATA_RESPONSE r{};r.common.msgFlags=CB_RESPONSE_OK;r.common.dataLen=(UINT32)payload.size();r.requestedFormatData=payload.data();return onDataResponse(c,&r);
}
static UINT ack(CliprdrServerContext*,const CLIPRDR_FORMAT_LIST_RESPONSE*){return 0;}
static void clipboard(const std::vector<BYTE>& b){
    if(clipText)GlobalFree(clipText);clipText=GlobalAlloc(GMEM_MOVEABLE,b.size());void* p=GlobalLock(clipText);memcpy(p,b.data(),b.size());GlobalUnlock(clipText);
}
static void offer(Window& w){discardIncoming(w);w.incoming=std::make_unique<Formats>();auto& f=*w.incoming;f.text=CF_UNICODETEXT;f.generation=++w.s->generation;f.sequence=seq;w.s->pendingOffer=f.generation;}
static void release(Window& w){discardIncoming(w);if(w.remote){w.remote->Release();w.remote=nullptr;}current=nullptr;}
int main(){
    auto s=std::make_shared<State>();Bridge bridge{s};CliprdrServerContext c{};c.custom=&bridge;c.ServerFormatDataRequest=reply;c.ServerFormatListResponse=ack;s->channel=&c;s->active=true;s->window=(HWND)1;s->responseTimeout=5;
    FORMATETC fmt{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM medium{};
    // Several peers still hold the prior text object as new offers arrive.
    std::vector<RemoteData*> held;
    for(int i=0;i<8;++i){Formats f{};f.text=CF_UNICODETEXT;f.generation=s->generation;held.push_back(new RemoteData(s,f,bytes));++s->generation;}
    for(auto* d:held){assert(d->GetData(&fmt,&medium)==S_OK);assert(memcmp(GlobalLock(medium.u.hGlobal),bytes.data(),bytes.size())==0);GlobalUnlock(medium.u.hGlobal);ReleaseStgMedium(&medium);d->Release();}
    puts("PASS eight held text snapshots remain readable across superseding offers");
    s->local->text=bytes;CLIPRDR_FORMAT ff{CF_UNICODETEXT,nullptr};CLIPRDR_FORMAT_LIST list{};list.numFormats=1;list.formats=&ff;
    onList(&c,&list);assert(s->local->text==bytes);puts("PASS incoming offer retains last advertised data for in-flight requests");
    Window w{s};clipboard({'O',0,0,0});offer(w);publishFailures=2;unsigned before=requests;
    applyIncoming(w);assert(w.incoming&&w.prepared&&published==0);
    applyIncoming(w);assert(w.incoming&&requests==before+1);
    applyIncoming(w);assert(!w.incoming&&published==1&&requests==before+1&&s->pendingOffer==0);
    puts("PASS transient OLE contention retries cached text without another network request");
    clipboard(bytes);unsigned stable=seq,count=published;
    for(int i=0;i<100;++i){offer(w);applyIncoming(w);assert(!w.incoming&&seq==stable&&published==count);}
    assert(w.remote->GetData(&fmt,&medium)==S_OK);ReleaseStgMedium(&medium);
    puts("PASS 100 echoed offers do not republish or invalidate readable text");
    clipboard({'X',0,0,0});offer(w);publishFailures=1;applyIncoming(w);assert(w.incoming);++seq;w.sequence=seq;
    applyIncoming(w);assert(!w.incoming&&published==count);puts("PASS a newer local copy cancels a pending publication retry");
    offer(w);noReply=true;applyIncoming(w);assert(s->poisoned&&w.incoming&&s->pendingOffer==0);before=requests;
    applyIncoming(w);assert(requests==before);noReply=false;
    CLIPRDR_FORMAT_DATA_RESPONSE late{};late.common.msgFlags=CB_RESPONSE_OK;BYTE junk[2]={9,9};late.common.dataLen=2;late.requestedFormatData=junk;
    onDataResponse(&c,&late);assert(!s->poisoned&&retries==1);applyIncoming(w);assert(!w.incoming&&published==count+1);
    puts("PASS timeout quarantines untagged reply; late drain schedules latest-offer recovery");
    clipboard({'X',0,0,0});offer(w);publishFailures=100;before=published;
    for(int i=0;i<20;++i)applyIncoming(w);assert(!w.incoming&&published==before&&s->pendingOffer==0);
    puts("PASS persistent publication failure stops bounded retries without replacing clipboard");
    release(w);s->channel=nullptr;GlobalFree(clipText);clipText=nullptr;
    publishFailures=0;
    // Three independent bridges, with a client relaying a retained source object.
    // Fake only OS clipboard ownership; all bridge and OLE data-object code is real.
    for(int peer=0;peer<3;++peer){
        auto a=std::make_shared<State>(),b=std::make_shared<State>();a->active=b->active=true;
        Formats f{};f.text=CF_UNICODETEXT;peerSource=new RemoteData(a,f,bytes);
        Bridge bridgeB{b};CliprdrServerContext channel{};channel.custom=&bridgeB;channel.ServerFormatDataRequest=reply;b->channel=&channel;b->window=(HWND)1;
        Window destination{b};clipboard({'X',0,0,0});unsigned initial=published;
        for(int round=0;round<30;++round){++a->generation;offer(destination);applyIncoming(destination);assert(!destination.incoming);clipboard(bytes);}
        assert(published==initial+1);release(destination);b->channel=nullptr;peerSource->Release();peerSource=nullptr;
    }
    GlobalFree(clipText);clipText=nullptr;
    puts("PASS three independent peer bridges: relayed text survives source generation changes without echo publications");
    return 0;
}
