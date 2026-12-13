#pragma once
// FileFinder ABI references: Balebandro/NV-SMP-Physics main.cpp, GPL-3.0 with included exception.
// Archive reads are read-only, on the game thread, and limited to 16 MiB.
#include "Engine.h"
#include <string>
namespace HairCompat {
inline bool ReadGameFilePart(const char* path,char* buffer,uint32_t capacity,uint32_t* size,uint32_t types){
 *size=0;
 __try {
  using Open=void*(__cdecl*)(const char*,uint32_t,uint32_t,uint32_t);
  using Read=uint32_t(__cdecl*)(void*,void*,uint32_t,uint32_t*,uint32_t);
  using Size=uint32_t(__thiscall*)(void*);
  using Destroy=void(__thiscall*)(void*,bool);
  void* f=((Open)0x00AFDF20)(path,0,0x4000,types);if(!f)return false;
  auto v=*(void***)f;bool ok=false;
  if(*(bool*)((uint8_t*)f+0x2c)){
   *size=((Size)v[10])(f);
   if(buffer&&*size<=capacity){uint32_t one=1;ok=(*(Read*)((uint8_t*)f+8))(f,buffer,*size,&one,1)==*size;}
   else ok=!buffer;
  }
  ((Destroy)v[0])(f,true);return ok;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline std::string ReadHairNif(const std::string& model){
 std::string rel=model;for(auto& c:rel)if(c=='/')c='\\';
 if(rel.empty()||rel.find(':')!=std::string::npos||rel.find("..")!=std::string::npos||rel.front()=='\\')return {};
 if(_strnicmp(rel.c_str(),"meshes\\",7)!=0)rel="Meshes\\"+rel;
 // The engine resolves MO2 loose files and packed meshes through the same virtual file search.
 const uint32_t flags[]={1,0x100,2,4,8,0x10,0x20,0x40,0x80};
 for(auto type:flags){uint32_t n=0;if(!ReadGameFilePart(rel.c_str(),nullptr,0,&n,type)||!n||n>16*1024*1024)continue;
  std::string out(n,'\0');uint32_t actual=0;if(ReadGameFilePart(rel.c_str(),out.data(),n,&actual,type)&&actual==n)return out;
 }return {};
}
}
