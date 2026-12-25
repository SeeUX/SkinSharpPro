#include "../Bridge.h"
#include <commctrl.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>
#include <fstream>
#include <iterator>
#include <string>
#include <set>
#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);return 1;} }while(0)
namespace {
enum Index{
#define COMMAND(id,...) id,
#include "../CommandList.inc"
#undef COMMAND
    Commands
};
PFN_EXECUTE_CMD direct[]={
#define COMMAND(id,...) skinsharppro_##id,
#include "../CommandList.inc"
#undef COMMAND
};
const char* expected[]={
#define COMMAND(id,...) "skinsharppro_" #id,
#include "../CommandList.inc"
#undef COMMAND
};
MDATA_INF num(int n){
    MDATA_INF a{};a.m_int=n;a.m_dtDataType=DWORD(SDT_INT);return a;
}
MDATA_INF yes(bool b){
    auto a=num(b?BL_TRUE:BL_FALSE);a.m_dtDataType=DWORD(SDT_BOOL);return a;
}
MDATA_INF str(const char* s){
    MDATA_INF a{};a.m_pText=const_cast<char*>(s);a.m_dtDataType=DWORD(SDT_TEXT);return a;
}
int run(PFN_EXECUTE_CMD* table,PFN_NOTIFY_LIB notify){
    auto call=[&](Index i,std::initializer_list<MDATA_INF> args={}) {
        MDATA_INF result{};
        std::vector<MDATA_INF> copy(args);
        table[i](&result,(int)copy.size(),copy.data());
        return result.m_int;
    };
    REQUIRE(notify(NL_SYS_NOTIFY_FUNCTION,0,0)==NR_OK);
    HWND w=CreateWindowExW(0,L"STATIC",L"SkinSharpPro",WS_OVERLAPPEDWINDOW,0,0,364,210,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    REQUIRE(w);
    WNDCLASSW cls{};cls.lpfnWndProc=DefWindowProcW;cls.lpszClassName=L"ETest";cls.hInstance=GetModuleHandleW(nullptr);
    if(!GetClassInfoW(cls.hInstance,cls.lpszClassName,&cls))REQUIRE(RegisterClassW(&cls));
    DestroyWindow(w);
    w=CreateWindowW(L"ETest",L"SkinSharpPro",WS_OVERLAPPEDWINDOW,0,0,364,210,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    REQUIRE(w);
    HWND tab=CreateWindowW(WC_TABCONTROLW,L"",WS_CHILD,10,10,200,100,w,nullptr,GetModuleHandleW(nullptr),nullptr);
    REQUIRE(tab);
    auto handle=num((int)w);
    REQUIRE(call(Automatic,{yes(false)})==BL_TRUE);
    REQUIRE(call(LoadFile,{str("missing.she")})==BL_FALSE && call(LastResult)==SRET_ERROR);
    REQUIRE(call(LoadFile,{str("..\\SkinSharpPro\\examples\\skins\\banner.she"),{},{},{},{}})==BL_TRUE);
    REQUIRE(call(Metric,{num(13)})==25 && call(LastResult)==0);
    REQUIRE(call(AttachWindow,{handle,{}})==BL_TRUE);
    REQUIRE(GetWindowLongW(w,GWL_EXSTYLE)&WS_EX_COMPOSITED);
    REQUIRE(call(Buffer,{yes(false)})==BL_TRUE && !(GetWindowLongW(w,GWL_EXSTYLE)&WS_EX_COMPOSITED));
    REQUIRE(call(Buffer,{yes(true)})==BL_TRUE);
    REQUIRE(call(Smooth,{yes(true)})==BL_TRUE);
    REQUIRE(call(TitleStyle,{num(1),handle})==BL_TRUE);
    REQUIRE(call(TitleStyle,{num(0),handle})==BL_TRUE);
    REQUIRE(call(TitleStyle,{num(2),handle})==BL_TRUE);
    REQUIRE(call(TitleFont,{str("Arial"),num(14),num(400),yes(true),{},handle})==BL_TRUE);
    REQUIRE(call(Tab,{num((int)tab),num(0),yes(false)})==BL_TRUE);
    REQUIRE(call(Adjust,{num(40),num(10),num(-30)})==BL_TRUE);
    REQUIRE(call(Movable,{handle,yes(false)})==BL_TRUE);
    REQUIRE(call(BackColor,{handle,num(RGB(24,100,128))})==BL_TRUE);
    REQUIRE(call(ForeColor,{handle,num(-1)})==BL_TRUE);
    REQUIRE(call(Alpha,{handle,num(270)})==BL_FALSE && call(LastResult)==SRET_ERROR_PARAM);
    REQUIRE(call(Alpha,{handle,num(255)})==BL_TRUE);
    REQUIRE(call(MenuAlpha,{num(235)})==BL_TRUE);
    REQUIRE(call(Shadow,{yes(false)})==BL_TRUE);
    REQUIRE(call(DetachWindow,{handle})==BL_TRUE);
    REQUIRE(call(Detach)==BL_TRUE);
    REQUIRE(call(Automatic,{yes(true)})==BL_TRUE);
    std::ifstream data("..\\SkinSharpPro\\examples\\skins\\black.she",std::ios::binary);
    std::vector<BYTE> bytes(8);
    bytes.insert(bytes.end(),std::istreambuf_iterator<char>(data),{});
    REQUIRE(bytes.size()>8);
    DWORD meta[2]={1,DWORD(bytes.size()-8)};
    memcpy(bytes.data(),meta,8);
    MDATA_INF bin{};bin.m_dtDataType=DWORD(SDT_BIN);bin.m_pBin=bytes.data();
    REQUIRE(call(LoadBytes,{bin,{},{},{},{}})==BL_TRUE);
    REQUIRE(call(Metric,{num(13)})==20);
    REQUIRE(call(LoadBytes,{{}})==BL_FALSE && call(LastResult)==SRET_ERROR_PARAM);
    REQUIRE(call(Metric,{num(13)})==20);
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP bitmap=CreateBitmap(200,40,1,32,nullptr);
    auto old=SelectObject(dc,bitmap);
    PatBlt(dc,0,0,200,40,BLACKNESS);
    REQUIRE(call(Nine,{num((int)dc),num(0),num(0),num(200),num(40),num(71)})==BL_TRUE);
    REQUIRE(GetPixel(dc,80,20)!=0 && GetPixel(dc,80,20)!=CLR_INVALID);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
    REQUIRE(call(Free)==BL_TRUE);
    REQUIRE(call(LoadBytes,{bin})==BL_TRUE);
    REQUIRE(notify(NL_FREE_LIB_DATA,0,0)==NR_OK);
    REQUIRE(!(GetWindowLongW(w,GWL_EXSTYLE)&WS_EX_COMPOSITED));
    REQUIRE(call(Metric,{num(13)})==0);
    DestroyWindow(w);
    return 0;
}
}
int wmain(int argc,wchar_t** argv){
    INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_WIN95_CLASSES}; InitCommonControlsEx(&ic);
    if(argc==1){
        REQUIRE(!GetModuleHandleW(L"skinsharppro.fne") && !GetModuleHandleW(L"SkinH_VC.dll"));
        REQUIRE(run(direct,skinsharppro_Notify)==0);
        puts("PASS static 22 commands");
        return 0;
    }
    HMODULE module=LoadLibraryW(argv[1]);REQUIRE(module);
    auto get=(PFN_GET_LIB_INFO)GetProcAddress(module,"GetNewInf");REQUIRE(get);
    PLIB_INFO lib=get();
    REQUIRE(lib && lib->m_dwLibFormatVer==LIB_FORMAT_VER && lib->m_nCmdCount==Commands);
    REQUIRE(lib->m_nCategoryCount==4 && lib->m_nLanguage==1);
    REQUIRE(strlen(lib->m_szGuid)==32 && lib->m_pfnNotify);
    auto names=(const char**)lib->m_pfnNotify(NL_GET_CMD_FUNC_NAMES,0,0);
    auto name=(const char*)lib->m_pfnNotify(NL_GET_NOTIFY_LIB_FUNC_NAME,0,0);
    auto dep=(const char*)lib->m_pfnNotify(NL_GET_DEPENDENT_LIBS,0,0);
    REQUIRE(names && name && dep && !strcmp(name,"skinsharppro_Notify"));
    std::set<std::string> seen;
    FILE* report=fopen("obj/commands.gbk","wb");REQUIRE(report);
    for(int i=0;i<Commands;i++){
        auto& c=lib->m_pBeginCmdInfo[i];
        REQUIRE(!strcmp(names[i],expected[i]) && lib->m_pCmdsFunc[i]);
        REQUIRE(c.m_shtCategory>=1 && c.m_shtCategory<=4 && c.m_szName && c.m_szExplain);
        REQUIRE(seen.insert(c.m_szName).second);
        fprintf(report,"%s (",c.m_szName);
        for(int j=0;j<c.m_nArgCount;j++){
            auto& a=c.m_pBeginArgInfo[j];
            const bool optional=a.m_dwState&AS_DEFAULT_VALUE_IS_EMPTY;
            fprintf(report,"%s%s%s%s",j?", ":"",optional?"[":"",a.m_szName,optional?"]":"");
        }
        fprintf(report,") %s\n",c.m_szExplain);
    }
    fclose(report);
    REQUIRE(run(lib->m_pCmdsFunc,lib->m_pfnNotify)==0);
    FreeLibrary(module);
    puts("PASS FNE 22 commands, metadata, static names and cleanup");
    return 0;
}
