#pragma once
#include "BodyCollision.h"
namespace HairPort {
// Two overlapping vertical rounded primitives keep a backpack local instead of expanding the whole torso.
struct GearFit {std::array<P::CapsuleCollider,2> capsules{};size_t samples=0;bool valid=false;};
inline GearFit FitBackpack(const std::vector<M::Vec3>& points){
 GearFit out;out.samples=points.size();if(points.size()<12)return out;
 M::Vec3 lo{1e6f,1e6f,1e6f},hi{-1e6f,-1e6f,-1e6f};for(auto p:points){if(!Finite(p))return out;lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
 auto half=(hi-lo)*.5f,center=(lo+hi)*.5f;if(half.x<1||half.y<.5f||half.z<1||half.x>35||half.y>25||half.z>40)return out;
 const float radius=std::clamp(std::min(half.y,half.x),.5f,15.f);const float lateral=std::max(0.f,half.x-radius),vertical=std::max(0.f,half.z-radius);
 for(int i=0;i<2;i++){auto c=center;c.x+=(i?1:-1)*lateral;out.capsules[i]={true,c-M::Vec3{0,0,vertical},c+M::Vec3{0,0,vertical},radius,true};}
 out.valid=true;return out;
}
inline void TransformGear(const GearFit& local,const M::Transform& toHair,P::ColliderSet& target){
 if(!local.valid)return;for(size_t i=0;i<local.capsules.size();i++){auto c=local.capsules[i];c.a=toHair.ApplyPoint(c.a);c.b=toHair.ApplyPoint(c.b);c.radius*=toHair.scale;if(Finite(c.a)&&Finite(c.b)&&std::isfinite(c.radius)&&c.radius>.05f&&c.radius<30)target.capsules[16+i]=c;}
}
}
