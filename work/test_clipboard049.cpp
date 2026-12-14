// Browser-ready image materialization; no OS clipboard writes.
#define main textRegressionMain
#include "test_clipboard047.cpp"
#undef main
static std::vector<BYTE> bitmap;
static UINT imageReply(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST*){
    ++requests;CLIPRDR_FORMAT_DATA_RESPONSE r{};r.common.msgFlags=CB_RESPONSE_OK;r.common.dataLen=(UINT32)bitmap.size();r.requestedFormatData=bitmap.data();return onDataResponse(c,&r);
}
static void nextImage(Window& w){
    bitmap.back()++;offer(w);w.incoming->text=0;w.incoming->images[CF_DIBV5]=CF_DIBV5;
}
static void verifyPixels(){auto h=clipImages.at(CF_DIBV5);auto p=GlobalLock(h);assert(p&&!memcmp(p,bitmap.data(),bitmap.size()));GlobalUnlock(h);}
int main(){
    BITMAPV5HEADER h{};h.bV5Size=124;h.bV5Width=2;h.bV5Height=-2;h.bV5Planes=1;h.bV5BitCount=32;h.bV5SizeImage=16;
    bitmap.resize(140);memcpy(bitmap.data(),&h,124);
    auto s=std::make_shared<State>();s->active=true;s->window=(HWND)1;Bridge bridge{s};CliprdrServerContext c{};c.custom=&bridge;c.ServerFormatDataRequest=imageReply;s->channel=&c;Window w{s};
    nextImage(w);flushFailures=2;applyIncoming(w);assert(w.imageFlush&&!w.incoming&&flushCalls==1);unsigned before=requests;
    materializeImages(w);assert(w.imageFlush);materializeImages(w);assert(!w.imageFlush&&current==nullptr&&requests==before&&w.sequence==seq);verifyPixels();
    puts("PASS image flush retries finish from cached bytes without a second RDP download");
    s->active=false;verifyPixels();FORMATETC fmt{CF_DIBV5,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM m{};assert(FAILED(w.remote->GetData(&fmt,&m)));s->active=true;
    puts("PASS materialized image remains readable without a live RDP data object");
    nextImage(w);flushFailures=1;applyIncoming(w);assert(w.imageFlush);before=flushCalls;current=nullptr;++seq;materializeImages(w);assert(!w.imageFlush&&flushCalls==before);
    puts("PASS a newer clipboard owner cancels an outstanding image flush");
    nextImage(w);flushFailures=1;applyIncoming(w);assert(w.imageFlush);nextImage(w);flushFailures=0;applyIncoming(w);assert(!w.imageFlush);verifyPixels();before=flushCalls;materializeImages(w);assert(flushCalls==before);
    puts("PASS replacing a pending image never flushes the older object over the latest copy");
    nextImage(w);w.incoming->files=s->descriptor;w.prepared=true;w.images[CF_DIBV5]=std::make_shared<const std::vector<BYTE>>(bitmap);
    FILEDESCRIPTORW fd{};fd.dwFlags=FD_FILESIZE;fd.nFileSizeLow=1;wcscpy_s(fd.cFileName,L"fixture.txt");w.files.resize(4+sizeof(fd));UINT32 count=1;memcpy(w.files.data(),&count,4);memcpy(w.files.data()+4,&fd,sizeof(fd));before=flushCalls;
    applyIncoming(w);assert(w.remote&&current==w.remote&&!w.imageFlush&&flushCalls==before);
    puts("PASS mixed file/image offers preserve streaming and never flush virtual file contents");
    nextImage(w);flushFailures=100;before=flushCalls;applyIncoming(w);for(int i=0;i<25;++i)materializeImages(w);assert(!w.imageFlush&&flushCalls-before==20);
    puts("PASS permanent materialization failure has a bounded retry count");
    cancelImageFlush(w);release(w);s->channel=nullptr;for(auto& i:clipImages)GlobalFree(i.second);clipImages.clear();if(clipText)GlobalFree(clipText);
}
