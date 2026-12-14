// Image transport, cached OLE rendering and optional isolated OS clipboard.
// Never falls back to writing the user's interactive clipboard.
#include "FreeRDP/server/shadow/shadow_clipboard.cpp"
#include <cassert>
using namespace whdclip;
static std::map<UINT,std::vector<BYTE>> incoming;
static std::vector<BYTE> sent;
static std::map<UINT,std::string> advertised;
static unsigned requests=0;
static UINT reply(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST* q){
    ++requests;auto& bytes=incoming[q->requestedFormatId];CLIPRDR_FORMAT_DATA_RESPONSE r{};
    r.common.msgFlags=bytes.empty()?CB_RESPONSE_FAIL:CB_RESPONSE_OK;r.common.dataLen=(UINT32)bytes.size();r.requestedFormatData=bytes.data();return onDataResponse(c,&r);
}
static UINT outgoing(CliprdrServerContext*,const CLIPRDR_FORMAT_DATA_RESPONSE* r){assert(r->common.msgFlags==CB_RESPONSE_OK);sent.assign(r->requestedFormatData,r->requestedFormatData+r->common.dataLen);return 0;}
static UINT listOut(CliprdrServerContext*,const CLIPRDR_FORMAT_LIST* l){advertised.clear();for(UINT32 i=0;i<l->numFormats;++i)advertised[l->formats[i].formatId]=l->formats[i].formatName?l->formats[i].formatName:"";return 0;}
static std::vector<BYTE> dib(bool v5,WORD bits=32,LONG width=2,LONG height=-2){
    BITMAPV5HEADER h{};h.bV5Size=v5?124:40;h.bV5Width=width;h.bV5Height=height;h.bV5Planes=1;h.bV5BitCount=bits;h.bV5CSType=LCS_sRGB;
    h.bV5SizeImage=((width*bits+31)/32)*4*(height<0?-height:height);
    if(v5){h.bV5Compression=BI_BITFIELDS;h.bV5RedMask=0xff0000;h.bV5GreenMask=0xff00;h.bV5BlueMask=0xff;h.bV5AlphaMask=0xff000000;}
    std::vector<BYTE> b(h.bV5Size+h.bV5SizeImage,0);memcpy(b.data(),&h,h.bV5Size);
    for(size_t i=h.bV5Size;i<b.size();++i)b[i]=(BYTE)(i*13);return b;
}
static std::vector<BYTE> png(){
    const char* hex="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000b49444154789c6360000200000500017a5eab3f0000000049454e44ae426082";
    std::vector<BYTE> b;for(size_t i=0;hex[i];i+=2){unsigned n;sscanf(hex+i,"%2x",&n);b.push_back((BYTE)n);}return b;
}
static void bytesEqual(IDataObject* d,UINT format,const std::vector<BYTE>& expected){
    FORMATETC f{(CLIPFORMAT)format,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};assert(d->QueryGetData(&f)==S_OK&&d->GetData(&f,&m)==S_OK);
    void* p=GlobalLock(m.u.hGlobal);assert(p&&GlobalSize(m.u.hGlobal)>=expected.size()&&!memcmp(p,expected.data(),expected.size()));GlobalUnlock(m.u.hGlobal);ReleaseStgMedium(&m);
}
int main(){
    auto b=dib(false),v5=dib(true),p=png();
    assert(packedDibLength(b.data(),b.size(),CF_DIB)==b.size());assert(packedDibLength(v5.data(),v5.size(),CF_DIBV5)==v5.size());assert(packedPngLength(p.data(),p.size())==p.size());
    auto rgb24=dib(false,24,3,2);assert(packedDibLength(rgb24.data(),rgb24.size(),CF_DIB)==rgb24.size());
    auto extra=b;extra.resize(extra.size()+16,0xcc);assert(packedDibLength(extra.data(),extra.size(),CF_DIB)==b.size());
    for(size_t size=0;size<b.size();++size)assert(!packedDibLength(b.data(),size,CF_DIB));
    for(size_t size=0;size<p.size();++size)assert(!packedPngLength(p.data(),size));
    auto bad=b;LONG huge=INT32_MAX;memcpy(bad.data()+4,&huge,4);assert(!packedDibLength(bad.data(),bad.size(),CF_DIB));
    bad=v5;UINT32 profile=PROFILE_LINKED;memcpy(bad.data()+56,&profile,4);assert(!packedDibLength(bad.data(),bad.size(),CF_DIBV5));
    bad=v5;memcpy(bad.data()+44,bad.data()+40,4);assert(!packedDibLength(bad.data(),bad.size(),CF_DIBV5));
    bad=p;bad[16]=0x7f;assert(!packedPngLength(bad.data(),bad.size()));bad=p;bad[8]=0x7f;assert(!packedPngLength(bad.data(),bad.size()));
    puts("PASS DIB/V5/PNG structures, top-down alpha and padded 24-bit rows; reject truncated/oversized/masked/profile payloads");
    wchar_t name[80];swprintf_s(name,L"WHDImageTest-%lu",GetCurrentProcessId());
    HWINSTA station=CreateWindowStationW(name,0,WINSTA_ACCESSCLIPBOARD|WINSTA_CREATEDESKTOP|WINSTA_READATTRIBUTES|WINSTA_WRITEATTRIBUTES|WINSTA_ENUMDESKTOPS|WINSTA_ACCESSGLOBALATOMS,nullptr);
    bool isolated=station&&SetProcessWindowStation(station);HDESK desktop=isolated?CreateDesktopW(L"Images",nullptr,nullptr,0,GENERIC_ALL,nullptr):nullptr;
    if(isolated)assert(desktop&&SetThreadDesktop(desktop));assert(SUCCEEDED(OleInitialize(nullptr)));
    auto s=std::make_shared<State>();s->active=true;Bridge bridge{s};CliprdrServerContext c{};s->channel=&c;c.custom=&bridge;c.ServerFormatDataRequest=reply;c.ServerFormatDataResponse=outgoing;c.ServerFormatList=listOut;
    UINT peerPng=s->png==0xE123?0xE124:0xE123;incoming={{CF_DIB,b},{CF_DIBV5,v5},{peerPng,p}};
    CLIPRDR_FORMAT ff[]={{CF_DIB,nullptr},{CF_DIBV5,nullptr},{peerPng,const_cast<char*>("PNG")},{CF_BITMAP,nullptr}};CLIPRDR_FORMAT_LIST list{};list.numFormats=4;list.formats=ff;
    Formats f=offeredFormats(*s,&list,false);assert(f.images.size()==3&&f.images[s->png]==peerPng&&!f.images.count(CF_BITMAP));
    std::vector<BYTE> text,files;Images images;assert(prepare(s,f,text,files,&images)&&images.size()==3&&requests==3);
    auto* object=new RemoteData(s,f,text,files,images);++s->generation;unsigned before=requests;
    bytesEqual(object,CF_DIB,b);bytesEqual(object,CF_DIBV5,v5);bytesEqual(object,s->png,p);assert(requests==before);
    FORMATETC wrong{CF_DIB,nullptr,DVASPECT_CONTENT,-1,TYMED_ISTREAM};assert(FAILED(object->QueryGetData(&wrong)));
    IEnumFORMATETC* enumeration=nullptr;assert(object->EnumFormatEtc(DATADIR_GET,&enumeration)==S_OK);FORMATETC item{};ULONG got;unsigned n=0;while(enumeration->Next(1,&item,&got)==S_OK)++n;assert(n==3);enumeration->Release();object->Release();
    puts("PASS PNG remote/local ID mapping, image enumeration and byte-exact cached OLE rendering after new offers");
    s->local->images=images;for(const auto& i:images){CLIPRDR_FORMAT_DATA_REQUEST q{};q.requestedFormatId=i.first;onDataRequest(&c,&q);assert(sent==*i.second);}
    puts("PASS outbound requests return exact DIB, alpha DIBV5 and PNG payloads");
    auto large=dib(false,32,2400,-1800);incoming[CF_DIB]=large;Formats big{};big.images[CF_DIB]=CF_DIB;big.generation=s->generation;Images bigImages;
    assert(large.size()>MAX_TEXT&&prepare(s,big,text,files,&bigImages)&&bigImages.at(CF_DIB)->size()==large.size());
    CLIPRDR_FORMAT_DATA_RESPONSE over{};over.common.msgFlags=CB_RESPONSE_OK;over.common.dataLen=UINT32(MAX_IMAGE+1);over.requestedFormatData=b.data();s->pending=1;s->responseLimit=MAX_IMAGE;onDataResponse(&c,&over);assert(!s->responseOK);s->pending=0;
    puts("PASS image payload above old 16 MiB text limit; refuse response beyond 64 MiB before copying");
    incoming[CF_DIB]=b;incoming[peerPng]={1,2,3};Formats invalid{};invalid.generation=s->generation;invalid.images[s->png]=peerPng;Images rejected;
    assert(!prepare(s,invalid,text,files,&rejected)&&rejected.empty());incoming[peerPng]=p;
    puts("PASS invalid image-only offers cannot replace the clipboard");
    if(isolated){
        HWND owner=CreateWindowExW(0,L"STATIC",L"",0,0,0,1,1,HWND_MESSAGE,nullptr,nullptr,nullptr);assert(owner);s->window=owner;Window w{s};
        assert(OpenClipboard(owner)&&EmptyClipboard());for(const auto& i:images){STGMEDIUM m{};assert(globalMedium(i.second->data(),i.second->size(),&m)==S_OK);assert(SetClipboardData(i.first,m.u.hGlobal));}assert(CloseClipboard());
        advertise(w);assert(advertised.empty()); // bridge-owned image is not a local user copy
        // The reverse direction is covered in test_clipboard_image_ui048.
        assert(OpenClipboard(owner)&&EmptyClipboard()&&CloseClipboard());
        w.incoming=std::make_unique<Formats>(offeredFormats(*s,&list,false));w.incoming->generation=++s->generation;w.incoming->sequence=GetClipboardSequenceNumber();applyIncoming(w);assert(w.remote&&!w.incoming);
        IDataObject* received=nullptr;assert(OleGetClipboard(&received)==S_OK);bytesEqual(received,CF_DIB,b);bytesEqual(received,CF_DIBV5,v5);bytesEqual(received,s->png,p);received->Release();
        // Force delayed formats to render before testing duplicate offer ownership.
        assert(OpenClipboard(owner));for(const auto& i:images)assert(GetClipboardData(i.first));assert(CloseClipboard());
        DWORD sequence=GetClipboardSequenceNumber();
        for(int i=0;i<3;++i){w.incoming=std::make_unique<Formats>(offeredFormats(*s,&list,false));w.incoming->generation=++s->generation;w.incoming->sequence=GetClipboardSequenceNumber();applyIncoming(w);assert(!w.incoming&&GetClipboardSequenceNumber()==sequence);}
        discardIncoming(w);OleSetClipboard(nullptr);w.remote->Release();w.remote=nullptr;DestroyWindow(owner);
        puts("PASS isolated OS clipboard: owner check, incoming paste and duplicate image suppression");
    }else puts("SKIP isolated OS clipboard unavailable; user's clipboard untouched");
    s->channel=nullptr;s->active=false;OleUninitialize();
}
