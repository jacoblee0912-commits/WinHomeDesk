// Office rich clipboard echo regression. Real WIC; fake OS clipboard only.
#define main textRegressionMain
#include "test_clipboard047.cpp"
#undef main
static std::vector<BYTE> original;
static UINT imageReply(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST* q){
    ++requests;const auto& b=q->requestedFormatId==CF_UNICODETEXT?bytes:original;
    CLIPRDR_FORMAT_DATA_RESPONSE r{};r.common.msgFlags=CB_RESPONSE_OK;r.common.dataLen=UINT32(b.size());r.requestedFormatData=b.data();return onDataResponse(c,&r);
}
static void setFormat(UINT format,const std::vector<BYTE>& data){
    STGMEDIUM m{};assert(globalMedium(data.data(),data.size(),&m)==S_OK);
    auto it=clipImages.find(format);if(it!=clipImages.end())GlobalFree(it->second);clipImages[format]=m.u.hGlobal;
}
static void incoming(Window& w,bool text=true){offer(w);w.incoming->text=text?CF_UNICODETEXT:0;w.incoming->images[CF_DIBV5]=CF_DIBV5;}
int main(){
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    BITMAPV5HEADER h{};h.bV5Size=124;h.bV5Width=2;h.bV5Height=-2;h.bV5Planes=1;h.bV5BitCount=32;h.bV5Compression=BI_BITFIELDS;h.bV5SizeImage=16;
    h.bV5RedMask=0xff0000;h.bV5GreenMask=0xff00;h.bV5BlueMask=0xff;h.bV5AlphaMask=0xff000000;h.bV5CSType=LCS_sRGB;
    original.resize(140);memcpy(original.data(),&h,124);for(size_t i=124;i<140;++i)original[i]=BYTE(i);
    UINT rich=RegisterClipboardFormatW(L"WinHomeDesk.Test.RichCell");
    setFormat(rich,{7,6,5,4});setFormat(CF_DIBV5,original);clipboard(bytes);
    const HGLOBAL richHandle=clipImages.at(rich);DWORD unchanged=seq;
    for(int peer=0;peer<3;++peer){
        auto s=std::make_shared<State>();s->active=true;s->window=(HWND)1;Bridge bridge{s};CliprdrServerContext c{};c.custom=&bridge;c.ServerFormatDataRequest=imageReply;s->channel=&c;Window w{s};
        for(int repeat=0;repeat<10;++repeat){incoming(w);applyIncoming(w);assert(!w.incoming&&seq==unchanged&&published==0&&nativeWriteCalls==0&&clipImages.at(rich)==richHandle);}
        release(w);s->channel=nullptr;
    }
    puts("PASS three peers repeatedly echo original image/text without replacing rich cell formats after normalization");
    auto s=std::make_shared<State>();s->active=true;s->window=(HWND)1;Bridge bridge{s};CliprdrServerContext c{};c.custom=&bridge;c.ServerFormatDataRequest=imageReply;s->channel=&c;Window w{s};
    incoming(w,false);applyIncoming(w);assert(seq==unchanged&&published==0&&clipImages.at(rich)==richHandle);
    puts("PASS image-only echo retains the richer local text and native application data");
    // A genuinely changed image must still replace the clipboard.
    original[124]^=0xff;incoming(w);applyIncoming(w);assert(published==1&&clipImages.count(s->png)&&!clipImages.count(rich));
    puts("PASS changed image still reaches the native browser-compatible publication path");
    DWORD stable=seq;incoming(w);applyIncoming(w);assert(published==1&&seq==stable);
    puts("PASS normalized snapshot fallback continues to suppress echoes after a real remote copy");
    bytes={'D',0,'I',0,'F',0,'F',0,0,0};incoming(w);applyIncoming(w);assert(published==2);assert(!memcmp(GlobalLock(clipText),bytes.data(),bytes.size()));GlobalUnlock(clipText);
    puts("PASS identical image cannot suppress genuinely changed accompanying text");
    release(w);s->channel=nullptr;for(auto& i:clipImages)GlobalFree(i.second);clipImages.clear();GlobalFree(clipText);clipText=nullptr;
}
