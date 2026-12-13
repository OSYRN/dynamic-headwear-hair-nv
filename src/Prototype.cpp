#include "Engine.h"
#include "PortCore.h"
#include "ScalpProtection.h"
#include "BodyCollision.h"
#include "SmpMetadata.h"
#include "GameFileRead.h"
#include "GearCollision.h"
#include "FallingShape.h"
#include "HeadwearAPI.h"
#include <share.h>
#include <cstdio>
#include <cstdarg>
#include <atomic>
#include <string>
#include <vector>
#include <chrono>
#include <algorithm>
#include <unordered_set>
#include <memory>
#include <mutex>
#include <execution>

namespace M=HairPort::M;
namespace A=HairPort::A;
namespace P=HairPort::P;
static FILE* gLog=nullptr;
static std::string gIni,gModel,gExcludedModels;
static std::atomic<bool> gLoading{true};
static bool gReady=false,gFailed=false,gEnabled=true,gObserveOnly=false;
static bool gSmpActive=false,gOwnershipBlockedLogged=false;
static int gSmpMode=1;
static HairCompat::Metadata gHairMetadata;
static DWORD gMainThread=0;
static uint32_t gLastFrame=~0u,gStable=0;
static NV::Node* gRoot=nullptr;
// Keep parent nodes and sibling render data alive until every retained hair reference is released.
static NV::Node* gRetainedRoot=nullptr;
static float gLimit=2;
static bool gScalpProtection=true;
static float gScalpMargin=.2f;
static bool gBodyProtection=true;
static float gBodyMargin=.35f,gBodyLimit=8;
static uint64_t gBodySignature=0;
static uint64_t gEquipmentSignature=0;
static bool gGearCollision=true,gHatSupport=true;
static bool gParallelContacts=true;
static float gFineMotion=.35f;
static float gFallingLift=8.f;
static A::AnalyzerConfig gAnalysis;
static P::SolverConfig gConfig;
static std::vector<NV::Geometry*> gCandidates;
static std::vector<NV::Geometry*> gDiscoveryScratch;
static std::unordered_set<NV::Geometry*> gAttempted;
static std::recursive_mutex gStateMutex;

