// Simulated monitoring PC and independent server bridges. No user clipboard.
#define main textRegressionMain
#include "test_clipboard047.cpp"
#undef main
static unsigned announced=0;
static UINT recordList(CliprdrServerContext*,const CLIPRDR_FORMAT_LIST* list){
    ++announced;assert(list->numFormats==1&&list->formats[0].formatId==CF_UNICODETEXT);return 0;
}
static UINT request(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST* q){
    assert(q->requestedFormatId==CF_UNICODETEXT);return reply(c,q);
}
struct Peer {
    std::shared_ptr<State> s=std::make_shared<State>();Bridge b{s};CliprdrServerContext c{};Window w{s};
    Peer(){
        c.custom=&b;c.ServerFormatDataRequest=request;c.ServerFormatList=recordList;
        s->channel=&c;s->active=true;s->window=(HWND)1;s->responseTimeout=5;
    }
    void receive(CLIPRDR_FORMAT_LIST& list){
        offer(w);auto f=offeredFormats(*s,&list,true);
        f.generation=s->generation;f.sequence=seq;*w.incoming=std::move(f);applyIncoming(w);
    }
    ~Peer(){release(w);s->active=false;s->channel=nullptr;}
};
int main(){
    CLIPRDR_FORMAT ff[]={{CF_UNICODETEXT,nullptr},{CF_DIBV5,nullptr},{CF_DIB,nullptr},
        {0xc345,const_cast<char*>("PNG")},{0xc333,const_cast<char*>("BIFF12")},
        {0xc334,const_cast<char*>("FileGroupDescriptorW")}};
    CLIPRDR_FORMAT_LIST list{};list.numFormats=5;list.formats=ff;
    FORMATETC text{CF_UNICODETEXT,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL},image{text};
    image.cfFormat=CF_DIB;STGMEDIUM medium{};
    const wchar_t table[]=L"\uac00\tB\r\n1\t2\r\n";
    bytes.assign((const BYTE*)table,(const BYTE*)table+sizeof(table));
    Peer peers[3];
    for(auto& p:peers){
        p.receive(list);assert(p.w.remote&&p.w.remote->QueryGetData(&text)==S_OK);
        assert(p.w.remote->QueryGetData(&image)==DV_E_FORMATETC);advertise(p.w);
    }
    assert(!requests&&!nativeWriteCalls&&!announced);
    puts("PASS three peers offer Excel values with no immediate data requests or image publication");
    for(int i=0;i<3;++i){
        assert(peers[0].w.remote->GetData(&text,&medium)==S_OK);
        assert(!memcmp(GlobalLock(medium.u.hGlobal),table,sizeof(table)));
        GlobalUnlock(medium.u.hGlobal);ReleaseStgMedium(&medium);
    }
    assert(requests==1);puts("PASS repeated cell reads preserve Unicode, tabs and line endings with one request");
    ++peers[1].s->generation;assert(FAILED(peers[1].w.remote->GetData(&text,&medium))&&requests==1);
    bytes={42,0};assert(FAILED(peers[2].w.remote->GetData(&text,&medium)));
    bytes={42,0,0,0};assert(peers[2].w.remote->GetData(&text,&medium)==S_OK);ReleaseStgMedium(&medium);
    assert(requests==3&&!nativeWriteCalls);puts("PASS stale offer rejected and malformed text retried without picture fallback");
    auto& p=peers[0];list.numFormats=2;
    assert(offeredFormats(*p.s,&list,true).deferredText);
    auto tmp=ff[1];ff[1]=ff[4];assert(offeredFormats(*p.s,&list,true).deferredText);ff[1]=tmp;
    list.formats=ff+1;list.numFormats=3;assert(offeredFormats(*p.s,&list,true).images.size()==3);
    list.formats=ff;list.numFormats=6;auto files=offeredFormats(*p.s,&list,true);
    assert(files.files&&!files.deferredText&&files.images.size()==3);
    puts("PASS filtered and named spreadsheet formats, pure images and file offers");
    current=nullptr;ownerWindow=p.s->window;++seq;advertise(p.w);
    assert(!announced);puts("PASS native clipboard owner suppresses echo after sequence change");
    ownerWindow=nullptr;clipboard(bytes);++seq;
    clipImages[RegisterClipboardFormatW(L"Biff8")]=GlobalAlloc(GMEM_MOVEABLE,8);
    clipImages[CF_DIB]=GlobalAlloc(GMEM_MOVEABLE,8);delayedImage=true;
    advertise(p.w);assert(announced==1&&delayedImage&&p.s->local->text==bytes);
    puts("PASS server Excel copy announces Unicode without reading bitmap preview");
    testEmpty();advertise(p.w);assert(announced==1);
    puts("PASS empty clipboard update cannot overwrite monitoring PC");
}
