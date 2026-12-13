#include "SmpMetadata.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
static void Check(bool yes,const char* why){if(!yes){fprintf(stderr,"FAIL %s\n",why);exit(1);}}
template<class T>static void Put(std::string& b,T x){b.append((const char*)&x,sizeof x);}
static void Str(std::string& b,const std::string& x){Put<uint32_t>(b,(uint32_t)x.size());b+=x;}
static std::string Nif(const std::string& key,bool extra=true){
 std::string b="Gamebryo File Format, Version 20.2.0.7\n";
 Put<uint32_t>(b,0x14020007);Put<uint8_t>(b,1);Put<uint32_t>(b,11);Put<uint32_t>(b,1);Put<uint32_t>(b,34);
 for(int i=0;i<3;i++)Put<uint8_t>(b,0);
 Put<uint16_t>(b,1);Str(b,extra?"NiStringExtraData":"NiNode");Put<uint16_t>(b,0);Put<uint32_t>(b,8);
 Put<uint32_t>(b,2);Put<uint32_t>(b,100);Str(b,key);Str(b,"Meshes\\test.xml");Put<uint32_t>(b,0);
 Put<uint32_t>(b,0);Put<uint32_t>(b,1);Put<uint32_t>(b,0);return b;
}
int main(int argc,char** argv){using namespace HairCompat;
 Check(InspectNif(Nif("hair ordinary")).owner==Ownership::Static,"ordinary extra remains static");
 for(auto key:{"HDT Skinned Mesh Physics Object","hdt skinned mesh physics object","SMP Bones","SMP Bones 2"})Check(InspectNif(Nif(key)).owner==Ownership::Smp,"physics metadata detected");
 Check(InspectNif(Nif("SMP Bones",false)).owner==Ownership::Static,"unused string does not claim ownership");
 auto valid=Nif("hair ordinary");for(size_t n=0;n<valid.size();n++)Check(InspectNif(std::string_view(valid).substr(0,n)).owner==Ownership::Unknown,"all truncations rejected");
 std::mt19937 rng(91212);for(int n=0;n<20000;n++){std::string bad(rng()%300,'\0');for(auto& c:bad)c=(char)rng();Check(InspectNif(bad).owner==Ownership::Unknown,"random garbage rejected");}
 Check(MaySimulate(false,0,{Ownership::Unknown,""}),"standalone no added file requirement");
 Check(!MaySimulate(false,1,{Ownership::Smp,""}),"SMP-authored hair left alone even when framework absent");
 Check(!MaySimulate(true,0,{Ownership::Static,""}),"strict mode suspends with SMP");
 Check(MaySimulate(true,1,{Ownership::Static,""}),"static coexistence allowed");
 Check(!MaySimulate(true,1,{Ownership::Smp,""})&&!MaySimulate(true,1,{Ownership::Unknown,""}),"SMP and unknown fail closed");
 int before[]={1,2,3},other[]={1,2,4};Check(BufferUnchanged(before,before,sizeof before),"own output unchanged");Check(!BufferUnchanged(before,other,sizeof before),"foreign write detected");
 for(int a=1;a<argc;a++){std::ifstream f(argv[a],std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(f)),{});auto meta=InspectNif(bytes);printf("FILE %s owner=%d reason=%s bytes=%zu\n",argv[a],(int)meta.owner,meta.reason.c_str(),bytes.size());Check(meta.owner!=Ownership::Unknown,"real NIF parsed");}
 printf("PASS: metadata signatures, unused strings, %zu truncations, 20000 malformed inputs, strict/coexistence modes and foreign vertex writes\n",valid.size());
}
