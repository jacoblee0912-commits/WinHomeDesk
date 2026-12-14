// Uses fake OS clipboard boundaries from the text regression, real bridge logic.
#define main textRegressionMain
#include "test_clipboard047.cpp"
#undef main
static std::vector<BYTE> bitmap;
static unsigned announced=0;
static UINT imageReply(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST* q){
    ++requests;auto& data=q->requestedFormatId==CF_UNICODETEXT?bytes:bitmap;
    CLIPRDR_FORMAT_DATA_RESPONSE r{};r.common.msgFlags=CB_RESPONSE_OK;r.common.dataLen=(UINT32)data.size();r.requestedFormatData=data.data();return onDataResponse(c,&r);
}
static UINT imageAnnounce(CliprdrServerContext*,const CLIPRDR_FORMAT_LIST* list){for(UINT32 i=0;i<list->numFormats;++i)if(list->formats[i].formatId==CF_DIBV5)++announced;return 0;}
static void imageOffer(Window& w,bool withText=false){offer(w);w.incoming->text=withText?CF_UNICODETEXT:0;w.incoming->images[CF_DIBV5]=CF_DIBV5;}
static void localImage(){
    for(auto& i:clipImages)GlobalFree(i.second);clipImages.clear();
    STGMEDIUM m{};assert(globalMedium(bitmap.data(),bitmap.size(),&m)==S_OK);clipImages[CF_DIBV5]=m.u.hGlobal;
}
int main(){
    BITMAPV5HEADER h{};h.bV5Size=124;h.bV5Width=2;h.bV5Height=-2;h.bV5Planes=1;h.bV5BitCount=32;h.bV5SizeImage=16;
    bitmap.resize(140);memcpy(bitmap.data(),&h,124);bitmap[124]=0xab;
    auto s=std::make_shared<State>();s->active=true;s->window=(HWND)1;Bridge bridge{s};CliprdrServerContext c{};c.custom=&bridge;c.ServerFormatDataRequest=imageReply;c.ServerFormatList=imageAnnounce;s->channel=&c;Window w{s};
    imageOffer(w);publishFailures=2;unsigned before=requests;applyIncoming(w);assert(w.incoming&&w.images.size()==1);applyIncoming(w);applyIncoming(w);
    assert(w.remote&&!w.incoming&&published==1&&requests==before+1);
    FORMATETC f{CF_DIBV5,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};assert(w.remote->GetData(&f,&m)==S_OK);assert(!memcmp(GlobalLock(m.u.hGlobal),bitmap.data(),bitmap.size()));GlobalUnlock(m.u.hGlobal);ReleaseStgMedium(&m);
    puts("PASS image publication retries reuse a single received payload and publish byte-exact OLE data");
    localImage();DWORD stable=seq;for(int i=0;i<20;++i){imageOffer(w);applyIncoming(w);assert(published==1&&seq==stable&&!w.incoming);}
    puts("PASS repeated image offers preserve ownership without an echo loop");
    clipboard(bytes);bitmap[124]^=0xff;imageOffer(w,true);delayedImage=true;applyIncoming(w);assert(published==2&&!w.incoming&&!delayedImage);
    puts("PASS unchanged text and delayed local image rendering cannot suppress a changed image");
    bitmap[125]^=0xff;imageOffer(w);publishFailures=1;applyIncoming(w);assert(w.incoming);++seq;w.sequence=seq;applyIncoming(w);assert(!w.incoming&&published==2);
    puts("PASS a newer local copy cancels a delayed image publication");
    localImage();current=nullptr;++seq;advertise(w);assert(announced==1&&s->local->images.size()==1&&*s->local->images.at(CF_DIBV5)==bitmap);
    puts("PASS clipboard listener snapshots and advertises valid images with text");
    release(w);s->channel=nullptr;for(auto& i:clipImages)GlobalFree(i.second);clipImages.clear();GlobalFree(clipText);clipText=nullptr;
}
