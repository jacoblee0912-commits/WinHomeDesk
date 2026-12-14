// Decode clipboard pixels and rebuild metadata-free PNG + compatible DIBs.
// Runs on the existing clipboard STA; no clipboard access or file/network I/O.
#pragma once
#include <wincodec.h>
namespace whdclip {
template<class T> struct ImageCom {
    T* p=nullptr;
    ~ImageCom(){if(p)p->Release();}
    T** out(){return &p;} T* operator->()const{return p;}
    ImageCom()=default;ImageCom(const ImageCom&)=delete;ImageCom& operator=(const ImageCom&)=delete;
};
static HRESULT imagePixels(IWICImagingFactory* factory,UINT format,UINT png,
                           const std::vector<BYTE>& input,UINT& width,UINT& height,std::vector<BYTE>& pixels){
    size_t length=imageLength(format,png,input.data(),input.size());if(!length)return E_INVALIDARG;
    std::vector<BYTE> bmp;const BYTE* source=input.data();size_t size=length;
    if(format!=png){
        BITMAPINFOHEADER h{};memcpy(&h,source,sizeof(h));
        UINT64 rows=h.biHeight<0?-INT64(h.biHeight):h.biHeight;
        size_t pixelBytes=size_t(((UINT64(h.biWidth)*h.biBitCount+31)/32)*4*rows);
        BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfSize=DWORD(sizeof(file)+length);
        file.bfOffBits=DWORD(sizeof(file)+length-pixelBytes);
        bmp.resize(file.bfSize);memcpy(bmp.data(),&file,sizeof(file));memcpy(bmp.data()+sizeof(file),source,length);
        source=bmp.data();size=bmp.size();
    }
    ImageCom<IWICStream> stream;ImageCom<IWICBitmapDecoder> decoder;ImageCom<IWICBitmapFrameDecode> frame;ImageCom<IWICFormatConverter> converter;
    HRESULT hr=factory->CreateStream(stream.out());if(FAILED(hr))return hr;
    hr=stream->InitializeFromMemory(const_cast<BYTE*>(source),DWORD(size));if(FAILED(hr))return hr;
    hr=factory->CreateDecoderFromStream(stream.p,&GUID_VendorMicrosoft,WICDecodeMetadataCacheOnDemand,decoder.out());if(FAILED(hr))return hr;
    hr=decoder->GetFrame(0,frame.out());if(FAILED(hr))return hr;
    hr=frame->GetSize(&width,&height);if(FAILED(hr))return hr;
    // Account for decoded pixels before invoking a converter or allocating a buffer.
    if(!width||!height||width>32768||height>32768||UINT64(width)*height*4>MAX_IMAGE-124)return E_INVALIDARG;
    hr=factory->CreateFormatConverter(converter.out());if(FAILED(hr))return hr;
    hr=converter->Initialize(frame.p,GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom);if(FAILED(hr))return hr;
    pixels.resize(size_t(width)*height*4);
    return converter->CopyPixels(nullptr,width*4,UINT(pixels.size()),pixels.data());
}
static HRESULT encodeImagePng(IWICImagingFactory* factory,UINT width,UINT height,
                              std::vector<BYTE>& pixels,std::vector<BYTE>& png){
    ImageCom<IStream> stream;ImageCom<IWICBitmapEncoder> encoder;ImageCom<IWICBitmapFrameEncode> frame;ImageCom<IWICBitmap> bitmap;
    HRESULT hr=CreateStreamOnHGlobal(nullptr,TRUE,stream.out());if(FAILED(hr))return hr;
    hr=factory->CreateEncoder(GUID_ContainerFormatPng,&GUID_VendorMicrosoft,encoder.out());if(FAILED(hr))return hr;
    hr=encoder->Initialize(stream.p,WICBitmapEncoderNoCache);if(FAILED(hr))return hr;
    hr=encoder->CreateNewFrame(frame.out(),nullptr);if(FAILED(hr))return hr;
    hr=frame->Initialize(nullptr);if(FAILED(hr))return hr;
    hr=frame->SetSize(width,height);if(FAILED(hr))return hr;
    hr=frame->SetResolution(96,96);if(FAILED(hr))return hr;
    WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
    hr=frame->SetPixelFormat(&format);if(FAILED(hr))return hr;
    hr=factory->CreateBitmapFromMemory(width,height,GUID_WICPixelFormat32bppBGRA,width*4,UINT(pixels.size()),pixels.data(),bitmap.out());if(FAILED(hr))return hr;
    // WriteSource handles an encoder's negotiated RGBA/BGRA layout.
    hr=frame->WriteSource(bitmap.p,nullptr);if(FAILED(hr))return hr;
    hr=frame->Commit();if(FAILED(hr))return hr;
    hr=encoder->Commit();if(FAILED(hr))return hr;
    STATSTG stat{};hr=stream->Stat(&stat,STATFLAG_NONAME);if(FAILED(hr))return hr;
    if(!stat.cbSize.QuadPart||stat.cbSize.QuadPart>MAX_IMAGE)return E_OUTOFMEMORY;
    LARGE_INTEGER zero{};hr=stream->Seek(zero,STREAM_SEEK_SET,nullptr);if(FAILED(hr))return hr;
    png.resize(size_t(stat.cbSize.QuadPart));ULONG read=0;
    hr=stream->Read(png.data(),ULONG(png.size()),&read);if(FAILED(hr)||read!=png.size())return E_FAIL;
    return packedPngLength(png.data(),png.size())==png.size()?S_OK:E_FAIL;
}
static HRESULT normalizeImages(Images& images,UINT png,UINT& width,UINT& height){
    if(images.empty()||!png)return E_INVALIDARG;
    ImageCom<IWICImagingFactory> factory;
    HRESULT hr=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IWICImagingFactory,reinterpret_cast<void**>(factory.out()));if(FAILED(hr))return hr;
    std::vector<BYTE> pixels,encoded;
    // Prefer lossless alpha-bearing PNG; a bad PNG can fall back to a valid DIB.
    hr=E_FAIL;
    for(UINT format:{png,UINT(CF_DIBV5),UINT(CF_DIB)}){
        auto i=images.find(format);if(i==images.end())continue;
        hr=imagePixels(factory.p,format,png,*i->second,width,height,pixels);if(SUCCEEDED(hr))break;
    }
    if(FAILED(hr))return hr;
    hr=encodeImagePng(factory.p,width,height,pixels,encoded);if(FAILED(hr))return hr;
    UINT stride24=(width*3+3)&~3u;
    size_t v5Size=124+pixels.size(),dibSize=40+size_t(stride24)*height;
    if(encoded.size()+v5Size+dibSize>MAX_IMAGES)return E_OUTOFMEMORY;
    BITMAPV5HEADER v5{};v5.bV5Size=124;v5.bV5Width=width;v5.bV5Height=-LONG(height);v5.bV5Planes=1;v5.bV5BitCount=32;
    v5.bV5Compression=BI_BITFIELDS;v5.bV5SizeImage=DWORD(pixels.size());v5.bV5RedMask=0xff0000;v5.bV5GreenMask=0xff00;v5.bV5BlueMask=0xff;v5.bV5AlphaMask=0xff000000;v5.bV5CSType=LCS_sRGB;v5.bV5Intent=LCS_GM_IMAGES;
    std::vector<BYTE> dibv5(v5Size);memcpy(dibv5.data(),&v5,124);memcpy(dibv5.data()+124,pixels.data(),pixels.size());
    BITMAPINFOHEADER h{};h.biSize=40;h.biWidth=width;h.biHeight=-LONG(height);h.biPlanes=1;h.biBitCount=24;h.biSizeImage=stride24*height;
    std::vector<BYTE> dib(dibSize,0);memcpy(dib.data(),&h,40);
    // Legacy CF_DIB has no alpha: composite onto white. PNG/DIBV5 keep alpha.
    for(UINT y=0;y<height;++y)for(UINT x=0;x<width;++x){const BYTE* p=pixels.data()+(size_t(y)*width+x)*4;BYTE* d=dib.data()+40+size_t(y)*stride24+x*3;
        for(unsigned c=0;c<3;++c)d[c]=BYTE((unsigned(p[c])*p[3]+255u*(255u-p[3])+127)/255);}
    Images result;result[png]=std::make_shared<const std::vector<BYTE>>(std::move(encoded));result[CF_DIBV5]=std::make_shared<const std::vector<BYTE>>(std::move(dibv5));result[CF_DIB]=std::make_shared<const std::vector<BYTE>>(std::move(dib));
    images.swap(result);return S_OK;
}
}
