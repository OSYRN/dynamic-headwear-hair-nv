#pragma once
// Read-only compatibility classifier. Does not load meshes or invoke either solver.
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include <cctype>
namespace HairCompat {
enum class Ownership { Unknown, Static, Smp };
struct Metadata { Ownership owner=Ownership::Unknown; std::string reason="unreadable NIF"; };
inline std::string Lower(std::string_view s){std::string r(s);for(auto& c:r)c=(char)std::tolower((unsigned char)c);return r;}
inline bool PhysicsKey(std::string_view name){auto s=Lower(name);return s=="hdt skinned mesh physics object"||s=="smp bones"||s.rfind("smp bones ",0)==0;}
inline Metadata InspectNif(std::string_view bytes){
 try {
  if(bytes.size()>16*1024*1024)throw std::runtime_error("NIF exceeds compatibility scan budget");
  size_t pos=0;
  auto need=[&](size_t n){if(pos>bytes.size()||n>bytes.size()-pos)throw std::runtime_error("truncated NIF");};
  auto u8=[&](){need(1);return (uint8_t)bytes[pos++];};
  auto u16=[&](){need(2);uint16_t x;memcpy(&x,bytes.data()+pos,2);pos+=2;return x;};
  auto u32=[&](){need(4);uint32_t x;memcpy(&x,bytes.data()+pos,4);pos+=4;return x;};
  auto skip=[&](size_t n){need(n);pos+=n;};
  auto sized=[&](){auto n=u32();if(n>65536)throw std::runtime_error("oversized NIF string");need(n);std::string s(bytes.substr(pos,n));pos+=n;return s;};
  auto nl=bytes.find('\n');if(nl==std::string_view::npos||nl>128||!bytes.starts_with("Gamebryo File Format, Version "))throw std::runtime_error("unsupported NIF header");pos=nl+1;
  auto version=u32();auto endian=u8();auto user=u32();auto count=u32();auto bs=u32();
  if(version!=0x14020007||endian!=1||user!=11||bs!=34||count>65535)throw std::runtime_error("unsupported NIF version or block budget");
  for(int i=0;i<3;i++){auto n=u8();skip(n);}
  auto typeCount=u16();std::vector<std::string> types(typeCount);for(auto& t:types)t=sized();
  std::vector<uint16_t> type(count);for(auto& t:type){t=u16()&0x7fff;if(t>=types.size())throw std::runtime_error("invalid NIF block type");}
  std::vector<uint32_t> sizes(count);for(auto& n:sizes)n=u32();
  auto stringCount=u32();u32();if(stringCount>100000)throw std::runtime_error("NIF string budget");
  std::vector<std::string> strings(stringCount);for(auto& s:strings)s=sized();
  auto groupCount=u32();if(groupCount>65535)throw std::runtime_error("NIF group budget");skip((size_t)groupCount*4);
  bool marked=false;
  for(size_t i=0;i<count;i++){
   need(sizes[i]);
   if(types[type[i]]=="NiStringExtraData"){
    if(sizes[i]<8)throw std::runtime_error("short string extra data");
    uint32_t key,value;memcpy(&key,bytes.data()+pos,4);memcpy(&value,bytes.data()+pos+4,4);
    if(key>=strings.size()||(value!=0xffffffff&&value>=strings.size()))throw std::runtime_error("invalid extra-data string");
    if(PhysicsKey(strings[key])&&value!=0xffffffff&&!strings[value].empty())marked=true;
   }
   pos+=sizes[i];
  }
  auto roots=u32();if(roots>count)throw std::runtime_error("invalid NIF roots");
  for(uint32_t i=0;i<roots;i++){auto r=u32();if(r!=0xffffffff&&r>=count)throw std::runtime_error("invalid NIF root index");}
  if(pos!=bytes.size())throw std::runtime_error("unexpected NIF tail");
  return {marked?Ownership::Smp:Ownership::Static,marked?"source NIF contains SMP metadata":"validated source NIF has no SMP metadata"};
 }catch(const std::exception& e){return {Ownership::Unknown,e.what()};}
}
inline bool MaySimulate(bool smpActive,int mode,const Metadata& meta){return meta.owner!=Ownership::Smp&&(!smpActive||(mode==1&&meta.owner==Ownership::Static));}
inline bool BufferUnchanged(const void* current,const void* written,size_t bytes){return current&&written&&memcmp(current,written,bytes)==0;}
}
