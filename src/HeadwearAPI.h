#pragma once
// Versioned, synchronous game-thread ABI shared by two independent xNVSE plugins.
// No C++ containers, ownership transfers, allocations or exceptions cross this boundary.
#include <cstdint>
namespace HeadwearAPI {
inline constexpr uint32_t Version=1;
struct Vertex {float x,y,z;};
struct View {uint32_t size,version;void* geometry;void* data;const Vertex* fitted;const float* pins;uint32_t count;float fitTravel;};
using Detach=void(__cdecl*)(void* owner);
struct Interface {uint32_t size,version;bool(__cdecl* Peek)(void*,void*,View*);bool(__cdecl* Acquire)(void*,void*,void*,Detach,View*);void(__cdecl* Release)(void*,void*);};
using Get=const Interface*(__cdecl*)(uint32_t);
inline bool Valid(const View& v,void* geometry,void* data,uint32_t count){return v.size==sizeof(View)&&v.version==Version&&v.geometry==geometry&&v.data==data&&v.fitted&&v.pins&&v.count==count;}
}
