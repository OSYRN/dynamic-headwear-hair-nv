#pragma once
#include "PortCore.h"
#include <numeric>
namespace HairPort {
// Adapted from hasaryo/DynamicHairPhysics MeshUpdater.cpp: EnsureSkullDistancesLocked /
// clampBodyAndSkullTarget. Preserve the authored signed clearance, then project the FINAL blended vertex.
// GPL-3.0-or-later with the upstream exceptions and notices supplied with this adapter.
inline float RestSkullClearance(M::Vec3 rest,const P::EllipsoidCollider& skull){
 float distance=0;M::Vec3 normal;P::EvalEllipsoidSignedDist(rest,skull,distance,normal);return distance;
}
inline bool ProtectSkullSurface(M::Vec3 rest,M::Vec3& target,const P::EllipsoidCollider& skull,float restDistance,float margin,float limit){
 if(!Finite(rest)||!Finite(target)||!std::isfinite(restDistance)||!std::isfinite(limit)||limit<=0)return false;
 target=rest+M::ClampLength(target-rest,limit);if(!skull.valid)return true;
 const float floor=std::min(margin,restDistance-.02f);float sd=0;M::Vec3 normal;
 const float outer=std::max({skull.radii.x,skull.radii.y,skull.radii.z})+std::max(0.f,floor)+.0002f;
 // A sphere enclosing the ellipsoid plus clearance is a conservative cheap rejection.
 if((target-skull.center).LengthSq()>outer*outer){target=rest+M::ClampLength(target-rest,limit);return Finite(target);}
 // The original performs one normal projection. Iterate for eccentric heads and our extra displacement cap.
 for(int i=0;i<5;i++){
  P::EvalEllipsoidSignedDist(target,skull,sd,normal);if(!std::isfinite(sd)||!Finite(normal))return false;
  if(sd>=floor-.0001f)break;target+=normal*(floor-sd);
 }
 target=rest+M::ClampLength(target-rest,limit);P::EvalEllipsoidSignedDist(target,skull,sd,normal);
 if(sd<floor-.0001f){
  // Capping a curved-surface projection can cut back through the skull. Stop at the last safe point
  // on the bounded path from the authored position, rather than trade collision safety for the cap.
  auto delta=target-rest;float safe=0,unsafe=1;
  for(int i=0;i<18;i++){float mid=(safe+unsafe)*.5f,d=0;M::Vec3 n;P::EvalEllipsoidSignedDist(rest+delta*mid,skull,d,n);if(d>=floor)safe=mid;else unsafe=mid;}
  target=rest+delta*safe;
 }
 return Finite(target);
}
struct HeadSample { M::Vec3 position,normal; };
class HeadSurface {
 struct Node { size_t sample;int left=-1,right=-1,axis=0; };
 std::vector<HeadSample> samples;
 std::vector<Node> nodes;
 static float Axis(M::Vec3 p,int a){return a==0?p.x:a==1?p.y:p.z;}
 int Build(size_t a,size_t b,int depth){
  if(a==b)return -1;size_t m=a+(b-a)/2;int axis=depth%3;
  std::nth_element(samples.begin()+a,samples.begin()+m,samples.begin()+b,[&](auto& x,auto& y){return Axis(x.position,axis)<Axis(y.position,axis);});
  int n=(int)nodes.size();nodes.push_back({m,-1,-1,axis});int l=Build(a,m,depth+1),r=Build(m+1,b,depth+1);nodes[n].left=l;nodes[n].right=r;return n;
 }
 void Search(int n,M::Vec3 p,float& best,size_t& found)const{
  if(n<0)return;const auto& node=nodes[n];const auto& s=samples[node.sample];float distance=(p-s.position).LengthSq();if(distance<best){best=distance;found=node.sample;}
  float d=Axis(p,node.axis)-Axis(s.position,node.axis);Search(d<0?node.left:node.right,p,best,found);if(d*d<best)Search(d<0?node.right:node.left,p,best,found);
 }
public:
 explicit HeadSurface(std::vector<HeadSample> input):samples(std::move(input)){
  samples.erase(std::remove_if(samples.begin(),samples.end(),[](auto& s){return !Finite(s.position)||!Finite(s.normal)||s.normal.LengthSq()<.5f;}),samples.end());
  nodes.reserve(samples.size());Build(0,samples.size(),0);
 }
 size_t Size()const{return samples.size();}
 const HeadSample* Nearest(M::Vec3 p,float& distance)const{
  if(samples.empty()||!Finite(p))return nullptr;float best=(std::numeric_limits<float>::max)();size_t found=0;Search(0,p,best,found);distance=std::sqrt(best);return &samples[found];
 }
};
struct ScalpPlane { M::Vec3 normal;float allowedInward=0;bool valid=false; };
inline ScalpPlane MakeScalpPlane(M::Vec3 baseLocal,M::Vec3 baseHead,const HeadSurface& surface,
 const P::EllipsoidCollider& head,const M::Transform& headToLocal,float margin,float range){
 ScalpPlane out;M::Vec3 point,normal;float distance=0;
 if(auto s=surface.Nearest(baseHead,distance);s&&distance<=range){point=s->position;normal=s->normal;}
 else {
  if(!head.valid||head.radii.x<=.1f||head.radii.y<=.1f||head.radii.z<=.1f)return out;
  auto p=baseHead-head.center;auto r=head.radii;float q=std::sqrt(p.x*p.x/(r.x*r.x)+p.y*p.y/(r.y*r.y)+p.z*p.z/(r.z*r.z));
  if(q<1e-5f||!std::isfinite(q))return out;point=head.center+p/q;
  if((point-baseHead).Length()>range)return out;
  auto v=point-head.center;normal=M::Vec3{v.x/(r.x*r.x),v.y/(r.y*r.y),v.z/(r.z*r.z)}.Normalized();
 }
 auto localNormal=headToLocal.ApplyVector(normal).Normalized(),localPoint=headToLocal.ApplyPoint(point);
 if(!Finite(localNormal)||localNormal.LengthSq()<.5f||!Finite(localPoint))return out;
 out.normal=localNormal;
 // A rest vertex already touching/inside the surface is preserved, rather than inflated outward.
 out.allowedInward=std::max(0.f,(baseLocal-localPoint).Dot(localNormal)-margin*headToLocal.scale);out.valid=true;return out;
}
inline bool ProtectScalp(M::Vec3 base,M::Vec3& position,const ScalpPlane& plane,float limit){
 if(!Finite(base)||!Finite(position)||!std::isfinite(limit)||limit<=0)return false;
 auto delta=M::ClampLength(position-base,limit);
 if(plane.valid){float inward=delta.Dot(plane.normal);if(inward < -plane.allowedInward)delta+=plane.normal*(-plane.allowedInward-inward);}
 // Both constraints contain the rest position; shrinking toward it preserves the scalp constraint.
 position=base+M::ClampLength(delta,limit);return Finite(position);
}
}
