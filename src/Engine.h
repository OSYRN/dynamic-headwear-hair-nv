#pragma once
// Minimal 32-bit FalloutNV 1.4.0.525 layouts. Offset references:
// Balebandro/NV-SMP-Physics (GPL-3.0), src/nv/{Game,NetImmerseUtils}.h.
#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace NV {
struct Vec { float x,y,z; };
struct Mat { float m[3][3]; };
struct Transform { Mat rot; Vec pos; float scale; };
struct Bound { Vec center; float radius; };
struct RTTI { const char* name; const RTTI* base; };
struct Object {
 void** vtbl; volatile long refs;
 const char* Type() const { auto r=((const RTTI*(__thiscall*)(const Object*))vtbl[2])(this); return r&&r->name?r->name:"?"; }
};
struct Node;
struct AV : Object {
 const char* name; void* controller; void** extra; uint16_t extraCount,extraCap;
 Node* parent; uint8_t reserved[0x34-0x1C]; Transform local,world;
 Node* AsNode(){return ((Node*(__thiscall*)(AV*))vtbl[3])(this);}
 void* AsGeometry(){return ((void*(__thiscall*)(AV*))vtbl[6])(this);}
};
struct Node : AV { void* childVtbl; AV** children; uint16_t capacity,end,count,grow; };
struct Data : Object {
 uint16_t vertexCount,id,dataFlags,dirtyFlags; Bound bound;
 Vec* vertices; Vec* normals; void* colors; void* uvs; void* additional; void* buffers;
 uint8_t keepFlags,compressFlags,reserved[6];
};
struct TriData : Data { uint16_t triangles,activeTriangles; uint32_t indexCount; uint16_t* indices; };
struct BoneWeight { uint16_t vertex,pad;float weight; };
struct BoneData { Transform skinToBone;Bound bound;BoneWeight* weights;uint16_t weightCount,pad; };
struct SkinData : Object { void* partition; Transform rootToSkin; BoneData* boneData; uint32_t boneCount; };
struct Skin : Object { SkinData* data; void* partition; AV* root; AV** bones; uint32_t frame,boneCount; };
struct Geometry : AV { uint8_t properties[0xB8-0x9C]; Data* data; Skin* skin; void* shader; };
static_assert(sizeof(void*)==4);
static_assert(sizeof(Transform)==0x34);
static_assert(sizeof(AV)==0x9C);
static_assert(sizeof(Node)==0xAC);
static_assert(sizeof(Data)==0x40);
static_assert(sizeof(BoneData)==0x4c&&offsetof(BoneData,weights)==0x44&&sizeof(BoneWeight)==8);
static_assert(offsetof(Geometry,data)==0xB8);
static_assert(offsetof(TriData,indices)==0x48);
inline void* Player(){return *(void**)0x011DEA3C;}
// Read-only third-person biped ABI: Balebandro/NV-SMP-Physics ActorManager.cpp itemOfForm / BipedShape.
struct BipObject {void* owner;void* part;AV* node;bool skinned;uint8_t pad[3];};
struct BipedAnim {Node* root;struct {bool exists;uint8_t pad[3];AV* bone;} bones[5];BipObject objects[20];};
static_assert(sizeof(BipObject)==16&&offsetof(BipedAnim,objects)==0x2c);
inline BipedAnim* PlayerBiped(){auto p=Player();return p?((BipedAnim*(__thiscall*)(void*))0x005D9F90)(p):nullptr;}
inline uint64_t EquipmentSignature(){auto b=PlayerBiped();uint64_t h=1469598103934665603ull;if(b)for(const auto& o:b->objects){h=(h^(uintptr_t)o.owner)*1099511628211ull;h=(h^(uintptr_t)o.node)*1099511628211ull;}return h;}
inline Node* Player3D(){auto p=Player();return p?((Node*(__thiscall*)(void*,int))0x00950BB0)(p,0):nullptr;}
inline float FrameTime(){return *(float*)0x011DEA30;}
inline uint32_t Frame(){return *(uint32_t*)0x011A2FE0;}
inline const char* HairModel(uint32_t* id=nullptr){
 auto p=Player();if(!p)return nullptr;auto base=*(uint8_t**)((uint8_t*)p+0x20);
 if(!base||base[4]!=0x2A)return nullptr;auto hair=*(uint8_t**)(base+0x1B8);
 if(id)*id=hair?*(uint32_t*)(hair+0xC):0;
 return hair?*(const char**)(hair+0x28):nullptr;
}
inline bool MenuOpen(uint32_t id){auto im=*(uint8_t**)0x011D8A80;if(!im)return false;for(int i=0;i<10;i++)if(*(uint32_t*)(im+0x114+4*i)==id)return true;return false;}
inline AV* Find(AV* obj,const char* name,int depth=0){
 if(!obj||depth>48)return nullptr;if(obj->name&&_stricmp(obj->name,name)==0)return obj;
 auto n=obj->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return nullptr;
 for(uint16_t i=0;i<n->end;i++)if(auto out=Find(n->children[i],name,depth+1))return out;
 return nullptr;
}
}
// Stable, documented xNVSE ABI prefix from xNVSE/NVSE nvse/PluginAPI.h.
struct PluginInfo { uint32_t infoVersion; const char* name; uint32_t version; };
struct NVSEInterface {
 uint32_t nvseVersion,runtimeVersion,editorVersion,isEditor;
 void* registerCommand; void* setOpcodeBase; void*(*QueryInterface)(uint32_t);
 uint32_t(*GetPluginHandle)(); void* registerTypedCommand; const char*(*GetRuntimeDirectory)(); uint32_t isNogore;
};
struct NVSEMessage { const char* sender; uint32_t type,dataLen; void* data; };
struct NVSEMessaging { uint32_t version; bool(*RegisterListener)(uint32_t,const char*,void(*)(NVSEMessage*)); };
struct NVSEConsole { uint32_t version; bool(*RunScriptLine)(const char*,void*); bool(*RunScriptLine2)(const char*,void*,bool); };
