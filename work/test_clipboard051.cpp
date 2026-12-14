// Native Windows clipboard publication boundaries; no real clipboard writes.
#define main textRegressionMain
#include "test_clipboard047.cpp"
#undef main
static Images fixture(UINT png){
    BITMAPV5HEADER h{};h.bV5Size=124;h.bV5Width=1;h.bV5Height=-1;h.bV5Planes=1;h.bV5BitCount=32;h.bV5SizeImage=4;
    std::vector<BYTE> b(128);memcpy(b.data(),&h,124);b[127]=255;
    // Publication does not decode: production validates and normalizes upstream.
    return {{png,std::make_shared<const std::vector<BYTE>>(std::vector<BYTE>{1,2,3,4})},
            {CF_DIBV5,std::make_shared<const std::vector<BYTE>>(b)}};
}
static void begin(Window& w,bool text=false){
    if(w.remote){w.remote->Release();w.remote=nullptr;}
    Formats f{};f.text=text?CF_UNICODETEXT:0;f.generation=w.s->generation;
    w.remote=new RemoteData(w.s,f,text?bytes:std::vector<BYTE>{},{},fixture(w.s->png));
    assert(testSet(w.remote)==S_OK);w.sequence=seq;w.imageFlush=true;
}
int main(){
    auto s=std::make_shared<State>();s->active=true;s->window=(HWND)1;Window w{s};
    begin(w);nativeFailFormat=CF_DIBV5;materializeImages(w);
    assert(w.imageFlush&&clipImages.size()==1&&clipImages.count(s->png)&&w.sequence==seq&&current==nullptr);
    nativeFailFormat=0;materializeImages(w);assert(!w.imageFlush&&clipImages.size()==2&&w.sequence==seq);
    puts("PASS partial native write retries cached formats with correct Windows allocation ownership");
    begin(w);unsigned before=flushCalls;changeOnOpen=true;materializeImages(w);assert(!w.imageFlush&&flushCalls==before);
    puts("PASS clipboard sequence recheck under lock protects a newer copy before EmptyClipboard");
    begin(w,true);materializeImages(w);assert(!w.imageFlush&&clipText&&clipImages.size()==2&&current==nullptr);
    assert(!memcmp(GlobalLock(clipText),bytes.data(),bytes.size()));GlobalUnlock(clipText);
    puts("PASS mixed text/image publishes concrete Windows data without delayed OLE ownership");
    begin(w);clipboardBusy=true;materializeImages(w);assert(w.imageFlush);clipboardBusy=false;materializeImages(w);assert(!w.imageFlush);
    puts("PASS busy native clipboard retries without replacing or refetching the image");
    begin(w);nativeFailFormat=s->png;materializeImages(w);assert(w.imageFlush);++seq;before=nativeWriteCalls;materializeImages(w);assert(!w.imageFlush&&nativeWriteCalls==before);nativeFailFormat=0;
    puts("PASS newer copy cancels repair after a partial native publication failure");
    release(w);for(auto& i:clipImages)GlobalFree(i.second);clipImages.clear();if(clipText)GlobalFree(clipText);
}
