#pragma once
// Cap fitting adapted from hasaryo, DynamicHelmetHair 1.3.8, EvaluateVertexPush.
// Copyright (C) 2026 hasaryo. New Vegas adaptation by OSYRN, 2026-12-13.
// GPL-3.0-or-later, with the upstream exceptions and notices supplied with this project.
#include "DhhCompatCore.h"
#include "PortCore.h"
namespace HeadwearFitLegacy {
namespace C=DynamicHairPhysics::DhhCompat::Core;
using V=HairPort::M::Vec3;
struct Settings {float margin=.20f,feather=1.8f,slope=1.8f,maxPush=8.f;};
struct Result {bool valid=false;std::string reason;std::vector<V> vertices;std::vector<float> pins;size_t pushed=0,covered=0;float maxPush=0;};
inline bool Farthest(const C::TriangleBVH& bvh,V origin,V dir,float& farHit){
 bool found=false;float minimum=C::kMinHitDist;
 for(unsigned i=0;i<32;i++){float t=0;if(!bvh.IntersectClosest(origin,dir,minimum,64.f,t))break;found=true;farHit=t;minimum=t+.001f;}
 return found;
}
struct Push {V position;bool moved=false,feathered=false;};
inline Push Evaluate(V v,V origin,const C::TriangleBVH& cap,const C::TriangleBVH& head,const C::RimProfile& rim,const Settings& cfg){
 Push out{v};const V rayOrigin{origin.x,origin.y,std::min(origin.z,v.z)};const V vec=v-rayOrigin;const float distance=vec.Length();if(distance<C::kMinRayDist)return out;const V dir=vec*(1/distance);float hit=0;
 if(cap.IntersectClosest(rayOrigin,dir,C::kMinHitDist,distance+cfg.margin,hit)){
  if(distance>hit-cfg.margin){float target=std::clamp(hit-cfg.margin,C::kMinRadius,distance),skull=0;
   if(!head.Empty()&&Farthest(head,rayOrigin,dir,skull)&&distance>=skull&&hit>skull+.08f)target=std::max(target,std::min(std::min(skull+.05f,hit-.08f),distance));
   if(distance-target>1e-4f)out={rayOrigin+dir*target,true,false};
  }return out;
 }
 if(rim.valid&&v.z<origin.z){auto bin=C::AzimuthToBin(v.x-origin.x,v.y-origin.y);if(rim.hasRim[bin]&&v.z<rim.rimZ[bin]){
  const float dz=rim.rimZ[bin]-v.z;float target=std::clamp(rim.rimT[bin]-cfg.margin,C::kMinRadius,distance),skull=0;bool hasHead=!head.Empty()&&Farthest(head,rayOrigin,dir,skull);
  if(hasHead&&distance>=skull)target=std::min(std::max(target,skull+.05f),distance);
  const float push=distance-target,feather=std::clamp(std::max(cfg.feather,push*cfg.slope),cfg.feather,24.f);
  if(push>0&&feather>1e-4f&&dz<feather){const float u=dz/feather,alpha=1-(3*u*u-2*u*u*u);float d=distance-alpha*push;if(hasHead&&distance>=skull)d=std::max(d,std::min(skull+.05f,distance));if(distance-d>1e-4f)out={rayOrigin+dir*d,true,true};}
 }}return out;
}
inline Result Fit(const std::vector<V>& rest,const C::TriangleBVH& cap,const C::Aabb& capBounds,const C::TriangleBVH& head,const C::Aabb& headBounds,const Settings& cfg){
 Result out;if(rest.empty()||rest.size()>60000||cap.Empty()||!capBounds.IsValid()||head.Empty()||!headBounds.IsValid()){out.reason="missing or unsupported cap/head geometry";return out;}
 const V origin=C::SkullOriginFromHeadAabb(headBounds);const auto rim=C::BuildRimProfile(cap,origin,capBounds);out.vertices=rest;out.pins.assign(rest.size(),0);
 for(size_t i=0;i<rest.size();i++){if(!HairPort::Finite(rest[i])||rest[i].Length()>250){out.reason="invalid source vertex";return out;}auto p=Evaluate(rest[i],origin,cap,head,rim,cfg);float delta=(p.position-rest[i]).Length();if(!HairPort::Finite(p.position)||delta>cfg.maxPush){out.reason="fit displacement exceeds safety limit";return out;}out.vertices[i]=p.position;if(p.moved){out.pushed++;out.maxPush=std::max(out.maxPush,delta);out.pins[i]=p.feathered?std::clamp(delta/.75f,0.f,1.f):1.f;}
  const V o{origin.x,origin.y,std::min(origin.z,p.position.z)},d=p.position-o;float t=0;const float n=d.Length();if(n>=C::kMinRayDist&&cap.IntersectClosest(o,d*(1/n),C::kMinHitDist,64.f,t)&&n<=t+cfg.margin+.05f){out.pins[i]=1;out.covered++;}
 }
 out.valid=true;out.reason="static cap fit prepared";return out;
}
}

