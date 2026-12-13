#pragma once
#include "HairAnalyzer.h"
#include "PhysicsSolver.h"
#include <cmath>
#include <string>
#include <string_view>
#include <cctype>
namespace HairPort {
namespace M=DynamicHairPhysics::Math;
namespace A=DynamicHairPhysics::Analysis;
namespace P=DynamicHairPhysics::Physics;
inline std::string Lower(std::string_view text){std::string out(text);for(auto& c:out)c=(char)std::tolower((unsigned char)c);return out;}
inline bool HairAnchor(std::string_view name,bool allowHat=false){auto n=Lower(name);return n=="facegenhair"||n=="facegenhairnohat"||n.rfind("facegenhairnohat:",0)==0||(allowHat&&(n=="facegenhairhat"||n.rfind("facegenhairhat:",0)==0));}
inline bool PhysicsTag(std::string_view name){auto n=Lower(name);return n.find("smp")!=std::string::npos||n.find("hdt")!=std::string::npos||n.find("physics")!=std::string::npos;}
inline bool ValidTopology(size_t vertices,const std::vector<uint32_t>& indices){if(vertices<3||vertices>60000||indices.empty()||indices.size()>180000||indices.size()%3)return false;for(auto v:indices)if(v>=vertices)return false;return true;}
inline A::HairMeshInput Input(const std::vector<M::Vec3>& verts,const std::vector<uint32_t>& indices,const char* name="Player static hair"){
 A::HairMeshInput in;in.shapeName=name;in.headVerts=verts;in.triIndices=indices;
 in.hasHeadEllipsoid=true;in.headCenter={0,1.5f,5.5f};in.headRadii={5.5f,6.2f,8.0f};return in;
}
inline P::ColliderSet HeadColliders(){P::ColliderSet c;c.head.valid=true;c.head.center={0,1.5f,5.5f};c.head.radii={5.5f,6.2f,8};return c;}
inline bool Finite(M::Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline bool Deform(const M::Vec3& base,const A::VertexBinding& bind,
 const std::vector<P::SegmentTransform>& segments,const std::vector<uint32_t>& offsets,float limit,M::Vec3& out){
 out=base;const float pin=std::clamp(bind.pinWeight,0.f,1.f);
 if(pin>=.999f||bind.influenceCount==0)return true;
 M::Vec3 sum{};float weight=0;
 if(bind.influenceCount>4)return false;
 for(uint8_t k=0;k<bind.influenceCount;k++){
  auto cid=bind.chainIdx[k];float w=bind.weight[k];if(cid>=offsets.size()||w<=1.e-5f)continue;
  auto at=offsets[cid]+bind.segIdx[k];if(at>=segments.size())return false;
  sum+=segments[at].TransformPoint(base)*w;weight+=w;
 }
 if(weight<=1.e-5f)return true;
 auto delta=((sum/weight)-base)*(1-pin);
 if(!Finite(delta))return false;
 out=base+M::ClampLength(delta,limit);return Finite(out);
}
}
