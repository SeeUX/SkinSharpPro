#include "Bridge.h"
#include <cstring>
namespace {
thread_local int lastStatus{};
struct Args {
    int count;
    PMDATA_INF values;
    bool present(int i) const { return values && i>=0 && i<count && values[i].m_dtDataType!=_SDT_NULL; }
    int number(int index,int fallback=0) const {
        return present(index)?values[index].m_int:fallback;
    }
    const char* text(int index) const {
        return present(index)?values[index].m_pText:nullptr;
    }
    HWND window(int i=0)const {return reinterpret_cast<HWND>(number(i));}
    bool flag(int i,bool fallback=false)const {return present(i)?values[i].m_bool!=BL_FALSE:fallback;}
    const char* password()const {
        const char* value=text(1);
        return value && *value?value:nullptr;
    }
};
void done(PMDATA_INF result,int code){
    lastStatus=code;
    result->m_bool=code==SRET_OK?BL_TRUE:BL_FALSE;
    result->m_dtDataType=DWORD(SDT_BOOL);
}
void integerResult(PMDATA_INF result,int value){
    result->m_int=value;
    result->m_dtDataType=DWORD(SDT_INT);
}
int loadBytes(const Args& args){
    const BYTE* data=args.present(0)?args.values[0].m_pBin:nullptr;
    if(!data)return SRET_ERROR_PARAM;
    // The E SDK prefixes SDT_BIN with its rank and element count.
    DWORD meta[2]{};
    std::memcpy(meta,data,sizeof(meta));
    if(meta[0]!=1 || !meta[1] || meta[1]>64u*1024*1024)return SRET_ERROR_PARAM;
    return SkinH_AttachRes(args.values[0].m_pBin+sizeof(meta),meta[1],args.password(),
                           args.number(2),args.number(3),args.number(4));
}
int font(const Args& args){
    const int size=args.number(1,14),weight=args.number(2,400);
    if(!args.text(0) || !*args.text(0) || size<=0 || size>512 || weight<0 || weight>1000)return SRET_ERROR_PARAM;
    LOGFONTW face{};
    face.lfHeight=-size;
    face.lfWeight=weight;
    face.lfItalic=args.flag(3);
    face.lfUnderline=args.flag(4);
    face.lfCharSet=DEFAULT_CHARSET;
    if(!MultiByteToWideChar(936,MB_ERR_INVALID_CHARS,args.text(0),-1,face.lfFaceName,LF_FACESIZE))
        return SRET_ERROR_PARAM;
    return SkinH_SetTitleFontW(args.window(5),SKINH_TITLE_CUSTOM,&face);
}
bool alpha(int n){return n>=0 && n<=255;}
int color(const Args& args,bool background){
    const int c=args.number(1);
    if(!background && c==-1)return SkinH_SetForeColor(args.window(),-1,-1,-1);
    if(c<0 || c>0xffffff)return SRET_ERROR_PARAM;
    return (background?SkinH_SetBackColor:SkinH_SetForeColor)(args.window(),GetRValue(c),GetGValue(c),GetBValue(c));
}
}
extern "C" INT WINAPI skinsharppro_Notify(INT msg,DWORD,DWORD){
    if(msg==NL_FREE_LIB_DATA || msg==NL_UNLOAD_FROM_IDE){
        SkinH_Free();
        lastStatus=0;
        return NR_OK;
    }
    return msg==NL_SYS_NOTIFY_FUNCTION?NR_OK:NR_ERR;
}

#define CMD(id) extern "C" void __cdecl skinsharppro_##id(PMDATA_INF result,INT count,PMDATA_INF values)
#define RESULT(id,expr) CMD(id){const Args args{count,values};done(result,(expr));}

RESULT(LoadFile, SkinH_AttachExt(args.text(0),args.password(),args.number(2),args.number(3),args.number(4)))
RESULT(LoadBytes,loadBytes(args))
CMD(Detach){done(result,SkinH_Detach());}
CMD(Free){done(result,SkinH_Free());}
RESULT(Automatic,SkinH_SetMode(args.flag(0)))
RESULT(AttachWindow,SkinH_AttachWindow(args.window(),args.flag(1,true)))
RESULT(DetachWindow,SkinH_DetachWindow(args.window(),args.flag(1,true)))
RESULT(Adjust,SkinH_AdjustHSV(args.number(0),args.number(1),args.number(2)))
RESULT(Smooth,SkinH_SetSmoothGradient(args.flag(0)))
RESULT(Buffer,SkinH_SetDoubleBuffer(args.flag(0)))
CMD(TitleStyle){
    const Args args{count,values};
    const int mode=args.number(0);
    const int style=mode==0?SKINH_TITLE_SYSTEM:mode==1?SKINH_TITLE_SKINSHARP:SKINH_TITLE_INHERIT;
    done(result,(mode<0 || mode>2)?SRET_ERROR_PARAM:SkinH_SetTitleFontW(args.window(1),style,nullptr));
}
RESULT(TitleFont,font(args))
RESULT(Movable,SkinH_SetWindowMovable(args.window(),args.flag(1)))
RESULT(Alpha,alpha(args.number(1))?SkinH_SetWindowAlpha(args.window(),args.number(1)):SRET_ERROR_PARAM)
RESULT(BackColor,color(args,true))
RESULT(ForeColor,color(args,false))
RESULT(Shadow,SkinH_SetAero(args.flag(0)))
RESULT(MenuAlpha,alpha(args.number(0))?SkinH_SetMenuAlpha(args.number(0)):SRET_ERROR_PARAM)
RESULT(Tab,SkinH_EnableTabCtrlItem(args.window(),args.number(1),args.flag(2))?SRET_OK:SRET_ERROR)
CMD(Metric){
    const int index=Args{count,values}.number(0,-1);
    lastStatus=index<0||index>24?SRET_ERROR_PARAM:SRET_OK;
    integerResult(result,SkinH_GetIntMetric(index));
}
CMD(Nine){
    const Args args{count,values};
    auto dc=reinterpret_cast<HDC>(args.number(0));
    done(result,SkinH_NineBlt(dc,args.number(1),args.number(2),args.number(3),args.number(4),args.number(5))
        ?SRET_OK:SRET_ERROR);
}
CMD(LastResult){integerResult(result,lastStatus);}
