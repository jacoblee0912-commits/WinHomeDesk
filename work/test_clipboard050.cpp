// Real Windows WIC decode/encode; mocked clipboard only. No user clipboard I/O.
#define main oldRegressionMain
#include "test_clipboard047.cpp"
#undef main
static std::vector<BYTE> sourceDib(){
    BITMAPV5HEADER h{};h.bV5Size=124;h.bV5Width=2;h.bV5Height=-2;h.bV5Planes=1;h.bV5BitCount=32;h.bV5Compression=BI_BITFIELDS;h.bV5SizeImage=16;
    h.bV5RedMask=0xff0000;h.bV5GreenMask=0xff00;h.bV5BlueMask=0xff;h.bV5AlphaMask=0xff000000;h.bV5CSType=LCS_sRGB;
    std::vector<BYTE> v(140);memcpy(v.data(),&h,124);
    BYTE pixels[]={0,0,255,255,0,255,0,128,255,0,0,0,20,40,60,255};memcpy(v.data()+124,pixels,16);return v;
}
static Images offerImage(UINT id,const std::vector<BYTE>& bytes){return {{id,std::make_shared<const std::vector<BYTE>>(bytes)}};}
static std::vector<BYTE> payload=sourceDib();
static UINT imageReply(CliprdrServerContext* c,const CLIPRDR_FORMAT_DATA_REQUEST*){++requests;CLIPRDR_FORMAT_DATA_RESPONSE r{};r.common.msgFlags=CB_RESPONSE_OK;r.common.dataLen=UINT32(payload.size());r.requestedFormatData=payload.data();return onDataResponse(c,&r);}
int main(){
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    UINT png=RegisterClipboardFormatW(L"PNG"),width=0,height=0;auto input=sourceDib();Images images=offerImage(CF_DIBV5,input);
    assert(normalizeImages(images,png,width,height)==S_OK&&width==2&&height==2&&images.size()==3);
    assert(!memcmp(images.at(CF_DIBV5)->data()+124,input.data()+124,16));
    assert(packedDibLength(images.at(CF_DIB)->data(),images.at(CF_DIB)->size(),CF_DIB)==images.at(CF_DIB)->size());
    assert(packedDibLength(images.at(CF_DIBV5)->data(),images.at(CF_DIBV5)->size(),CF_DIBV5)==images.at(CF_DIBV5)->size());
    const BYTE* legacy=images.at(CF_DIB)->data()+40;assert(legacy[0]==0&&legacy[2]==255&&legacy[3]==127&&legacy[4]==255&&legacy[5]==127&&legacy[8]==255&&legacy[9]==255&&legacy[10]==255);
    puts("PASS actual WIC DIBV5 conversion preserves pixels/alpha and composites legacy DIB onto white");
    ImageCom<IWICImagingFactory> factory;assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IWICImagingFactory,(void**)factory.out())));
    std::vector<BYTE> decoded;assert(imagePixels(factory.p,png,png,*images.at(png),width,height,decoded)==S_OK);assert(decoded.size()==16&&!memcmp(decoded.data(),input.data()+124,16));
    puts("PASS generated PNG decodes to the exact original BGRA pixels with Windows decoder");
    Images pngOnly=offerImage(png,*images.at(png));assert(normalizeImages(pngOnly,png,width,height)==S_OK&&pngOnly.size()==3);assert(*pngOnly.at(png)==*images.at(png));
    puts("PASS PNG-only incoming image gains DIB formats and normalization is deterministic");
    auto bad=*images.at(png);bad[bad.size()/2]^=0x7f;Images fallback=offerImage(png,bad);fallback[CF_DIBV5]=std::make_shared<const std::vector<BYTE>>(input);assert(normalizeImages(fallback,png,width,height)==S_OK);assert(*fallback.at(png)==*images.at(png));
    Images invalid=offerImage(png,{1,2,3,4});auto held=invalid.at(png);assert(FAILED(normalizeImages(invalid,png,width,height))&&invalid.size()==1&&invalid.at(png)==held);
    auto huge=input;LONG big=32768;memcpy(huge.data()+4,&big,4);memcpy(huge.data()+8,&big,4);Images tooBig=offerImage(CF_DIBV5,huge);assert(FAILED(normalizeImages(tooBig,png,width,height)));
    puts("PASS corrupt PNG falls back to valid DIB; invalid/oversized input preserves original snapshot");
    auto s=std::make_shared<State>();s->active=true;s->window=(HWND)1;Bridge bridge{s};CliprdrServerContext channel{};channel.custom=&bridge;channel.ServerFormatDataRequest=imageReply;s->channel=&channel;Window w{s};
    offer(w);w.incoming->text=0;w.incoming->images[CF_DIBV5]=CF_DIBV5;publishFailures=1;applyIncoming(w);assert(w.prepared&&w.images.size()==3);unsigned count=requests;applyIncoming(w);assert(requests==count&&!w.incoming&&clipImages.count(png));
    IEnumFORMATETC* e=nullptr;assert(w.remote->EnumFormatEtc(DATADIR_GET,&e)==S_OK);FORMATETC f{};ULONG got=0;assert(e->Next(1,&f,&got)==S_OK&&f.cfFormat==png);e->Release();
    puts("PASS bridge normalizes before publishing, enumerates PNG first, and retries without refetch");
    unsigned publishedBefore=published;offer(w);w.incoming->text=0;w.incoming->images[CF_DIBV5]=CF_DIBV5;applyIncoming(w);assert(published==publishedBefore&&!w.incoming);
    puts("PASS normalized duplicate image offer preserves clipboard ownership without echo");
    release(w);s->channel=nullptr;for(auto& item:clipImages)GlobalFree(item.second);clipImages.clear();if(clipText)GlobalFree(clipText);
    // COM references above are released before process shutdown; keep apartment alive.
}
