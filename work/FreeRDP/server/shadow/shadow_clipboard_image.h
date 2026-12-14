// Bounded packed clipboard images. No HBITMAP handles cross the wire.
// PNG is transported unchanged; these are structural checks, not a PNG decoder.
#pragma once
namespace whdclip {
constexpr size_t MAX_IMAGE = 64 * 1024 * 1024, MAX_IMAGES = 128 * 1024 * 1024;
using Images = std::map<UINT,std::shared_ptr<const std::vector<BYTE>>>;
static UINT32 imageU32(const BYTE* p){UINT32 n;memcpy(&n,p,4);return n;}
static UINT32 imageBE32(const BYTE* p){return (UINT32(p[0])<<24)|(UINT32(p[1])<<16)|(UINT32(p[2])<<8)|p[3];}
static bool imageMask(UINT32 mask,WORD bits){
    if(!mask||(bits<32&&(mask>>bits)))return false;
    while(!(mask&1))mask>>=1;return (mask&(mask+1))==0;
}
static size_t packedDibLength(const BYTE* p,size_t size,UINT format){
    if(!p||size<sizeof(BITMAPINFOHEADER)||size>MAX_IMAGE)return 0;
    BITMAPINFOHEADER h{};memcpy(&h,p,sizeof(h));
    if((h.biSize!=40&&h.biSize!=108&&h.biSize!=124)||h.biSize>size||(format==CF_DIBV5&&h.biSize!=124))return 0;
    const UINT64 height=h.biHeight<0?UINT64(-INT64(h.biHeight)):UINT64(h.biHeight);
    if(h.biPlanes!=1||h.biWidth<=0||h.biWidth>32768||!height||height>32768)return 0;
    if(h.biBitCount!=1&&h.biBitCount!=4&&h.biBitCount!=8&&h.biBitCount!=16&&h.biBitCount!=24&&h.biBitCount!=32)return 0;
    if(h.biCompression!=BI_RGB&&h.biCompression!=BI_BITFIELDS)return 0;
    UINT64 offset=h.biSize;
    if(h.biCompression==BI_BITFIELDS){
        if(h.biBitCount!=16&&h.biBitCount!=32)return 0;
        if(h.biSize==40)offset+=12;
        if(offset>size)return 0;
        UINT32 red=imageU32(p+40),green=imageU32(p+44),blue=imageU32(p+48);
        if(!imageMask(red,h.biBitCount)||!imageMask(green,h.biBitCount)||!imageMask(blue,h.biBitCount)||(red&green)||(red&blue)||(green&blue))return 0;
        if(h.biSize>=108){UINT32 alpha=imageU32(p+52);if(alpha&&(!imageMask(alpha,h.biBitCount)||(alpha&(red|green|blue))))return 0;}
    }
    if(h.biSize>=108){
        UINT32 cs=imageU32(p+56);
        // Never forward a linked profile path or an embedded-profile packed DIB.
        if(cs==PROFILE_LINKED||cs==PROFILE_EMBEDDED)return 0;
    }
    if(h.biSize==124&&(imageU32(p+112)||imageU32(p+116)))return 0;
    UINT64 colors=h.biClrUsed;
    if(h.biBitCount<=8){if(colors>(UINT64(1)<<h.biBitCount))return 0;if(!colors)colors=UINT64(1)<<h.biBitCount;}
    else if(colors>256)return 0;
    offset+=colors*4;
    UINT64 stride=((UINT64(h.biWidth)*h.biBitCount+31)/32)*4,pixels=stride*height;
    if(h.biSizeImage&&h.biSizeImage!=pixels)return 0;
    if(offset+pixels>size||offset+pixels>MAX_IMAGE)return 0;
    return size_t(offset+pixels);
}
static size_t packedPngLength(const BYTE* p,size_t size){
    static const BYTE signature[]={137,80,78,71,13,10,26,10};
    if(!p||size<57||size>MAX_IMAGE||memcmp(p,signature,8))return 0;
    size_t pos=8;bool header=false,data=false;
    while(pos<=size-12){
        UINT32 length=imageBE32(p+pos);const BYTE* type=p+pos+4;
        if(length>size-pos-12)return 0;
        if(!header){
            if(memcmp(type,"IHDR",4)||length!=13)return 0;
            UINT32 width=imageBE32(p+pos+8),height=imageBE32(p+pos+12);
            BYTE depth=p[pos+16],color=p[pos+17];
            bool validDepth=(color==0&&(depth==1||depth==2||depth==4||depth==8||depth==16))||
                (color==3&&(depth==1||depth==2||depth==4||depth==8))||
                ((color==2||color==4||color==6)&&(depth==8||depth==16));
            if(!width||!height||width>32768||height>32768||!validDepth||UINT64(width)*height*(depth==16?8:4)>MAX_IMAGE||p[pos+18]||p[pos+19]||p[pos+20]>1)return 0;
            header=true;
        }else if(!memcmp(type,"IHDR",4))return 0;
        if(!memcmp(type,"IDAT",4))data=true;
        if(!memcmp(type,"IEND",4))return data&&length==0?pos+12:0;
        pos+=size_t(length)+12;
    }
    return 0;
}
static size_t imageLength(UINT format,UINT png,const BYTE* p,size_t size){
    if(format==CF_DIB||format==CF_DIBV5)return packedDibLength(p,size,format);
    return format==png?packedPngLength(p,size):0;
}
static std::shared_ptr<const std::vector<BYTE>> readImage(HGLOBAL h,UINT format,UINT png){
    size_t size=h?GlobalSize(h):0;if(!size||size>MAX_IMAGE)return {};
    auto* p=static_cast<const BYTE*>(GlobalLock(h));if(!p)return {};
    size_t length=imageLength(format,png,p,size);
    std::shared_ptr<const std::vector<BYTE>> result;
    if(length)result=std::make_shared<const std::vector<BYTE>>(p,p+length);
    GlobalUnlock(h);return result;
}
}
