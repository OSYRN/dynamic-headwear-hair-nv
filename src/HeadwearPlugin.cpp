#include "Engine.h"
#include "HeadwearModel.h"
#include "HeadwearLease.h"
#include "GameFileRead.h"
#include "SmpMetadata.h"
#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <chrono>
namespace M=HairPort::M;namespace C=HeadwearFit::C;
static FILE* gLog=nullptr;static std::string gIni,gModel;static bool gEnabled=true,gLoading=true,gReady=false,gFailed=false,gPendingRefresh=false,gSourceStatic=false;
static DWORD gThread=0;static uint32_t gObservedFrame=0,gObservedTick=0;static uint64_t gEquipment=0,gFailedEquipment=0;static NV::Node* gRoot=nullptr;
static bool gUpdating=false;static const char* gUpdatePhase="none";
struct NotReady:std::runtime_error {using std::runtime_error::runtime_error;};
struct EquippedHeadwear {void* owner;NV::AV* node;std::string model;std::vector<HeadwearModel::Part> parts;};
static std::vector<EquippedHeadwear> gHeadwear;
static void Log(const char* format,...){if(!gLog)return;va_list args;va_start(args,format);vfprintf(gLog,format,args);va_end(args);fprintf(gLog,"\n");fflush(gLog);}
static void Wait(const char* reason){static std::string previous;static DWORD tick=0;const auto now=GetTickCount();if(previous!=reason||now-tick>2000){Log("WAIT %s phase=%s frame=%u",reason,gUpdatePhase,NV::Frame());previous=reason;tick=now;}}
static void Retain(NV::Object* p){if(p)InterlockedIncrement(&p->refs);}
static void Release(NV::Object* p){if(p&&InterlockedDecrement(&p->refs)==0)((void(__thiscall*)(NV::Object*))p->vtbl[1])(p);}
static M::Transform Transform(const NV::Transform& in){M::Transform t;memcpy(t.rot.m,in.rot.m,36);t.pos={in.pos.x,in.pos.y,in.pos.z};t.scale=in.scale;return t;}
static bool Finite(const M::Transform& t){if(!HairPort::Finite(t.pos)||!std::isfinite(t.scale)||t.scale<.1f||t.scale>10)return false;for(auto& row:t.rot.m){float length=0;for(auto v:row){if(!std::isfinite(v))return false;length+=v*v;}if(std::abs(length-1.f)>.05f)return false;}for(unsigned i=0;i<3;i++)for(unsigned j=i+1;j<3;j++){float dot=0;for(unsigned k=0;k<3;k++)dot+=t.rot.m[i][k]*t.rot.m[j][k];if(std::abs(dot)>.05f)return false;}return true;}
static bool OwnHidden(NV::AV* p){return (*(uint32_t*)((uint8_t*)p+0x30)&1)!=0;}
static void SetHidden(NV::AV* p,bool hidden){auto& flags=*(uint32_t*)((uint8_t*)p+0x30);flags=hidden?(flags|1):(flags&~1u);}
static bool Hidden(NV::AV* p){for(unsigned depth=0;p&&depth<48;depth++,p=(NV::AV*)p->parent)if(OwnHidden(p))return true;return false;}
static bool Attached(NV::AV* p){for(unsigned depth=0;p&&depth<48;depth++,p=(NV::AV*)p->parent)if(p==gRoot)return true;return false;}
// xNVSE GameForms.h: ARMO.bipedModel=0x70, biped model structs=+0x0c/+0x2c,
// TESModel.nifPath=+4. Use the worn model, never the dropped/ground model.
static const char* WornModel(const NV::BipObject& part){
 auto armor=(uint8_t*)part.owner;if(!armor||armor[4]!=0x18)return nullptr;
 auto player=(uint8_t*)NV::Player();auto base=player?*(uint8_t**)(player+0x20):nullptr;
 bool female=base&&base[4]==0x2a&&(*(uint32_t*)(base+0x34)&1);
 if(part.part==armor+0x7c)female=false;else if(part.part==armor+0x9c)female=true;
 auto path=*(const char**)(armor+(female?0xa0:0x80));if(!path||!*path)path=*(const char**)(armor+0x80);return path;
}
static bool HasHeadwear(){return !gHeadwear.empty();}
static uint64_t HeadwearSignature(){auto b=NV::PlayerBiped();uint64_t h=1469598103934665603ull;if(b)for(int i:{0,1,9,10}){const auto& part=b->objects[i];h=(h^(uintptr_t)part.owner)*1099511628211ull;h=(h^(uintptr_t)part.node)*1099511628211ull;h=(h^(uintptr_t)part.part)*1099511628211ull;}return h;}
static void DiscoverHeadwear(){
 gHeadwear.clear();auto b=NV::PlayerBiped();if(!b)return;
 for(int slot:{0,1,9,10}){const auto& object=b->objects[slot];const auto path=WornModel(object);if(!path||!*path||!object.node)continue;
  bool duplicate=false;for(auto& item:gHeadwear)if(item.owner==object.owner&&item.node==object.node)duplicate=true;if(duplicate)continue;
  const auto lower=HairPort::Lower(path);if(lower.find("wig")!=std::string::npos){Log("SKIP wig headwear model=%s",path);continue;}
  gHeadwear.push_back({object.owner,object.node,path,{}});Log("HEADWEAR form=%08x slot=%d model=%s",*(uint32_t*)((uint8_t*)object.owner+0xc),slot,path);
 }
}
struct Visibility {NV::Geometry* geometry;bool hidden;};
struct FitState {
 NV::Node* root=nullptr;NV::Geometry* geometry=nullptr;NV::Data* data=nullptr;NV::Vec* original=nullptr;NV::Bound bound{};uint8_t keepFlags=0;
 std::vector<NV::Vec> fitted;std::vector<float> pins;float travel=0;HeadwearAPI::Lease lease;
 size_t pushed=0,covered=0,blended=0;double milliseconds=0;
 ~FitState(){Release(data);Release(geometry);Release(root);}
};
struct FitGroup {
 NV::Node* root=nullptr;uint64_t equipment=0;bool visibilityChanged=false;std::vector<std::unique_ptr<FitState>> states;std::vector<Visibility> visibility;
 ~FitGroup(){for(auto& v:visibility)Release(v.geometry);}
};
static std::unique_ptr<FitGroup> gFit;
static FitState* StateFor(void* geometry,void* data=nullptr){if(gFit)for(auto& state:gFit->states)if(state->geometry==geometry&&(!data||state->data==data))return state.get();return nullptr;}
static bool __cdecl Peek(void* geometry,void* data,HeadwearAPI::View* out){
 auto state=StateFor(geometry,data);if(!out||!state||state->data->vertices!=state->fitted.data()||state->lease.Held())return false;
 *out={sizeof(*out),HeadwearAPI::Version,geometry,data,(const HeadwearAPI::Vertex*)state->fitted.data(),state->pins.data(),(uint32_t)state->fitted.size(),state->travel};return true;
}
static bool __cdecl Acquire(void* geometry,void* data,void* owner,HeadwearAPI::Detach detach,HeadwearAPI::View* out){if(!Peek(geometry,data,out)||!StateFor(geometry,data)->lease.Acquire(owner,detach))return false;Log("LEASE physics acquired fitted baseline");return true;}
static void __cdecl ReturnLease(void* geometry,void* owner){if(auto state=StateFor(geometry)){state->lease.Release(owner);Log("LEASE physics returned fitted baseline");}}
static const HeadwearAPI::Interface gAPI{sizeof(HeadwearAPI::Interface),HeadwearAPI::Version,Peek,Acquire,ReturnLease};
extern "C" __declspec(dllexport) const HeadwearAPI::Interface* __cdecl DHHNV_GetInterface(uint32_t version){return version==HeadwearAPI::Version?&gAPI:nullptr;}
static bool Clear(const char* why,bool refresh=true){
 if(!gFit)return true;
 // A detach can return every lease at once. Keep the whole group alive throughout these callbacks.
 for(auto& state:gFit->states)if(!state->lease.Revoke()){Log("ERROR physics lease did not detach; retaining baseline to avoid stale access");gFailed=true;return false;}
 for(auto& state:gFit->states){auto& s=*state;bool restored=false;if(s.data->vertices==s.fitted.data()){s.data->vertices=s.original;s.data->bound=s.bound;s.data->keepFlags=s.keepFlags;s.data->dirtyFlags|=1;restored=true;}Log("RESTORE source=%s shape=%s reason=%s",restored?"restored":"replaced; no stale write",s.geometry->name?s.geometry->name:"?",why);}
 const bool sameRoot=NV::Player3D()==gFit->root;if(sameRoot&&HeadwearSignature()==gFit->equipment){for(auto& v:gFit->visibility)SetHidden(v.geometry,v.hidden);}else if(sameRoot&&refresh&&gFit->visibilityChanged)gPendingRefresh=true;
 gFit.reset();return true;
}
static bool NativeHatRefresh(){__try{auto actor=NV::Player();if(!actor)return false;auto self=((void*(__thiscall*)(void*))0x007AF430)(actor);if(!self)return false;((void(__thiscall*)(void*,void*,void*))0x006062E0)(self,actor,nullptr);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static void HairVariants(NV::AV* p,std::vector<NV::Geometry*>& full,std::vector<NV::Geometry*>& cropped,uint32_t& budget,int depth=0){
 if(!p||!budget||depth>48)return;--budget;auto name=HairPort::Lower(p->name?p->name:"");if(auto g=(NV::Geometry*)p->AsGeometry()){if(name=="facegenhairnohat"||name.rfind("facegenhairnohat:",0)==0)full.push_back(g);else if(name=="facegenhairhat"||name.rfind("facegenhairhat:",0)==0)cropped.push_back(g);return;}
 auto n=p->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return;for(unsigned i=0;i<n->end;i++)HairVariants(n->children[i],full,cropped,budget,depth+1);
}
static void FindEquipmentParts(NV::AV* p,const HeadwearModel::Part& part,std::vector<NV::Geometry*>& matches,uint32_t& budget,int depth=0){
 if(!p||!budget||depth>48)return;--budget;if(auto g=(NV::Geometry*)p->AsGeometry()){if((g->skin!=nullptr)==part.skinned&&g->data&&g->data->vertexCount==part.vertices.size()&&(strcmp(g->data->Type(),"NiTriShapeData")==0||strcmp(g->data->Type(),"NiTriStripsData")==0))matches.push_back(g);return;}
 auto n=p->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return;for(unsigned i=0;i<n->end;i++)FindEquipmentParts(n->children[i],part,matches,budget,depth+1);
}
static void FindFace(NV::AV* p,NV::Geometry*& best,int& score,uint32_t& budget,int depth=0){
 if(!p||!budget||depth>48)return;--budget;const auto name=HairPort::Lower(p->name?p->name:"");const bool named=name.find("facegenface")!=std::string::npos||name.find("facegenhead")!=std::string::npos||name.rfind("femalehead",0)==0||name.rfind("malehead",0)==0;
 if(named)if(auto g=(NV::Geometry*)p->AsGeometry())if(g->data&&g->data->vertices&&g->data->vertexCount>=30&&g->data->vertexCount<=30000&&g->data->vertexCount>score){best=g;score=g->data->vertexCount;}
 auto n=p->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return;for(unsigned i=0;i<n->end;i++)FindFace(n->children[i],best,score,budget,depth+1);
}
static void BuildFace(const M::Transform& hairWorld,std::vector<C::Triangle>& triangles,C::Aabb& bounds){
 NV::Geometry* face=nullptr;int score=0;uint32_t budget=12000;FindFace(gRoot,face,score,budget);if(!face)throw NotReady("live face not ready");if(strcmp(face->data->Type(),"NiTriShapeData"))throw std::runtime_error("unsupported live head topology");auto d=(NV::TriData*)face->data;
 if(!d->indices||!d->triangles)throw NotReady("live face indices not ready");if(d->indexCount!=d->triangles*3u||d->indexCount>180000)throw std::runtime_error("unsupported live head indices");
 auto world=Transform(face->world);if(auto skin=face->skin){if(!skin->data||!skin->data->boneData||!skin->bones||!skin->boneCount)throw NotReady("face skin not ready");if(skin->boneCount>128||skin->data->boneCount>128)throw std::runtime_error("unsupported face skin");int head=-1;for(uint32_t i=0;i<std::min(skin->boneCount,skin->data->boneCount);i++)if(skin->bones[i]&&skin->bones[i]->name&&_stricmp(skin->bones[i]->name,"Bip01 Head")==0){head=i;break;}if(head<0)throw NotReady("face head bone not ready");world=Transform(skin->bones[head]->world).Compose(Transform(skin->data->boneData[head].skinToBone));}
 auto toHair=hairWorld.Inverse().Compose(world);if(!Finite(toHair))throw NotReady("face pose not ready");std::vector<M::Vec3> vertices;for(unsigned i=0;i<d->vertexCount;i++){const auto v=d->vertices[i];auto p=toHair.ApplyPoint({v.x,v.y,v.z});if(!HairPort::Finite(p)||p.Length()>100)throw NotReady("face frame not ready");vertices.push_back(p);}
 std::vector<uint32_t> indices(d->indices,d->indices+d->indexCount);if(!HairPort::ValidTopology(vertices.size(),indices))throw std::runtime_error("invalid head triangle");HeadwearModel::AddTriangles(vertices,indices,triangles,bounds);Log("FACE vertices=%zu triangles=%zu",vertices.size(),indices.size()/3);
}
static std::vector<M::Vec3> CapVertices(NV::Geometry* g,const HeadwearModel::Part& part,const M::Transform& hairWorld){
 std::vector<M::Vec3> vertices(part.vertices.size());const auto inv=hairWorld.Inverse();
 if(auto skin=g->skin){if(!skin->data||!skin->data->boneData||!skin->bones||!skin->boneCount)throw NotReady("cap skin not ready");if(skin->boneCount>128||skin->data->boneCount>128)throw std::runtime_error("unsupported cap skin");std::vector<float> totals(vertices.size());
  for(uint32_t b=0;b<std::min(skin->boneCount,skin->data->boneCount);b++){const auto bone=skin->bones[b];const auto& bind=skin->data->boneData[b];if(!bone||!bind.weights||!bind.weightCount)continue;if(bind.weightCount>vertices.size())throw std::runtime_error("cap weight count exceeds vertex count");const auto toHair=inv.Compose(Transform(bone->world).Compose(Transform(bind.skinToBone)));if(!Finite(toHair))throw NotReady("cap bone pose not ready");
   for(uint32_t j=0;j<bind.weightCount;j++){const auto w=bind.weights[j];if(w.vertex>=vertices.size()||!std::isfinite(w.weight)||w.weight<0||w.weight>1.001f)throw std::runtime_error("invalid cap skin weight");vertices[w.vertex]+=toHair.ApplyPoint(part.vertices[w.vertex])*w.weight;totals[w.vertex]+=w.weight;}
  }
  for(size_t i=0;i<vertices.size();i++){if(totals[i]<.5f||totals[i]>1.5f)throw NotReady("cap skin weights not ready");vertices[i]=vertices[i]/totals[i];}
 }else{const auto toHair=inv.Compose(Transform(g->world));if(!Finite(toHair))throw NotReady("cap pose not ready");for(size_t i=0;i<vertices.size();i++)vertices[i]=toHair.ApplyPoint(part.vertices[i]);}
 for(auto v:vertices)if(!HairPort::Finite(v)||v.Length()>100)throw NotReady("cap frame not ready");return vertices;
}
static HeadwearFit::Result FitCap(const std::vector<M::Vec3>& rest,const M::Transform& hairWorld){
 if(!HasHeadwear())throw NotReady("headwear removed before fitting");
 std::vector<C::Triangle> capTriangles,headTriangles;C::Aabb capBounds,headBounds;
 for(auto& item:gHeadwear){if(item.parts.empty()){const auto bytes=HairCompat::ReadHairNif(item.model);if(bytes.empty())throw std::runtime_error("worn headwear source missing");const auto metadata=HairCompat::InspectNif(bytes);if(metadata.owner!=HairCompat::Ownership::Static)throw std::runtime_error("physics-owned headwear left unchanged");item.parts=HeadwearModel::Read(nif::Bytes(bytes.begin(),bytes.end()));}
  std::vector<NV::Geometry*> used;
  for(auto& part:item.parts){uint32_t budget=4096;std::vector<NV::Geometry*> matches;FindEquipmentParts(item.node,part,matches,budget);NV::Geometry* geometry=nullptr;
   for(auto g:matches)if(std::find(used.begin(),used.end(),g)==used.end()&&g->name&&_stricmp(g->name,part.name.c_str())==0){if(geometry)throw std::runtime_error("ambiguous headwear part name");geometry=g;}
   if(!geometry){for(auto g:matches)if(std::find(used.begin(),used.end(),g)==used.end()){if(geometry)throw std::runtime_error("ambiguous renamed headwear geometry");geometry=g;}}
   if(!geometry)throw NotReady("equipped headwear geometry not ready");used.push_back(geometry);auto vertices=CapVertices(geometry,part,hairWorld);HeadwearModel::AddTriangles(vertices,part.indices,capTriangles,capBounds);
  }
 }
 BuildFace(hairWorld,headTriangles,headBounds);C::TriangleBVH capBVH,headBVH;capBVH.Build(std::move(capTriangles));headBVH.Build(std::move(headTriangles));return HeadwearFit::Fit(rest,capBVH,capBounds,headBVH,headBounds,{});
}
static std::unique_ptr<FitState> Prepare(NV::Geometry* g){
 auto d=g->data;if(!d||!d->vertices||d->vertexCount<3)throw NotReady("hair vertices not ready");if(d->vertexCount>60000||g->skin||strcmp(d->Type(),"NiTriShapeData"))throw std::runtime_error("unsupported full hair data");
 if(d->refs!=1){auto module=GetModuleHandleA("TTWPlayerHairPrototype.dll");using Yield=bool(__cdecl*)(uint32_t,void*);auto yield=module?(Yield)GetProcAddress(module,"DHPNV_YieldForHeadwear"):nullptr;if(!yield&&module)yield=(Yield)GetProcAddress(module,"_DHPNV_YieldForHeadwear");if(!yield||!yield(HeadwearAPI::Version,g)||g->data!=d||d->refs!=1)throw NotReady("hair buffer is held by another owner");Log("LEASE physics yielded original hair for initial fitting");}
 // Retain every object before reading it; readiness replaces the old frame-count delay.
 auto state=std::make_unique<FitState>();state->root=gRoot;Retain(state->root);state->geometry=g;Retain(g);state->data=d;Retain(d);state->original=d->vertices;state->bound=d->bound;state->keepFlags=d->keepFlags;const auto count=d->vertexCount;
 auto world=Transform(g->world);if(!Finite(world))throw NotReady("hair pose not ready");std::vector<M::Vec3> rest;for(unsigned i=0;i<count;i++){auto v=state->original[i];rest.push_back({v.x,v.y,v.z});}
 const auto start=std::chrono::steady_clock::now();auto fit=FitCap(rest,world);if(!fit.valid){if(fit.reason=="missing or unsupported cap/head geometry")throw NotReady("cap/head surface not ready");throw std::runtime_error(fit.reason);}if(!g->parent||Hidden((NV::AV*)g->parent)||!HasHeadwear())throw NotReady("hair attachment changed while fitting");
 if(NV::Player3D()!=state->root||!Attached(g)||g->data!=d||d->vertices!=state->original||d->vertexCount!=count||d->refs!=2)throw NotReady("hair ownership changed while fitting");
 state->fitted.reserve(fit.vertices.size());for(auto v:fit.vertices)state->fitted.push_back({v.x,v.y,v.z});state->pins=std::move(fit.pins);state->travel=fit.maxPush;
 state->pushed=fit.pushed;state->covered=fit.covered;state->blended=fit.blended;state->milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();return state;
}
static void Bind(const std::vector<NV::Geometry*>& full,const std::vector<NV::Geometry*>& cropped){
 auto group=std::make_unique<FitGroup>();group->root=gRoot;group->equipment=HeadwearSignature();
 // Prepare every part before exposing any of them; a failed part leaves the original style intact.
 for(auto g:full){auto state=Prepare(g);if(!state)return;group->states.push_back(std::move(state));}
 for(auto g:full){group->visibility.push_back({g,OwnHidden(g)});Retain(g);}for(auto g:cropped){group->visibility.push_back({g,OwnHidden(g)});Retain(g);}
 for(auto& state:group->states){auto& s=*state;s.data->vertices=s.fitted.data();s.data->keepFlags|=1;s.data->bound.radius+=s.travel;s.data->dirtyFlags|=1;}
 for(auto g:full){group->visibilityChanged|=OwnHidden(g);SetHidden(g,false);}for(auto g:cropped){group->visibilityChanged|=!OwnHidden(g);SetHidden(g,true);}gFit=std::move(group);
 for(auto& s:gFit->states)Log("FIT headwear=%zu shape=%s vertices=%zu pushed=%zu covered=%zu blended=%zu maxPush=%.4f time=%.3fms phase=%s waitFrames=%u readyAfterMs=%u; original source untouched; automatic rim taper active",gHeadwear.size(),s->geometry->name?s->geometry->name:"?",s->fitted.size(),s->pushed,s->covered,s->blended,s->travel,s->milliseconds,gUpdatePhase,NV::Frame()-gObservedFrame,GetTickCount()-gObservedTick);
}
static void FlushHatRefresh(){if(gPendingRefresh){gPendingRefresh=false;Log("NATIVE hat refresh=%d phase=%s",NativeHatRefresh(),gUpdatePhase);gRoot=nullptr;}}
static void Update(const char* phase){
 if(!gReady||gLoading||gFailed||gUpdating||GetCurrentThreadId()!=gThread)return;
 struct Guard {Guard(){gUpdating=true;}~Guard(){gUpdating=false;}} guard;gUpdatePhase=phase;
 FlushHatRefresh();
 if(!gEnabled||NV::MenuOpen(0x40C)){Clear("disabled or character menu");return;}auto root=NV::Player3D();auto model=NV::HairModel();if(!root||!model||!*model){Clear("no player hair",false);gRoot=nullptr;return;}
 auto equipment=HeadwearSignature();if(root!=gRoot||gModel!=model||equipment!=gEquipment){if(!Clear("player hair, scene or headwear changed"))return;
  // Finish the old visibility handoff in this update, then re-read pointers the native refresh may replace.
  FlushHatRefresh();root=NV::Player3D();model=NV::HairModel();equipment=HeadwearSignature();if(!root||!model||!*model){gRoot=nullptr;return;}
  gRoot=root;gModel=model;gEquipment=equipment;gFailedEquipment=0;gObservedFrame=NV::Frame();gObservedTick=GetTickCount();DiscoverHeadwear();const auto metadata=HairCompat::InspectNif(HairCompat::ReadHairNif(gModel));gSourceStatic=metadata.owner==HairCompat::Ownership::Static;Log("DISCOVER model=%s sourceOwner=%d phase=%s reason=%s",gModel.c_str(),(int)metadata.owner,phase,metadata.reason.c_str());}
 if(gFit){bool detached=false;std::vector<NV::Geometry*> current,cropped;uint32_t budget=12000;HairVariants(root,current,cropped,budget);if(current.size()!=gFit->states.size())detached=true;
  for(auto& state:gFit->states){if(!Attached(state->geometry)||std::find(current.begin(),current.end(),state->geometry)==current.end()){detached=true;break;}if(state->geometry->data!=state->data||(!state->lease.Held()&&state->data->vertices!=state->fitted.data())){Clear("another owner replaced geometry");gFailedEquipment=equipment;return;}}
  if(detached){if(!Clear("hair subtree replaced",false))return;}else return;}
 if(!gSourceStatic||!HasHeadwear()||gFailedEquipment==equipment)return;
 std::vector<NV::Geometry*> full,cropped;uint32_t budget=12000;HairVariants(root,full,cropped,budget);if(full.empty()||full.size()>8){Wait("full hair parts not ready");return;}for(auto g:full)if(!g->parent||Hidden((NV::AV*)g->parent)){Wait("hair parent hidden or detached");return;}
 try{Bind(full,cropped);}catch(const NotReady& e){Wait(e.what());}catch(const std::exception& e){gFailedEquipment=equipment;Log("SKIP cap fit: %s; game hair left unchanged",e.what());}
}
static void SafeCpp(const char* phase){try{Update(phase);}catch(const std::exception& e){gFailed=true;Log("ERROR %s; suspended",e.what());Clear("exception");}}
static void SafeUpdate(const char* phase){__try{SafeCpp(phase);}__except(EXCEPTION_EXECUTE_HANDLER){gFailed=true;Log("FAULT %08lx; suspended",GetExceptionCode());}}
static void Message(NVSEMessage* m){
 if(m->type==18){gReady=true;gThread=GetCurrentThreadId();Log("READY player-only automatic static hairstyle and equipped headwear fitting; physics optional");}
 if(m->type==6||m->type==2||m->type==1||m->type==7){gLoading=true;Clear("load/menu/exit",false);gRoot=nullptr;gPendingRefresh=false;}
 if(m->type==8||m->type==14){gLoading=false;gRoot=nullptr;}
 if((m->type==27&&m->data==NV::Player())||(m->type==26&&m->data&&m->dataLen==8&&*(void**)m->data==NV::Player())){Clear("player scene lifecycle",false);gRoot=nullptr;gPendingRefresh=false;}
 if(m->type==20)SafeUpdate("loop");
 if(m->type==24&&(!m->data||m->dataLen<4||*(int*)m->data==0))SafeUpdate("display");
}
extern "C" __declspec(dllexport) bool NVSEPlugin_Query(const NVSEInterface* n,PluginInfo* p){p->infoVersion=1;p->name="Dynamic Headwear Hair NV";p->version=103;return !n->isEditor&&!n->isNogore&&n->runtimeVersion==0x040020D0;}
extern "C" __declspec(dllexport) bool NVSEPlugin_Load(const NVSEInterface* n){auto root=std::string(n->GetRuntimeDirectory());gIni=root+"Data\\NVSE\\Plugins\\DynamicHeadwearHairNV.ini";gEnabled=GetPrivateProfileIntA("General","Enabled",1,gIni.c_str())!=0;gLog=_fsopen((root+"DynamicHeadwearHairNV.log").c_str(),"w",_SH_DENYWR);Log("Dynamic Headwear Hair NV 0.1.3-generic-test; automatic hairstyle and worn headwear discovery; readiness-based fitting and restoration; geometry-based rim taper; player-only; optional physics interface v1");auto messages=(NVSEMessaging*)n->QueryInterface(2);return messages&&messages->RegisterListener(n->GetPluginHandle(),"NVSE",Message);}