static void Log(const char* fmt,...){if(!gLog)return;va_list a;va_start(a,fmt);vfprintf(gLog,fmt,a);va_end(a);fprintf(gLog,"\n");fflush(gLog);}
static void Retain(NV::Object* o){if(o)InterlockedIncrement(&o->refs);}
static void Release(NV::Object* o){if(o&&InterlockedDecrement(&o->refs)==0)((void(__thiscall*)(NV::Object*))o->vtbl[1])(o);}
static M::Transform Transform(const NV::Transform& in){M::Transform t;memcpy(t.rot.m,in.rot.m,36);t.pos={in.pos.x,in.pos.y,in.pos.z};t.scale=in.scale;return t;}
static bool Finite(const M::Transform& t){if(!HairPort::Finite(t.pos)||!std::isfinite(t.scale)||t.scale<.1f||t.scale>10)return false;for(auto& r:t.rot.m)for(float x:r)if(!std::isfinite(x))return false;return true;}
struct TorsoReference {std::string bone;M::Transform skinToBone;bool valid=false;};
struct GearAttachment {NV::AV* anchor=nullptr;HairPort::GearFit fit;};
struct HairState {
 NV::Geometry* geometry=nullptr;NV::Data* data=nullptr;NV::Vec* vertices=nullptr;NV::Vec* originalVertices=nullptr;
 std::vector<NV::Vec> privateVertices,lastWritten;
 NV::Bound bound{};uint8_t keepFlags=0;std::vector<M::Vec3> local;
 P::EllipsoidCollider headCollider;
 P::EllipsoidCollider scalpCollider;std::vector<float> restSkullDistance;
 uint64_t scalpCorrections=0;
 HairPort::BodyProfile bodyProfile;std::vector<HairPort::BodyVertexRest> bodyRest;
 std::vector<uint32_t> written;std::vector<M::Vec3> next;std::vector<float> mobility,side;
 std::vector<float> fineMotion;
 std::vector<float> fallingWeight;
 std::vector<float> hatPins;
 const HeadwearAPI::Interface* fitAPI=nullptr;NV::Geometry* fitGeometry=nullptr;long expectedDataRefs=2;
 float fallingAmount=0,peakFallingAmount=0;
 std::vector<uint8_t> touched,projectionFlags;P::EdgeRelaxScratch edgeScratch;
 uint64_t bodyCorrections=0,bodyLimited=0;
 TorsoReference torsoReference;float minLegacyAlignment=1;
 std::vector<GearAttachment> gear;
 std::shared_ptr<const A::AnalyzedHairAsset> asset;P::HairPhysicsInstance solver;
 std::vector<P::SegmentTransform> segments;std::vector<uint32_t> offsets;
 double rigMs=0,solverMs=0,vertexMs=0,relaxMs=0,commitMs=0;
 uint32_t frames=0;double totalMs=0,worstMs=0;float maxMove=0;bool restored=true;
 uint32_t verticalFrames=0;float peakVerticalSpeed=0,peakVerticalAirflow=0;
 ~HairState(){if(fitAPI&&fitGeometry)fitAPI->Release(fitGeometry,this);for(auto& g:gear)Release(g.anchor);Release(geometry);Release(data);}
};
static std::vector<std::unique_ptr<HairState>> gStates;
static bool SameData(const HairState& s){return s.data&&s.data->vertices==s.vertices&&s.data->vertexCount==s.local.size();}
static bool Restore(HairState& s){
 if(!SameData(s))return s.restored;
 // The original engine array was never written. Restore its pointer before any retained object can die.
 s.data->vertices=s.originalVertices;s.data->bound=s.bound;s.data->dirtyFlags|=1;s.data->keepFlags=s.keepFlags;s.restored=true;return true;
}
static void Clear(const char* why){
 std::lock_guard<std::recursive_mutex> lock(gStateMutex);
 for(auto& s:gStates){bool restored=Restore(*s);Log("RESTORE frames=%u baseline=%s reason=%s",s->frames,restored?"restored":"data replaced; no stale write",why);}
 gStates.clear();Release(gRetainedRoot);gRetainedRoot=nullptr;gAttempted.clear();gCandidates.clear();gStable=0;
 gBodySignature=0;
}
static void __cdecl HeadwearDetach(void*){Clear("headwear provider releasing fitted baseline");}
extern "C" __declspec(dllexport) bool __cdecl DHPNV_YieldForHeadwear(uint32_t version,void* geometry){
 if(version!=HeadwearAPI::Version||GetCurrentThreadId()!=gMainThread||gLoading)return false;
 for(auto& state:gStates)if(state->geometry==geometry&&SameData(*state)){Clear("yielding original hair for separate headwear fit");return true;}return false;
}
static const HeadwearAPI::Interface* HeadwearInterface(){
 auto module=GetModuleHandleA("DynamicHeadwearHairNV.dll");if(!module)return nullptr;
 auto get=(HeadwearAPI::Get)GetProcAddress(module,"DHHNV_GetInterface");if(!get)get=(HeadwearAPI::Get)GetProcAddress(module,"_DHHNV_GetInterface");if(!get)return nullptr;
 auto api=get(HeadwearAPI::Version);return api&&api->size==sizeof(HeadwearAPI::Interface)&&api->version==HeadwearAPI::Version&&api->Peek&&api->Acquire&&api->Release?api:nullptr;
}
static bool FittedCandidateReady(){auto api=HeadwearInterface();if(!api)return false;for(auto g:gCandidates)if(g&&g->data){HeadwearAPI::View view{};if(api->Peek(g,g->data,&view)&&HeadwearAPI::Valid(view,g,g->data,g->data->vertexCount)&&view.fitted==(const HeadwearAPI::Vertex*)g->data->vertices)return true;}return false;}
static bool Hidden(NV::AV* o){for(int i=0;o&&i<48;i++,o=(NV::AV*)o->parent)if(*(uint32_t*)((uint8_t*)o+0x30)&1)return true;return false;}
static bool PhysicsExtras(NV::AV* o){
 if(HairPort::PhysicsTag(o->name?o->name:""))return true;
 if(o->extraCount>o->extraCap||o->extraCount>128)return true;
 for(uint16_t i=0;o->extra&&i<o->extraCount;i++){auto e=(uint8_t*)o->extra[i];if(e){auto name=*(const char**)(e+8);if(name&&HairPort::PhysicsTag(name))return true;}}return false;
}
static void Discover(NV::AV* o,std::vector<NV::Geometry*>& out,uint32_t& budget,bool hair=false,int depth=0){
 // Outfit root extras can be copied onto the shared actor root and outlive the outfit.
 // Ownership is decided from this hair's source NIF and from its own subtree, never a sibling outfit.
 if(!o||depth>48||budget==0||out.size()>=8||Hidden(o)||(depth>0&&PhysicsExtras(o)))return;--budget;
 hair=hair||HairPort::HairAnchor(o->name?o->name:"",gHatSupport);
 if(hair)if(auto g=(NV::Geometry*)o->AsGeometry()){if(std::find(out.begin(),out.end(),g)==out.end())out.push_back(g);return;}
 auto n=o->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return;
 for(uint16_t i=0;i<n->end;i++)Discover(n->children[i],out,budget,hair,depth+1);
}
static P::ColliderSet Colliders(NV::Node* root,const M::Transform& head){
 auto c=HairPort::HeadColliders();auto inv=head.Inverse();
 const char* pairs[][2]={{"Bip01 Neck","Bip01 Spine2"},{"Bip01 L Clavicle","Bip01 L UpperArm"},{"Bip01 R Clavicle","Bip01 R UpperArm"}};
 for(int i=0;i<3;i++){auto a=NV::Find(root,pairs[i][0]),b=NV::Find(root,pairs[i][1]);if(!a||!b)continue;
  c.capsules[i].a=inv.ApplyPoint(Transform(a->world).pos);c.capsules[i].b=inv.ApplyPoint(Transform(b->world).pos);
  c.capsules[i].radius=i?3:3.6f;c.capsules[i].valid=HairPort::Finite(c.capsules[i].a)&&HairPort::Finite(c.capsules[i].b);
 }return c;
}
static HairPort::BodyBones SampleBodyBones(NV::Node* root,const M::Transform& frame,const TorsoReference* reference=nullptr){
 HairPort::BodyBones out;const auto inv=frame.Inverse();
 const char* names[]={"Bip01 Head","Bip01 Neck","Bip01 Spine2","Bip01 Spine1","Bip01 Spine","Bip01 Pelvis","Bip01 L Clavicle","Bip01 R Clavicle","Bip01 L UpperArm","Bip01 R UpperArm","Bip01 L Forearm","Bip01 R Forearm"};
 for(int i=0;i<out.Count;i++)if(auto bone=NV::Find(root,names[i])){out.p[i]=inv.ApplyPoint(Transform(bone->world).pos);out.valid[i]=HairPort::Finite(out.p[i]);}
 if(reference&&reference->valid)if(auto bone=NV::Find(root,reference->bone.c_str())){
  auto skinWorld=Transform(bone->world).Compose(reference->skinToBone);
  if(Finite(skinWorld)){out.forwardHint=inv.ApplyVector(skinWorld.ApplyVector({0,1,0})).Normalized();out.forwardHintValid=HairPort::Finite(out.forwardHint)&&out.forwardHint.LengthSq()>.5f;}
 }return out;
}
static bool TorsoBone(const char* name){auto n=HairPort::Lower(name?name:"");return n.find("spine")!=std::string::npos||n.find("pelvis")!=std::string::npos||n.find("neck")!=std::string::npos||n.find("clavicle")!=std::string::npos||n.find("breast")!=std::string::npos;}
static void BodyGeometries(NV::AV* obj,std::vector<NV::Geometry*>& out,uint32_t& budget,int depth=0){
 if(!obj||!budget||depth>48||Hidden(obj)||(depth>0&&PhysicsExtras(obj)))return;--budget;
 auto name=HairPort::Lower(obj->name?obj->name:"");
 if(name.find("facegen")!=std::string::npos||name.find("hair")!=std::string::npos||name.find("weapon")!=std::string::npos||name.find("pipboy")!=std::string::npos)return;
 if(auto g=(NV::Geometry*)obj->AsGeometry()){
  auto s=g->skin;if(s&&s->data&&s->bones&&s->boneCount>0&&s->boneCount<=128&&s->data->boneCount<=128){
   for(uint32_t b=0;b<std::min(s->boneCount,s->data->boneCount);b++)if(s->bones[b]&&TorsoBone(s->bones[b]->name)){out.push_back(g);break;}
  }return;
 }
 auto n=obj->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return;
 for(uint16_t i=0;i<n->end;i++)BodyGeometries(n->children[i],out,budget,depth+1);
}
static std::vector<NV::Geometry*> BodyGeometries(NV::Node* root){std::vector<NV::Geometry*> out;uint32_t budget=12000;BodyGeometries(root,out,budget);return out;}
static TorsoReference PlayerTorsoReference(NV::Node* root){
 TorsoReference result;int score=-1;
 for(auto g:BodyGeometries(root)){
  auto skin=g->skin;if(!skin||!skin->data||!skin->data->boneData)continue;
  for(uint32_t b=0;b<std::min(skin->boneCount,skin->data->boneCount);b++){
   auto bone=skin->bones[b];if(!bone||!bone->name)continue;
   int preference=_stricmp(bone->name,"Bip01 Spine2")==0?3:_stricmp(bone->name,"Bip01 Spine1")==0?2:_stricmp(bone->name,"Bip01 Pelvis")==0?1:0;if(!preference)continue;
   auto bind=Transform(skin->data->boneData[b].skinToBone);int rank=preference*100000+(g->data?g->data->vertexCount:0);
   if(rank>score&&Finite(bind)){result={bone->name,bind,true};score=rank;}
  }
 }
 Log("BODY anatomicalReference=%s source=weighted-body-skin-bind",result.valid?result.bone.c_str():"unavailable; legacy fallback");return result;
}
static uint64_t BodySignature(NV::Node* root){uint64_t h=1469598103934665603ull;for(auto g:BodyGeometries(root)){h=(h^(uintptr_t)g)*1099511628211ull;h=(h^(uintptr_t)g->data)*1099511628211ull;}return h;}
static bool BackpackGeometry(NV::Geometry* g){
 if(!gGearCollision)return false;auto b=NV::PlayerBiped();
 if(b){auto part=b->objects[7].node;if(part&&part!=gRoot&&part!=b->objects[2].node){auto n=(NV::AV*)g;for(int depth=0;n&&depth<48;depth++,n=(NV::AV*)n->parent){if(n==part)return true;if(n==gRoot)break;}}}
 auto name=HairPort::Lower(g->name?g->name:"");return name.find("backpack")!=std::string::npos||name.find("rucksack")!=std::string::npos||name.find("satchel")!=std::string::npos;
}
static void ApplyGear(const HairState& state,const M::Transform& world,P::ColliderSet& c){
 for(const auto& a:state.gear)if(a.anchor){const auto toHair=world.Inverse().Compose(Transform(a.anchor->world));if(Finite(toHair))HairPort::TransformGear(a.fit,toHair,c);}
}
static HairPort::BodyProfile PlayerBodySurface(NV::Node* root,const M::Transform& frame,const P::ColliderSet& rig,std::vector<GearAttachment>* gear=nullptr){
 std::vector<M::Vec3> points,gearPoints;size_t shapes=0,unreadable=0,gearShapes=0;NV::AV* gearAnchor=nullptr;
 const auto inv=frame.Inverse();
 for(auto g:BodyGeometries(root)){
  auto d=g->data;auto s=g->skin;
  if(!d||!d->vertices||d->vertexCount<3||d->vertexCount>60000||!s->data->boneData){unreadable++;continue;}
  std::vector<M::Vec3> sums(d->vertexCount);std::vector<float> totals(d->vertexCount),dominant(d->vertexCount);
  std::vector<bool> torso(d->vertexCount);bool valid=true;
  for(uint32_t b=0;b<std::min(s->boneCount,s->data->boneCount);b++){
   auto bone=s->bones[b];auto& bd=s->data->boneData[b];if(!bone||!bd.weights||!bd.weightCount)continue;
   if(bd.weightCount>d->vertexCount){valid=false;break;}auto world=Transform(bone->world).Compose(Transform(bd.skinToBone));if(!Finite(world)){valid=false;break;}auto toLocal=inv.Compose(world);
   for(uint32_t i=0;i<bd.weightCount;i++){
    auto w=bd.weights[i];if(w.vertex>=d->vertexCount||!std::isfinite(w.weight)||w.weight<0||w.weight>1.001f){valid=false;break;}if(w.weight<.00001f)continue;
    auto p=d->vertices[w.vertex];auto local=toLocal.ApplyPoint({p.x,p.y,p.z});if(!HairPort::Finite(local)||local.Length()>300){valid=false;break;}
    sums[w.vertex]+=local*w.weight;totals[w.vertex]+=w.weight;
    if(w.weight>dominant[w.vertex]){dominant[w.vertex]=w.weight;torso[w.vertex]=TorsoBone(bone->name);}
   }if(!valid)break;
  }
  if(!valid){unreadable++;continue;}
  if(gear&&BackpackGeometry(g)&&rig.torsoValid){
   NV::AV* anchor=nullptr;for(const auto name:{"Bip01 Spine2","Bip01 Spine1","Bip01 Spine"}){for(uint32_t j=0;j<std::min(s->boneCount,s->data->boneCount);j++)if(s->bones[j]&&s->bones[j]->name&&_stricmp(s->bones[j]->name,name)==0){anchor=s->bones[j];break;}if(anchor)break;}
   if(anchor){size_t before=gearPoints.size();for(size_t i=0;i<sums.size();i++)if(torso[i]&&totals[i]>.5f&&totals[i]<1.5f)gearPoints.push_back(sums[i]/totals[i]);if(gearPoints.size()>before){if(!gearAnchor)gearAnchor=anchor;gearShapes++;continue;}}
  }
  size_t before=points.size();
  for(size_t i=0;i<sums.size();i++)if(torso[i]&&totals[i]>.5f&&totals[i]<1.5f)points.push_back(sums[i]/totals[i]);
  if(points.size()>before)shapes++;
 }
 if(gearAnchor&&!gearPoints.empty()){
  M::Transform torsoFrame;torsoFrame.rot=M::Mat3::FromColumns(rig.torsoRight,rig.torsoFwd,rig.torsoUp);torsoFrame.pos=rig.torsoOrigin;auto invTorso=torsoFrame.Inverse();std::vector<M::Vec3> localPoints;localPoints.reserve(gearPoints.size());for(auto p:gearPoints)localPoints.push_back(invTorso.ApplyPoint(p));
  auto fit=HairPort::FitBackpack(localPoints);const auto toAnchor=Transform(gearAnchor->world).Inverse().Compose(frame.Compose(torsoFrame));
  if(fit.valid&&Finite(toAnchor)){for(auto& cap:fit.capsules){cap.a=toAnchor.ApplyPoint(cap.a);cap.b=toAnchor.ApplyPoint(cap.b);cap.radius*=toAnchor.scale;}Retain(gearAnchor);gear->push_back({gearAnchor,fit});Log("GEAR separated parts=%zu samples=%zu capsules=2 anchor=%s",gearShapes,fit.samples,gearAnchor->name);}
  else {points.insert(points.end(),gearPoints.begin(),gearPoints.end());shapes+=gearShapes;Log("GEAR unsupported fit; retaining conservative torso fallback");}
 }
 auto profile=HairPort::FitTorsoSurface(points,rig);profile.shapes=shapes;
 Log("BODY fittedTorso=%d samples=%zu shapes=%zu unreadable=%zu maxRadius=%.2f zRange=%.2f,%.2f",profile.grid.valid,profile.samples,shapes,unreadable,profile.grid.maxRadius,profile.grid.activeZMin,profile.grid.activeZMax);
 return profile;
}
static void LoadConfig(){
 gEnabled=GetPrivateProfileIntA("General","Enabled",1,gIni.c_str())!=0;gObserveOnly=GetPrivateProfileIntA("General","ObserveOnly",0,gIni.c_str())!=0;
 gSmpMode=GetPrivateProfileIntA("Compatibility","SMPMode",1,gIni.c_str())==1?1:0;
 gGearCollision=GetPrivateProfileIntA("Compatibility","BackpackCollision",1,gIni.c_str())!=0;gHatSupport=GetPrivateProfileIntA("Compatibility","HatHair",1,gIni.c_str())!=0;
 gParallelContacts=GetPrivateProfileIntA("Performance","ParallelContacts",1,gIni.c_str())!=0;
 char value[2048]{};GetPrivateProfileStringA("Compatibility","ExcludeModels","",value,sizeof value,gIni.c_str());gExcludedModels=HairPort::Lower(value);
 auto number=[&](const char* section,const char* key,float def){char initial[32];sprintf_s(initial,"%.5f",def);GetPrivateProfileStringA(section,key,initial,value,sizeof value,gIni.c_str());float x=(float)atof(value);return std::isfinite(x)?x:def;};
 gLimit=std::clamp(number("Physics","MaxVertexDisplacement",2),.1f,3.f);gConfig={};gConfig.gravity=std::clamp(number("Physics","Gravity",220),0.f,500.f);
 gConfig.inertiaScale=.65f;gConfig.damping=.65f;gConfig.stiffness=.75f;gConfig.shortHairStiffness=.88f;
 gConfig.jumpResponse=std::clamp(number("Physics","JumpResponse",1.f),0.f,3.f);
 gConfig.fallingResponse=std::clamp(number("Physics","FallingResponse",1.f),0.f,2.f);
 gFallingLift=std::clamp(number("Physics","FallingLift",8.f),0.f,12.f);
 gConfig.idleMotion=std::clamp(number("Physics","IdleMotion",.25f),0.f,1.f);gConfig.shortHairMotion=.8f;gConfig.solverIterations=4;gConfig.maxSubsteps=4;
 gAnalysis={};gAnalysis.minHangLength=std::clamp(number("Physics","MinHangLength",5.5f),1.f,30.f);
 gAnalysis.enableFineStrands=GetPrivateProfileIntA("Physics","FineStrands",1,gIni.c_str())!=0;gAnalysis.maxFineStrands=std::clamp(GetPrivateProfileIntA("Physics","MaxFineStrands",4,gIni.c_str()),0u,8u);gFineMotion=std::clamp(number("Physics","FineStrandMotion",.35f),0.f,1.f);
 gScalpProtection=GetPrivateProfileIntA("Physics","ScalpProtection",1,gIni.c_str())!=0;
 gScalpMargin=std::clamp(number("Physics","HeadCollisionMargin",.2f),0.f,.75f);
 gBodyProtection=GetPrivateProfileIntA("Physics","BodyProtection",1,gIni.c_str())!=0;
 gBodyMargin=std::clamp(number("Physics","BodyCollisionMargin",.35f),0.f,1.f);
 gBodyLimit=std::clamp(number("Physics","BodyMaxCorrection",8),0.f,12.f);
 Log("CONFIG enabled=%d observeOnly=%d playerOnly=1 automaticStaticHair=1 displacement<=%.2f",gEnabled,gObserveOnly,gLimit);
 Log("COMPAT SMPMode=%d (0=strict suspension; 1=validated static hair only)",gSmpMode);
 Log("MOTION jumpResponse=%.2f fallingResponse=%.2f fallingLift=%.2f; DESCENT ONLY airflow; fixed crown band; bounded upward travel for loose ends",gConfig.jumpResponse,gConfig.fallingResponse,gFallingLift);
}
static bool Excluded(){
 const auto model=HairPort::Lower(gModel);size_t start=0;
 while(start<gExcludedModels.size()){auto end=gExcludedModels.find(';',start);auto token=gExcludedModels.substr(start,end-start);if(!token.empty()&&model.find(token)!=std::string::npos)return true;if(end==std::string::npos)break;start=end+1;}return false;
}
static void FindHeadGeometry(NV::AV* obj,NV::Geometry*& best,int& score,uint32_t& budget,bool headContext=false,int depth=0){
 if(!obj||depth>48||budget==0)return;--budget;auto name=HairPort::Lower(obj->name?obj->name:"");
 bool namedHead=name.find("facegenface")!=std::string::npos||name.find("facegenhead")!=std::string::npos||name.rfind("femalehead",0)==0||name.rfind("malehead",0)==0||name=="head"||name.rfind("head:",0)==0||name.rfind("head ",0)==0;
 bool excluded=name.find("hair")!=std::string::npos||name.find("eye")!=std::string::npos||name.find("mouth")!=std::string::npos||name.find("teeth")!=std::string::npos||name.find("tongue")!=std::string::npos||name.find("helm")!=std::string::npos;
 headContext=headContext||namedHead||strstr(obj->Type(),"FaceGen")!=nullptr;
 if(!excluded&&(namedHead||headContext))if(auto g=(NV::Geometry*)obj->AsGeometry())if(g->data&&g->data->vertices&&g->data->vertexCount>=30&&g->data->vertexCount<=30000){
  int rank=(namedHead?100000:0)+g->data->vertexCount;if(rank>score){best=g;score=rank;}
 }
 auto n=obj->AsNode();if(!n||!n->children||n->end>n->capacity||n->end>4096)return;
 for(uint16_t i=0;i<n->end;i++)FindHeadGeometry(n->children[i],best,score,budget,headContext,depth+1);
}
static std::vector<HairPort::HeadSample> PlayerHeadSurface(NV::Node* root,const M::Transform& head,P::EllipsoidCollider& collider){
 std::vector<HairPort::HeadSample> samples;NV::Geometry* g=nullptr;int score=-1;uint32_t budget=12000;FindHeadGeometry(root,g,score,budget);
 if(!g){Log("SCALP head mesh unavailable; using conservative ellipsoid fallback");return samples;}
 auto d=g->data;auto world=Transform(g->world);
 if(g->skin){auto skin=g->skin;
  // Follow the original head fitter: find the head bone within the face skin, not only single-bone skins.
  // NiSkinData::BoneData stride 0x4c / skinToBone offset 0 are verified in the FNV reference.
  if(!skin->data||!skin->data->boneData||!skin->bones||skin->boneCount>128||skin->data->boneCount>128){
   Log("SCALP head '%s' has unsupported skin layout (%u bones); fallback",g->name?g->name:"?",skin->boneCount);return samples;
  }
  int headIndex=-1;for(uint32_t i=0;i<std::min(skin->boneCount,skin->data->boneCount);i++)if(skin->bones[i]&&skin->bones[i]->name&&_stricmp(skin->bones[i]->name,"Bip01 Head")==0){headIndex=(int)i;break;}
  if(headIndex<0){Log("SCALP head skin has no Bip01 Head; fallback");return samples;}
  auto bind=(NV::Transform*)((uint8_t*)skin->data->boneData+headIndex*0x4c);
  world=Transform(skin->bones[headIndex]->world).Compose(Transform(*bind));
  Log("SCALP face skin bones=%u headBoneIndex=%d",skin->boneCount,headIndex);
 }
 Log("SCALP source='%s' vertices=%u skin=%d",g->name?g->name:"?",d->vertexCount,g->skin!=nullptr);
 if(!Finite(world))return samples;const auto toHead=head.Inverse().Compose(world);
 M::Vec3 lo{1e6f,1e6f,1e6f},hi{-1e6f,-1e6f,-1e6f};size_t cranium=0;samples.reserve(d->vertexCount);
 for(uint32_t i=0;i<d->vertexCount;i++){
  auto v=d->vertices[i];auto p=toHead.ApplyPoint({v.x,v.y,v.z});if(!HairPort::Finite(p)||p.Length()>100)continue;
  if(p.z> -1.f){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};cranium++;}
  M::Vec3 normal{};if(d->normals){auto n=d->normals[i];normal=toHead.ApplyVector({n.x,n.y,n.z}).Normalized();}samples.push_back({p,normal});
 }
 if(samples.size()<30){samples.clear();return samples;}
 auto center=(lo+hi)*.5f,radii=(hi-lo)*.5f;
 if(cranium>=50&&radii.x>2&&radii.y>2&&radii.z>2&&radii.x<25&&radii.y<25&&radii.z<25){center.y-=radii.y*.08f;radii.y*=.92f;collider.center=center;collider.radii=radii;collider.valid=true;}
 for(auto& s:samples){auto radial=s.position-collider.center;if(!HairPort::Finite(s.normal)||s.normal.LengthSq()<.5f)s.normal=radial.Normalized();if(s.normal.Dot(radial)<0)s.normal=-s.normal;}
 Log("SCALP live head samples=%zu center=%.2f,%.2f,%.2f radii=%.2f,%.2f,%.2f",samples.size(),collider.center.x,collider.center.y,collider.center.z,collider.radii.x,collider.radii.y,collider.radii.z);return samples;
}
static void Bind(NV::Geometry* g){
 auto d=g->data;auto skip=[&](const char* why){Log("SKIP shape=%s reason=%s",g->name?g->name:"?",why);};
 if(!d||!d->vertices||d->vertexCount<3||d->vertexCount>60000){skip("no supported CPU vertices");return;}
 // FaceGen normally supplies private, unskinned copies. Never change shared data or a skin.
 if(g->skin){skip("skinned or already rigged geometry");return;}
 HeadwearAPI::View fitView{};auto fitAPI=HeadwearInterface();const bool fittedHair=fitAPI&&fitAPI->Peek(g,d,&fitView)&&HeadwearAPI::Valid(fitView,g,d,d->vertexCount)&&fitView.fitted==(const HeadwearAPI::Vertex*)d->vertices;
 if(d->refs!=(fittedHair?2:1)){skip("shared geometry data");return;}
 if(strcmp(d->Type(),"NiTriShapeData")!=0){skip("unsupported geometry-data type");return;}
 auto tri=(NV::TriData*)d;
 if(!tri->indices||!tri->triangles||tri->indexCount!=tri->triangles*3u||tri->indexCount>180000){skip("missing or invalid triangles");return;}
 std::vector<uint32_t> indices(tri->indices,tri->indices+tri->indexCount);if(!HairPort::ValidTopology(d->vertexCount,indices)){skip("invalid vertex indices");return;}
 auto world=Transform(g->world);if(!Finite(world)){skip("invalid mesh transform");return;}
 auto state=std::make_unique<HairState>();state->local.reserve(d->vertexCount);
 for(uint32_t i=0;i<d->vertexCount;i++){const auto v=d->vertices[i];M::Vec3 local{v.x,v.y,v.z};
  if(!HairPort::Finite(local)||local.Length()>250){skip("invalid or out-of-range hair vertices");return;}state->local.push_back(local);
 }
 if(fittedHair){if(!fitAPI->Acquire(g,d,state.get(),HeadwearDetach,&fitView)){skip("headwear baseline lease unavailable");return;}state->fitAPI=fitAPI;state->fitGeometry=g;state->expectedDataRefs=3;if(!HeadwearAPI::Valid(fitView,g,d,d->vertexCount)||fitView.fitted!=(const HeadwearAPI::Vertex*)d->vertices){skip("headwear interface changed during acquisition");return;}state->hatPins.assign(fitView.pins,fitView.pins+fitView.count);for(auto pin:state->hatPins)if(!std::isfinite(pin)||pin<0||pin>1){skip("invalid headwear pins");return;}Log("HEADWEAR shared interface v1; fitted baseline leased; vertex count=%u",fitView.count);}
 // Match the original successful prototype: analyze NIF-local positions and use the hair geometry's frame.
 // The skeleton Head bone can have different axes; re-basing into it changes scalp roots and guide motion.
 if(gBodyProtection)state->torsoReference=PlayerTorsoReference(gRoot);
 auto bones=SampleBodyBones(gRoot,world,&state->torsoReference);auto colliders=Colliders(gRoot,world);
 if(gBodyProtection){auto rig=HairPort::BodyRig(bones);state->bodyProfile=PlayerBodySurface(gRoot,world,rig,&state->gear);colliders=HairPort::BodyRig(bones,&state->bodyProfile);ApplyGear(*state,world,colliders);}
 auto fitted=colliders;auto headSamples=gScalpProtection?PlayerHeadSurface(gRoot,world,fitted.head):std::vector<HairPort::HeadSample>{};
 state->headCollider=colliders.head;auto input=HairPort::Input(state->local,indices,g->name?g->name:"Player hair");
 state->asset=A::AnalyzeHair(input,gAnalysis);
 if(state->asset->chains.empty()||state->asset->activeVertexIndices.empty()){skip("too short or no movable strands");return;}
 state->fineMotion.assign(state->local.size(),1);size_t fineChains=0;for(const auto& chain:state->asset->chains)if(chain.isFineStrand)fineChains++;
 state->fallingWeight.resize(state->local.size());for(size_t v=0;v<state->local.size();v++)state->fallingWeight[v]=HairPort::FallingWeight(state->local[v],state->asset->bindings[v])*(state->hatPins.empty()?1.f:1-state->hatPins[v]);
 for(size_t v=0;v<state->fineMotion.size();v++){float fine=0;const auto& binding=state->asset->bindings[v];for(uint8_t i=0;i<binding.influenceCount&&i<4;i++)if(binding.chainIdx[i]<state->asset->chains.size()&&state->asset->chains[binding.chainIdx[i]].isFineStrand)fine+=binding.weight[i];state->fineMotion[v]=1-std::clamp(fine,0.f,1.f)*(1-gFineMotion);}
 Log("DETAIL fineStrands=%zu hatMesh=%d backpackCollision=%d",fineChains,HairPort::Lower(g->name?g->name:"").find("hairhat")!=std::string::npos,gGearCollision);
 state->solver.Initialize(*state->asset,colliders,world);state->solver.SetIdlePhase(.37f);
 if(!state->hatPins.empty())state->solver.SetHeadgearOverride(P::BuildHeadgearOverrideFromPose(*state->asset,state->local,state->local,state->hatPins,false,false,{},-100.f),colliders);
 if(!state->gear.empty())state->solver.UpdateBodyColliders(colliders,gConfig.collisionMargin);
 state->scalpCollider=fitted.head;state->restSkullDistance.resize(state->local.size());size_t protectedVertices=0;
 state->written=state->asset->activeVertexIndices;std::vector<bool> active(state->local.size());for(auto v:state->written)active[v]=true;
 if(gBodyProtection)for(uint32_t v=0;v<state->local.size();v++)if(!active[v]&&state->local[v].z< -1.5f)state->written.push_back(v);
 state->bodyRest=HairPort::BodyRest(state->local,colliders,state->asset->meshEdges);
 state->mobility.resize(state->local.size());state->side.resize(state->local.size());state->touched.resize(state->local.size());state->projectionFlags.resize(state->local.size());
 for(auto v:state->written){state->restSkullDistance[v]=HairPort::RestSkullClearance(state->local[v],fitted.head);state->side[v]=state->bodyRest[v].side;state->mobility[v]=HairPort::BodyMobility(state->local[v],state->asset->bindings[v].pinWeight)*(state->hatPins.empty()?1.f:1-state->hatPins[v]);if(gScalpProtection)protectedVertices++;}
 gBodySignature=BodySignature(gRoot);
 size_t caps=0;for(auto c:colliders.capsules)if(c.valid)caps++;
 Log("BODY enabled=%d capsules=%zu torsoFrame=%d rigidLowerVertices=%zu margin=%.2f maxCorrection=%.2f",gBodyProtection,caps,colliders.torsoValid,state->written.size()-state->asset->activeVertexIndices.size(),gBodyMargin,gBodyLimit);
 Log("SCALP protectedVertices=%zu margin=%.2f enabled=%d",protectedVertices,gScalpMargin,gScalpProtection);
 if(!gRetainedRoot){gRetainedRoot=gRoot;Retain(gRetainedRoot);}
 state->data=d;state->originalVertices=d->vertices;state->privateVertices.assign(d->vertices,d->vertices+d->vertexCount);
 state->vertices=state->privateVertices.data();state->lastWritten=state->privateVertices;state->bound=d->bound;state->keepFlags=d->keepFlags;state->geometry=g;Retain(g);Retain(d);
 // Dynamic CPU deformation requires positions to remain resident after renderer uploads.
 d->keepFlags|=1;d->vertices=state->vertices;d->dirtyFlags|=1;state->restored=false;
 Log("CPU positions retained: originalKeep=%02x compress=%02x dirty=%04x",state->keepFlags,d->compressFlags,d->dirtyFlags);
 Log("BOUND PLAYER ONLY model=%s shape=%s vertices=%u triangles=%u chains=%zu active=%zu analysis=%.3fms",gModel.c_str(),g->name?g->name:"?",d->vertexCount,tri->triangles,state->asset->chains.size(),state->asset->activeVertexIndices.size(),state->asset->analysisTimeMs);
 gStates.push_back(std::move(state));
}
static void Update(){
 std::lock_guard<std::recursive_mutex> lock(gStateMutex);
 if(!gReady||gFailed||gLoading||GetCurrentThreadId()!=gMainThread)return;uint32_t frame=NV::Frame();if(frame==gLastFrame)return;gLastFrame=frame;
 bool smpNow=GetModuleHandleA("NVSMPPhysics.dll")!=nullptr;
 if(smpNow!=gSmpActive){Clear("SMP module availability changed");gSmpActive=smpNow;gRoot=nullptr;gOwnershipBlockedLogged=false;Log("COMPAT SMP loaded=%d; checked after plugin loading, independent of DLL order",gSmpActive);}
 if(!gEnabled||gObserveOnly||NV::MenuOpen(0x40C)){Clear("disabled or character menu");return;}float dt=NV::FrameTime();if(!std::isfinite(dt)||dt<=0)return;
 auto root=NV::Player3D();const char* model=NV::HairModel();
 if(!root||!model||!*model){Clear("no player hair");gRoot=nullptr;return;}
 if(root!=gRoot||gModel!=model){Clear("player model changed");gRoot=root;gModel=model;gOwnershipBlockedLogged=false;
  gHairMetadata=HairCompat::InspectNif(HairCompat::ReadHairNif(gModel));
  Log("DISCOVER PLAYER ONLY model=%s",gModel.c_str());Log("COMPAT source owner=%d reason=%s",(int)gHairMetadata.owner,gHairMetadata.reason.c_str());
 }if(Excluded())return;
 auto equipment=NV::EquipmentSignature();if(equipment!=gEquipmentSignature){Clear("equipped item or geometry changed");gEquipmentSignature=equipment;}
 if(!HairCompat::MaySimulate(gSmpActive,gSmpMode,gHairMetadata)){
  if(!gOwnershipBlockedLogged){Clear("SMP ownership guard");Log("COMPAT hair suspended: %s",gSmpActive&&gSmpMode==0?"strict SMP mode":gHairMetadata.reason.c_str());gOwnershipBlockedLogged=true;}return;
 }
 auto bone=NV::Find(root,"Bip01 Head");if(!bone){Clear("no player head bone");return;}const auto head=Transform(bone->world);if(!Finite(head)){Clear("invalid player transform");return;}
 if(gBodyProtection&&!gStates.empty()&&frame%120==0&&BodySignature(root)!=gBodySignature){Clear("equipped body geometry changed");return;}
 bool hiddenHair=false;for(const auto& state:gStates)if(Hidden(state->geometry))hiddenHair=true;if(hiddenHair)Clear("hair visibility changed");
 if(gStates.empty()||frame%8==0){gDiscoveryScratch.clear();uint32_t budget=12000;Discover(root,gDiscoveryScratch,budget);if(gDiscoveryScratch!=gCandidates){Clear("visible hair shapes changed");gCandidates=gDiscoveryScratch;if(!FittedCandidateReady())return;}}
 if(gStable<90&&FittedCandidateReady()){gStable=90;Log("HEADWEAR immediate bind: provider baseline and ownership validated; no additional settling delay");}
 if(++gStable<90)return;for(auto geometry:gCandidates)if(gAttempted.insert(geometry).second)Bind(geometry);
 for(auto it=gStates.begin();it!=gStates.end();){auto& s=**it;
  if(!SameData(s)||s.geometry->data!=s.data||s.data->refs!=s.expectedDataRefs||s.geometry->skin){Restore(s);Log("DETACHED player geometry changed or became shared; suspended");it=gStates.erase(it);continue;}
  if(!HairCompat::BufferUnchanged(s.vertices,s.lastWritten.data(),s.lastWritten.size()*sizeof(NV::Vec))){Restore(s);Log("COMPAT FOREIGN VERTEX WRITE: yielding this shape until scene refresh");it=gStates.erase(it);continue;}
  const auto start=std::chrono::steady_clock::now();const auto world=Transform(s.geometry->world);if(!Finite(world)){Restore(s);++it;continue;}
  auto bodyBones=SampleBodyBones(root,world,&s.torsoReference);auto fitted=gBodyProtection?HairPort::BodyRig(bodyBones,&s.bodyProfile):Colliders(root,world);
  if(gBodyProtection)ApplyGear(s,world,fitted);
  if(bodyBones.forwardHintValid){auto legacy=bodyBones;legacy.forwardHintValid=false;auto old=HairPort::BodyRig(legacy);s.minLegacyAlignment=std::min(s.minLegacyAlignment,fitted.torsoFwd.Dot(old.torsoFwd));}
  auto bodyBounds=HairPort::MakeBodyBounds(fitted,gBodyMargin);fitted.head=s.headCollider;const auto tRig=std::chrono::steady_clock::now();auto motion=s.solver.Step(std::min(dt,.05f),world,fitted,gConfig);s.solver.ComputeSegmentTransforms(s.segments,s.offsets);s.fallingAmount=motion.teleportSnapped?0:HairPort::FallingAmount(s.fallingAmount,motion.verticalAirflow,dt);s.peakFallingAmount=std::max(s.peakFallingAmount,s.fallingAmount);if(motion.verticalAirflow>0)s.verticalFrames++;s.peakVerticalSpeed=std::max(s.peakVerticalSpeed,motion.verticalSpeed);s.peakVerticalAirflow=std::max(s.peakVerticalAirflow,motion.verticalAirflow);const auto fallUp=world.rot.Transpose().MulVec({0,0,1}).Normalized();const auto tSolver=std::chrono::steady_clock::now();float maxMove=0;
  // Validate the whole frame before writing any geometry.
  s.next=s.local;std::fill(s.touched.begin(),s.touched.end(),0);std::fill(s.projectionFlags.begin(),s.projectionFlags.end(),0);bool anyBodyHit=false;
  // This callback may run on the upstream edge relaxer's parallel workers. It reads shared state only;
  // diagnostics are returned to the caller's distinct vertex slot, never shared counters or exceptions.
  auto project=[&](uint32_t v,M::Vec3& local)->uint8_t{
   if(!s.hatPins.empty()&&s.hatPins[v]>=.999f){local=s.local[v];return 0;}
   uint8_t flags=0;float mobility=gBodyProtection?s.mobility[v]:0;
   const float motionLimit=HairPort::FallingLimit(gLimit,gFallingLift,s.fallingAmount,s.fallingWeight[v]);
   if(gBodyProtection){auto result=HairPort::ProtectBody(s.local[v],local,s.asset->bindings[v].pinWeight,s.bodyRest[v],fitted,gBodyMargin,motionLimit,gBodyLimit,&bodyBounds,s.hatPins.empty()?1.f:1-s.hatPins[v]);if(!result.valid){local=s.local[v];return 1;}if(result.hit)flags|=2;if(result.limited)flags|=4;}
   auto beforeSkull=local;
   if(gScalpProtection&&!HairPort::ProtectSkullSurface(s.local[v],local,s.scalpCollider,s.restSkullDistance[v],gScalpMargin,motionLimit+gBodyLimit*mobility)){local=s.local[v];return 1;}
   if((beforeSkull-local).LengthSq()>1e-6f&&gScalpProtection)flags|=8;return flags;
  };
  // The engine is read above and written below, on its main thread. Workers touch private arrays only.
  std::atomic<bool> invalidVertex{false};
  auto processVertex=[&](uint32_t v){if(v>=s.local.size()){invalidVertex.store(true,std::memory_order_relaxed);return;}M::Vec3 local;
   if(!HairPort::DeformFalling(s.local[v],s.asset->bindings[v],s.segments,s.offsets,gLimit,gFallingLift,s.fallingAmount,s.fallingWeight[v],fallUp,local)){invalidVertex.store(true,std::memory_order_relaxed);return;}
   local=s.local[v]+(local-s.local[v])*s.fineMotion[v]*(s.hatPins.empty()?1.f:1-s.hatPins[v]);
   if(!HairPort::Finite(local)){invalidVertex.store(true,std::memory_order_relaxed);return;}auto flags=project(v,local);s.projectionFlags[v]=flags;if(flags&1){invalidVertex.store(true,std::memory_order_relaxed);return;}if(flags&2)s.touched[v]=1;s.next[v]=local;
  };
  if(gParallelContacts&&s.written.size()>=2048)std::for_each(std::execution::par,s.written.begin(),s.written.end(),processVertex);else for(auto v:s.written)processVertex(v);
  if(invalidVertex.load(std::memory_order_relaxed))throw std::runtime_error("invalid private vertex/contact output");
  for(auto v:s.written)if(s.touched[v]){anyBodyHit=true;break;}
  const auto tVertex=std::chrono::steady_clock::now();
  if(gBodyProtection&&anyBodyHit){
   struct Context{decltype(project)* fn;std::vector<uint8_t>* flags;};Context context{&project,&s.projectionFlags};
   auto reproject=[](void* p,uint32_t v,M::Vec3& point){auto c=(Context*)p;(*c->flags)[v]|=(*c->fn)(v,point);};
   P::RelaxCollisionEdgeStretch(s.next,s.local,s.mobility,s.side,s.asset->meshEdges,s.touched,fitted.torsoOrigin,fitted.torsoFwd,fitted.torsoRight,fitted.torsoUp,reproject,&context,s.edgeScratch,3);
  }
  const auto tRelax=std::chrono::steady_clock::now();
  // Revalidate every final output, including vertices moved by edge relaxation, before any engine write.
  for(uint32_t v=0;v<s.next.size();v++){
   auto& local=s.next[v];float limit=HairPort::FallingLimit(gLimit,gFallingLift,s.fallingAmount,s.fallingWeight[v])+(gBodyProtection?gBodyLimit*s.mobility[v]:0);
   if(!HairPort::Finite(local))throw std::runtime_error("nonfinite final vertex");
   // Upstream reprojects every vertex it moves at the end of each relaxation pass, so skull protection
   // has already run after the LAST change. Avoid a second full projection of unchanged vertices.
   if(s.projectionFlags[v]&1)throw std::runtime_error("invalid relaxed contact projection");
   if(s.projectionFlags[v]&2)s.bodyCorrections++;if(s.projectionFlags[v]&4)s.bodyLimited++;if(s.projectionFlags[v]&8)s.scalpCorrections++;
   if((local-s.local[v]).Length()>limit+.001f)throw std::runtime_error("final displacement cap exceeded");maxMove=std::max(maxMove,(local-s.local[v]).Length());
  }
  s.data->keepFlags|=1;s.restored=false;for(uint32_t v=0;v<s.next.size();v++)s.vertices[v]={s.next[v].x,s.next[v].y,s.next[v].z};s.lastWritten=s.privateVertices;s.data->bound=s.bound;s.data->bound.radius+=gLimit+gFallingLift+(gBodyProtection?gBodyLimit:0);s.data->dirtyFlags|=1;
  const auto tEnd=std::chrono::steady_clock::now();auto elapsed=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};s.rigMs+=elapsed(start,tRig);s.solverMs+=elapsed(tRig,tSolver);s.vertexMs+=elapsed(tSolver,tVertex);s.relaxMs+=elapsed(tVertex,tRelax);s.commitMs+=elapsed(tRelax,tEnd);
  const auto ms=elapsed(start,tEnd);s.totalMs+=ms;s.worstMs=std::max(s.worstMs,ms);s.maxMove=std::max(s.maxMove,maxMove);
  if(++s.frames%300==0)Log("SIM model=%s frames=%u avg=%.4fms worst=%.3fms maxVertex=%.4f heldDataRefs=%ld scalpCorrections=%llu bodyCorrections=%llu bodyLimited=%llu",gModel.c_str(),s.frames,s.totalMs/s.frames,s.worstMs,s.maxMove,s.data->refs,(unsigned long long)s.scalpCorrections,(unsigned long long)s.bodyCorrections,(unsigned long long)s.bodyLimited);++it;
  if(s.frames%300==0)Log("PERF model=%s rig=%.4f solver=%.4f vertices=%.4f relaxation=%.4f commit=%.4f ms",gModel.c_str(),s.rigMs/s.frames,s.solverMs/s.frames,s.vertexMs/s.frames,s.relaxMs/s.frames,s.commitMs/s.frames);
  if(s.frames%300==0)Log("POSE skinReference=%d minimumLegacyForwardDot=%.4f",s.torsoReference.valid,s.minLegacyAlignment);
  if(s.frames%300==0)Log("VERTICAL fallingFrames=%u peakSpeed=%.2f peakAirflow=%.2f peakLiftAmount=%.3f",s.verticalFrames,s.peakVerticalSpeed,s.peakVerticalAirflow,s.peakFallingAmount);
 }
}
static void SafeCpp(){try{Update();}catch(const std::exception& e){gFailed=true;Log("SIM ERROR %s; suspending",e.what());Clear("simulation error");}}
static void SafePresent(){__try{SafeCpp();}__except(EXCEPTION_EXECUTE_HANDLER){gFailed=true;Log("SIM FAULT %08lx; suspended; quit and relaunch",GetExceptionCode());}}
static void Message(NVSEMessage* m){
 if(m->type==18){gReady=true;gMainThread=GetCurrentThreadId();Log("READY x86 automatic static hair; no executable hooks; renderer NVR=%d VS=%d",GetModuleHandleA("NewVegasReloaded.dll")!=nullptr,GetModuleHandleA("VegasShaders.dll")!=nullptr);}
 if(m->type==6||m->type==2||m->type==1||m->type==7){gLoading=true;Clear("load/menu/exit");gRoot=nullptr;gLastFrame=~0u;}
 if(m->type==8||m->type==14){gLoading=false;gRoot=nullptr;Log("RESUME player-only discovery");}
 // Published xNVSE lifecycle events: release edits BEFORE the engine retires the player's scene.
 // OnRefUnset3D carries the reference pointer directly; OnRefSet3D carries {reference,newScene}.
 if((m->type==27&&m->data==NV::Player())||(m->type==26&&m->data&&m->dataLen==8&&*(void**)m->data==NV::Player())){
  std::lock_guard<std::recursive_mutex> lock(gStateMutex);Clear("player scene lifecycle event");gRoot=nullptr;gLastFrame=~0u;
 }
 if(m->type==24&&(!m->data||m->dataLen<4||*(int*)m->data==0))SafePresent();
 if(m->type==25&&m->data&&strcmp((const char*)m->data,"TTW Player Hair Prototype")==0){Clear("config reload");LoadConfig();gRoot=nullptr;gOwnershipBlockedLogged=false;}
}
extern "C" __declspec(dllexport) bool NVSEPlugin_Query(const NVSEInterface* n,PluginInfo* p){p->infoVersion=1;p->name="TTW Player Hair Prototype";p->version=111;return !n->isEditor&&!n->isNogore&&n->runtimeVersion==0x040020D0;}
extern "C" __declspec(dllexport) bool NVSEPlugin_Load(const NVSEInterface* n){
 const std::string root=n->GetRuntimeDirectory();gIni=root+"Data\\NVSE\\Plugins\\TTWPlayerHairPrototype.ini";gLog=_fsopen((root+"TTWPlayerHairPrototype.log").c_str(),"w",_SH_DENYWR);
 Log("TTW Player Hair v0.1.11-interface-test x86; PLAYER ONLY; immediate consumer binding to validated headwear poses; approved falling motion and graded contacts retained; SMP guard; no asset export or serialization");
 LoadConfig();auto messages=(NVSEMessaging*)n->QueryInterface(2);return messages&&messages->RegisterListener(n->GetPluginHandle(),"NVSE",Message);
}
