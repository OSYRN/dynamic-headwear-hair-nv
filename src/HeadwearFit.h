#pragma once
// Cap fitting adapted from hasaryo, DynamicHelmetHair 1.3.8, EvaluateVertexPush.
// Copyright (C) 2026 hasaryo. New Vegas adaptation by OSYRN, 2026-12-13.
// GPL-3.0-or-later, with the upstream exceptions and notices supplied with this project.
#include "DhhCompatCore.h"
#include "PortCore.h"
namespace HeadwearFit {
namespace C=DynamicHairPhysics::DhhCompat::Core;
using V=HairPort::M::Vec3;
// Fitting is a one-time rest-shape change. Its bound is separate from per-frame physics travel.
struct Settings {float margin=.20f,feather=3.6f,slope=2.3f,maxPush=16.f;};
struct Result {bool valid=false;std::string reason;std::vector<V> vertices;std::vector<float> pins;size_t pushed=0,covered=0,blended=0;float maxPush=0;};
inline float Smooth(float x){x=std::clamp(x,0.f,1.f);return std::clamp(x*x*x*(x*(x*6-15)+10),0.f,1.f);}
inline bool Farthest(const C::TriangleBVH& bvh,V origin,V dir,float& farHit){
 bool found=false;float minimum=C::kMinHitDist;
 for(unsigned i=0;i<32;i++){float t=0;if(!bvh.IntersectClosest(origin,dir,minimum,64.f,t))break;found=true;farHit=t;minimum=t+.001f;}
 return found;
}
// Sample the actual opening over the whole cap height. A cap's rim can be above the skull origin.
inline C::RimProfile BuildRim(const C::TriangleBVH& cap,V origin,const C::Aabb& bounds){
 C::RimProfile rim;if(cap.Empty()||!bounds.IsValid())return rim;
 constexpr float twoPi=6.28318530718f;constexpr unsigned steps=96;
 const float height=bounds.max.z-bounds.min.z;if(height<.01f||height>100)return rim;
 for(size_t b=0;b<rim.kBins;b++){
  const float a=(b+.5f)*twoPi/rim.kBins;const V direction{std::cos(a),std::sin(a),0};
  for(unsigned z=0;z<steps;z++){
   const float level=bounds.min.z+(z+.05f)*height/steps;float hit=0;
   if(cap.IntersectClosest({origin.x,origin.y,level},direction,C::kMinHitDist,64.f,hit)){
    // Refine the first crossing; this also avoids a visible staircase from coarse height sampling.
    float lo=std::max(bounds.min.z,level-height/steps),hi=level;
    for(unsigned i=0;i<7;i++){const float mid=(lo+hi)*.5f;float t=0;if(cap.IntersectClosest({origin.x,origin.y,mid},direction,C::kMinHitDist,64.f,t)){hi=mid;hit=t;}else lo=mid;}
    rim.rimZ[b]=hi;rim.rimT[b]=hit;rim.hasRim[b]=true;rim.valid=true;break;
   }
  }
 }
 // Smooth neighboring samples without bridging a large opening or a sharp height change.
 for(unsigned pass=0;pass<2;pass++){
  auto zs=rim.rimZ,rs=rim.rimT;
  for(size_t b=0;b<rim.kBins;b++)if(rim.hasRim[b]){
   float z=2*rim.rimZ[b],r=2*rim.rimT[b],weight=2;
   for(auto other:{(b+rim.kBins-1)%rim.kBins,(b+1)%rim.kBins})
    if(rim.hasRim[other]&&std::abs(rim.rimZ[b]-rim.rimZ[other])<2.5f&&std::abs(rim.rimT[b]-rim.rimT[other])<3.f){z+=rim.rimZ[other];r+=rim.rimT[other];weight++;}
   zs[b]=z/weight;rs[b]=r/weight;
  }rim.rimZ=zs;rim.rimT=rs;
 }return rim;
}
inline bool SampleRim(const C::RimProfile& rim,V direction,float& z,float& radius){
 if(!rim.valid)return false;constexpr float twoPi=6.28318530718f;
 float angle=std::atan2(direction.y,direction.x);if(angle<0)angle+=twoPi;
 float sample=angle*rim.kBins/twoPi-.5f;int base=(int)std::floor(sample);const float weight=sample-base;
 const size_t a=(base+(int)rim.kBins)%rim.kBins,b=(a+1)%rim.kBins;
 if(rim.hasRim[a]&&rim.hasRim[b]&&std::abs(rim.rimZ[a]-rim.rimZ[b])<2.5f&&std::abs(rim.rimT[a]-rim.rimT[b])<3.f){z=rim.rimZ[a]*(1-weight)+rim.rimZ[b]*weight;radius=rim.rimT[a]*(1-weight)+rim.rimT[b]*weight;return true;}
 const size_t nearest=weight<.5f?a:b;if(!rim.hasRim[nearest])return false;z=rim.rimZ[nearest];radius=rim.rimT[nearest];return true;
}
struct Push {V position;bool moved=false,feathered=false;float hold=0;};
inline Push Evaluate(V v,V origin,const C::TriangleBVH& cap,const C::TriangleBVH& head,const C::RimProfile& rim,const Settings& cfg){
 Push out{v};const V rayOrigin{origin.x,origin.y,std::min(origin.z,v.z)};
 const V vec=v-rayOrigin;const float distance=vec.Length();if(distance<C::kMinRayDist)return out;
 const V dir=vec*(1/distance);float hit=0;
 if(cap.IntersectClosest(rayOrigin,dir,C::kMinHitDist,distance+cfg.margin,hit)){
  if(distance>hit-cfg.margin){float target=std::clamp(hit-cfg.margin,C::kMinRadius,distance),skull=0;
   if(!head.Empty()&&Farthest(head,rayOrigin,dir,skull)&&distance>=skull&&hit>skull+.08f)target=std::max(target,std::min(std::min(skull+.05f,hit-.08f),distance));
   if(distance-target>1e-4f)out={rayOrigin+dir*target,true,false,1.f};
  }return out;
 }
 const float horizontal=std::hypot(dir.x,dir.y);float rimZ=0,rimR=0;
 if(horizontal<.001f||!SampleRim(rim,dir,rimZ,rimR))return out;
 // Measure where this hair vertex's ray crosses the opening, rather than comparing its z with O.z.
 // This makes the taper continuous for bulky styles and for cap edges above the skull center.
 const float rimDistance=rimR/horizontal;
 const float gap=rimZ-(rayOrigin.z+dir.z*rimDistance);
 if(gap<=0)return out;
 float target=std::clamp(rimDistance-cfg.margin,C::kMinRadius,distance),skull=0;
 if(!head.Empty()&&Farthest(head,rayOrigin,dir,skull)){
  if(distance<skull)return out;target=std::min(std::max(target,skull+.05f),distance);
 }
 const float push=distance-target;if(push<=1e-4f)return out;
 const float width=std::clamp(std::max(cfg.feather,push*cfg.slope),cfg.feather,32.f);
 const float surfaceGap=gap*std::max(1.f,distance*horizontal/std::max(rimR,.1f));
 if(surfaceGap>=width)return out;
 const float hold=1-Smooth(surfaceGap/width),newDistance=distance-hold*push;
 if(distance-newDistance>1e-4f)out={rayOrigin+dir*newDistance,true,true,hold};return out;
}
inline Result Fit(const std::vector<V>& rest,const C::TriangleBVH& cap,const C::Aabb& capBounds,const C::TriangleBVH& head,const C::Aabb& headBounds,const Settings& cfg){
 Result out;if(rest.empty()||rest.size()>60000||cap.Empty()||!capBounds.IsValid()||head.Empty()||!headBounds.IsValid()){out.reason="missing or unsupported cap/head geometry";return out;}
 const V origin=C::SkullOriginFromHeadAabb(headBounds);const auto rim=BuildRim(cap,origin,capBounds);out.vertices=rest;out.pins.assign(rest.size(),0);
 for(size_t i=0;i<rest.size();i++){
  if(!HairPort::Finite(rest[i])||rest[i].Length()>250){out.reason="invalid source vertex";return out;}
  auto p=Evaluate(rest[i],origin,cap,head,rim,cfg);float delta=(p.position-rest[i]).Length();
  if(!HairPort::Finite(p.position)||delta>cfg.maxPush){out.reason="fit displacement exceeds safety limit";return out;}
  out.vertices[i]=p.position;if(p.moved){out.pushed++;out.maxPush=std::max(out.maxPush,delta);out.pins[i]=p.hold>=.999f?1.f:p.hold;if(p.feathered)out.blended++;}
  const V o{origin.x,origin.y,std::min(origin.z,p.position.z)},d=p.position-o;float t=0;const float n=d.Length();
  if(n>=C::kMinRayDist&&cap.IntersectClosest(o,d*(1/n),C::kMinHitDist,64.f,t)&&n<=t+cfg.margin+.05f){out.pins[i]=1;out.covered++;}
 }
 out.valid=true;out.reason="cap fit with geometry-based rim taper prepared";return out;
}
}
