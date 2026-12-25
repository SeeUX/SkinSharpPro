#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <oleauto.h>
#include <tchar.h>
#include <lang.h>
#include <EApi.h>
#include "SkinH.h"

static_assert(sizeof(void*) == 4 && sizeof(MDATA_INF)==12 && offsetof(MDATA_INF,m_dtDataType)==8,
              "E 5.x requires the Win32 SDK ABI");
static_assert(sizeof(ARG_INFO)==24 && sizeof(CMD_INFO)==36);
extern "C" INT WINAPI skinsharppro_Notify(INT,DWORD,DWORD);
#define COMMAND(id, ...) extern "C" void __cdecl skinsharppro_##id(PMDATA_INF,INT,PMDATA_INF);
#include "CommandList.inc"
#undef COMMAND
