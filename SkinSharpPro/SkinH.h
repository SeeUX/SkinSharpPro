#pragma once
#ifndef SKIN_H
#define SKIN_H
#include <windows.h>

#define SRET_OK 0
#define SRET_ERROR 1
#define SRET_ERROR_READ 2
#define SRET_ERROR_PARAM 3
#define SRET_ERROR_CREATE 4
#define SRET_ERROR_FORMAT 5
#define SRET_ERROR_VERSION 6
#define SRET_ERROR_PASSWORD 7
#define SRET_ERROR_INVALID 8
#define TYPE_UNKNOWN 0
#define TYPE_ANIMATE 1001
#define TYPE_CHECKBOX 1002
#define TYPE_COMBOBOX 1003
#define TYPE_COMBOLBOX 1004
#define TYPE_CONTROLBAR 1005
#define TYPE_DATETIME 1006
#define TYPE_EDITBOX 1007
#define TYPE_GROUPBOX 1008
#define TYPE_HEADERCTRL 1009
#define TYPE_HOTKEY 1010
#define TYPE_IPADDRESS 1011
#define TYPE_LABEL 1012
#define TYPE_LISTBOX 1013
#define TYPE_LISTVIEW 1014
#define TYPE_MDICLIENT 1015
#define TYPE_MENU 1016
#define TYPE_MONTHCAL 1017
#define TYPE_PICTURE 1018
#define TYPE_PROGRESS 1019
#define TYPE_PUSHBUTTON 1020
#define TYPE_RADIOBUTTON 1021
#define TYPE_REBAR 1022
#define TYPE_RICHEDIT 1023
#define TYPE_SCROLLBAR 1024
#define TYPE_SCROLLCTRL 1025
#define TYPE_SPINCTRL 1026
#define TYPE_STATUSBAR 1027
#define TYPE_TABCTRL 1028
#define TYPE_TOOLBAR 1029
#define TYPE_TOOLBARWND 1030
#define TYPE_TRACKBAR 1031
#define TYPE_TREEVIEW 1032
#define TYPE_WINDOW 1034
#define TYPE_COMCTRL 1036
#define TYPE_PAINTCTRL 1037

// SkinH_VC 1.0.6.7 is an ANSI ABI, independently of the host's UNICODE setting.
#if defined(SKINH_LIB) || defined(SKINH_BUILD)
#define DECLSKINHAPI int __stdcall
#else
#define DECLSKINHAPI __declspec(dllimport) int __stdcall
#endif
#ifdef __cplusplus
extern "C" {
#endif
DECLSKINHAPI SkinH_Attach(void);
DECLSKINHAPI SkinH_AttachEx(LPCSTR strSkinFile, LPCSTR strPassword);
DECLSKINHAPI SkinH_AttachExt(LPCSTR strSkinFile, LPCSTR strPassword, int nHue, int nSat, int nBri);
DECLSKINHAPI SkinH_AttachRes(LPBYTE pShe, DWORD dwSize, LPCSTR strPassword, int nHue, int nSat, int nBri);
DECLSKINHAPI SkinH_AttachResEx(LPCSTR lpName, LPCSTR lpType, LPCSTR strPassword, int nHue, int nSat, int nBri);
DECLSKINHAPI SkinH_Detach(void);
DECLSKINHAPI SkinH_DetachEx(HWND hWnd);
DECLSKINHAPI SkinH_SetWindowAlpha(HWND hWnd, int nAlpha);
DECLSKINHAPI SkinH_AdjustHSV(int nHue, int nSat, int nBri);
DECLSKINHAPI SkinH_GetColor(HWND hWnd, int nX, int nY);
DECLSKINHAPI SkinH_Map(HWND hWnd, int nType);
DECLSKINHAPI SkinH_SetAero(int bAero);
DECLSKINHAPI SkinH_AdjustAero(int nAlpha, int nShadowDark, int nShadowSharp, int nShadowSize, int nX, int nY,
                              int nRed, int nGreen, int nBlue);
DECLSKINHAPI SkinH_SetWindowMovable(HWND hWnd, BOOL bMovable);
DECLSKINHAPI SkinH_SetBackColor(HWND hWnd, int nRed, int nGreen, int nBlue);
DECLSKINHAPI SkinH_SetForeColor(HWND hWnd, int nRed, int nGreen, int nBlue);
DECLSKINHAPI SkinH_LockUpdate(HWND hWnd, int bUpdate);
DECLSKINHAPI SkinH_SetMenuAlpha(int nAlpha);
DECLSKINHAPI SkinH_NineBlt(HDC hDtDC, int left, int top, int right, int bottom, int nMRect);
DECLSKINHAPI SkinH_SetTitleMenuBar(HWND hWnd, BOOL bEnable, int nHeight, int nTopOffsets, int nRightOffsets);
DECLSKINHAPI SkinH_SetFont(HWND hWnd, HFONT hFont);
DECLSKINHAPI SkinH_SetFontEx(HWND hWnd, LPCSTR szFace, int nHeight, int nWidth, int nWeight, int nItalic,
                             int nUnderline, int nStrikeOut);
DECLSKINHAPI SkinH_VerifySign(void);
DECLSKINHAPI SkinH_EnableTabCtrlItem(HWND hWnd, INT nIndex, BOOL bEnable);
DECLSKINHAPI SkinH_Auth(LPCSTR szAuthCode);
DECLSKINHAPI SkinH_SetMode(BOOL bAuto);
DECLSKINHAPI SkinH_AttachWindow(HWND hWnd, BOOL bDeep);
DECLSKINHAPI SkinH_DetachWindow(HWND hWnd, BOOL bDeep);
DECLSKINHAPI SkinH_Init(HINSTANCE hInstance);
DECLSKINHAPI SkinH_Free(void);
DECLSKINHAPI SkinH_GetIntMetric(int index);

// SkinSharpPro extensions. The first 43 export ordinals are unchanged.
#define SKINH_TITLE_INHERIT (-1)
#define SKINH_TITLE_SKINSHARP 0
#define SKINH_TITLE_SYSTEM 1
#define SKINH_TITLE_CUSTOM 2
// The initial caption font follows Windows. SKINSHARP explicitly selects bold.
// A null HWND selects the UI thread default. CUSTOM copies the LOGFONTW.
DECLSKINHAPI SkinH_SetTitleFontW(HWND hwnd, int mode, const LOGFONTW* font);
DECLSKINHAPI SkinH_SetSmoothGradient(BOOL enable);
DECLSKINHAPI SkinH_SetDoubleBuffer(BOOL enable);
#ifdef __cplusplus
}
#endif

// Alternate export spellings share the same entry points.
#define SkinH_Adjust_HSV SkinH_AdjustHSV
#define SkinH_Aero SkinH_SetAero
#define SkinH_Aero_Adjust SkinH_AdjustAero
#define SkinH_Alpha SkinH_SetWindowAlpha
#define SkinH_Alpha_Menu SkinH_SetMenuAlpha
#define SkinH_Attach_Ex SkinH_AttachEx
#define SkinH_Attach_Ext SkinH_AttachExt
#define SkinH_Attach_Res SkinH_AttachRes
#define SkinH_Attach_ResEx SkinH_AttachResEx
#define SkinH_Detach_Ex SkinH_DetachEx
#define SkinH_DisMove SkinH_SetWindowMovable
#define SkinH_TitleMenuBar SkinH_SetTitleMenuBar
#endif
