// SPDX-License-Identifier: GPL-3.0-only
#include <RED4ext/Api/v1/PluginInfo.hpp>
#include <windows.h>
#include <cwchar>
#include <cstdio>
int wmain(int argc,wchar_t** argv){
 if(argc!=2) return 2;
 auto dll=LoadLibraryW(argv[1]); if(!dll) return 3;
 auto q=(void(*)(RED4ext::v1::PluginInfo*))GetProcAddress(dll,"Query");
 auto s=(uint32_t(*)())GetProcAddress(dll,"Supports");
 auto m=(bool(*)(void*,uint8_t,const void*))GetProcAddress(dll,"Main");
 if(!q||!s||!m||s()!=1)return 4;
 RED4ext::v1::PluginInfo i{};q(&i);
 if(!i.name||wcscmp(i.name,L"Native Camera Gyro")||i.version.major!=0||i.version.minor!=1||i.version.patch!=4)return 5;
 // Must refuse this non-game process before touching game RTTI even if erroneously loaded.
 if(m(nullptr,0,nullptr))return 6;
 if(!m(nullptr,1,nullptr))return 7;
 FreeLibrary(dll);std::puts("Packaged DLL native Query, Supports, rejected Load and clean Unload passed.");
}