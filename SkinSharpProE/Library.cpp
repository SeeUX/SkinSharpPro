#include "Bridge.h"
#include <iterator>

namespace {
constexpr DWORD integer=DWORD(SDT_INT),boolean=DWORD(SDT_BOOL),text=DWORD(SDT_TEXT),binary=DWORD(SDT_BIN);
ARG_INFO arg(const char* name,DWORD type,const char* description,bool optional=false){
    return {const_cast<char*>(name),const_cast<char*>(description),0,0,type,0,
        optional?DWORD(AS_DEFAULT_VALUE_IS_EMPTY):0u};
}
const auto hwnd=arg("窗口句柄",integer,"用窗口或控件的取窗口句柄方法取得。");
const auto target=arg("窗口句柄",integer,"省略或零表示当前界面线程的所有窗口。",true);
const auto enabled=arg("启用",boolean,"真表示启用，假表示关闭。");
const auto pass=arg("密码",text,"未设置密码时请留空。",true);
const auto hue=arg("色相",integer,"负180到180，默认零。",true);
const auto sat=arg("饱和度",integer,"负100到100，默认零。",true);
const auto light=arg("亮度",integer,"负100到100，默认零。",true);
const auto opacity=arg("不透明度",integer,"取值为0到255。");
ARG_INFO fileArgs[]={arg("皮肤路径",text,"SHE 文件的完整路径。"),pass,hue,sat,light};
ARG_INFO bytesArgs[]={arg("皮肤数据",binary,"SHE 文件的完整字节集。"),pass,hue,sat,light};
ARG_INFO enableArgs[]={enabled};
ARG_INFO windowArgs[]={hwnd,arg("包含子控件",boolean,"默认真。",true)};
ARG_INFO hsvArgs[]={hue,sat,light};
ARG_INFO titleArgs[]={arg("样式",integer,"0 系统字体，1 SkinSharp 粗体，2 清除单个窗口的覆盖设置。"),target};
ARG_INFO faceArgs[]={arg("字体名称",text,"例如微软雅黑。"),arg("像素高度",integer,"正数，默认14。",true),
    arg("字重",integer,"0到1000，常规400，粗体700。",true),arg("斜体",boolean,"默认假。",true),
    arg("下划线",boolean,"默认假。",true),target};
ARG_INFO winFlagArgs[]={hwnd,enabled};
ARG_INFO alphaArgs[]={hwnd,opacity};
ARG_INFO colorArgs[]={hwnd,arg("颜色值",integer,"使用易语言的颜色值。")};
ARG_INFO menuAlphaArgs[]={opacity};
ARG_INFO tabArgs[]={hwnd,arg("子夹索引",integer,"第一个子夹的索引为零。"),enabled};
ARG_INFO metricArgs[]={arg("索引",integer,"有效范围为0到24。")};
ARG_INFO nineArgs[]={arg("设备环境",integer,"有效的绘图设备环境句柄。"),arg("左边",integer,"左坐标。"),
    arg("顶边",integer,"上坐标。"),arg("右边",integer,"右坐标，不含右边界。"),
    arg("底边",integer,"下坐标，不含下边界。"),arg("图块索引",integer,"有效范围为0到301。")};
struct Args{int count;ARG_INFO* data;};
constexpr Args noArgs{0,nullptr};
template<size_t N> Args params(ARG_INFO (&a)[N]){return {int(N),a};}
Args params(Args args){return args;}
CMD_INFO describe(const char* name,const char* english,SHORT category,DWORD type,Args args,const char* help){
    return {const_cast<char*>(name),const_cast<char*>(english),const_cast<char*>(help),category,
        WORD(_CMD_OS(__OS_WIN)),type,0,LVL_SIMPLE,0,0,args.count,args.data};
}
CMD_INFO commands[]={
#define COMMAND(id,name,group,kind,args,desc) describe(name,"SkinPro" #id,group,kind,params(args),desc),
#include "CommandList.inc"
#undef COMMAND
};
PFN_EXECUTE_CMD functions[]={
#define COMMAND(id,...) skinsharppro_##id,
#include "CommandList.inc"
#undef COMMAND
};
const char* symbols[]={
#define COMMAND(id,...) "skinsharppro_" #id,
#include "CommandList.inc"
#undef COMMAND
};
static_assert(std::size(commands)==std::size(functions) && std::size(symbols)==std::size(commands));
INT WINAPI notify(INT msg,DWORD w,DWORD l){
    switch(msg){
    case NL_GET_CMD_FUNC_NAMES:return reinterpret_cast<INT>(symbols);
    case NL_GET_NOTIFY_LIB_FUNC_NAME:return reinterpret_cast<INT>("skinsharppro_Notify");
    case NL_GET_DEPENDENT_LIBS:{
        static const char libs[]="comctl32.lib\0msimg32.lib\0msvfw32.lib\0bcrypt.lib\0dwmapi.lib\0";
        return reinterpret_cast<INT>(libs);
    }
    default:return skinsharppro_Notify(msg,w,l);
    }
}
char guid[]="DD9FF366DB9E4B5AB217A6842DC13DFD";
char name[]="SkinSharpPro 换肤支持库";
char description[]="Win32 窗口和控件换肤，支持 SHE 文件、字节集、调色、平滑渐变、标题字体和双缓冲。支持静态编译。";
char author[]="SkinSharpPro";
char categories[]="0000皮肤管理\0" "0000外观设置\0" "0000窗口与控件\0" "0000绘图与查询\0";
LIB_INFO info=[](){
    LIB_INFO value{};
    value.m_dwLibFormatVer=LIB_FORMAT_VER;
    value.m_szGuid=guid;
    value.m_nMajorVersion=1;
    value.m_nMinorVersion=0;
    value.m_nBuildNumber=7;
    value.m_nRqSysMajorVer=5;
    value.m_nRqSysKrnlLibMajorVer=3;
    value.m_szName=name;
    value.m_nLanguage=__GBK_LANG_VER;
    value.m_szExplain=description;
    value.m_dwState=_LIB_OS(__OS_WIN);
    value.m_szAuthor=author;
    value.m_nCategoryCount=4;
    value.m_szzCategory=categories;
    value.m_nCmdCount=int(std::size(commands));
    value.m_pBeginCmdInfo=commands;
    value.m_pCmdsFunc=functions;
    value.m_pfnNotify=notify;
    return value;
}();
}
extern "C" PLIB_INFO WINAPI GetNewInf(){return &info;}
