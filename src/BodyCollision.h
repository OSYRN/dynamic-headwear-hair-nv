#pragma once
#include "ScalpProtection.h"
#include <array>
// FNV adaptation of hasaryo/DynamicHairPhysics ColliderRig.cpp, HairDiscovery.cpp and
// MeshUpdater.cpp (5db6ba08). GPL-3.0-or-later with the supplied exceptions/notices.
namespace HairPort {
struct BodyBones {
 enum Id {Head,Neck,Spine2,Spine1,Spine0,Pelvis,LClav,RClav,LArm,RArm,LFore,RFore,Count};
 std::array<M::Vec3,Count> p{};std::array<bool,Count> valid{};
 M::Vec3 forwardHint{};bool forwardHintValid=false;
};
struct BodyProfile {P::TorsoSurfaceGrid grid;size_t samples=0,shapes=0;};
inline M::Vec3 Lerp(M::Vec3 a,M::Vec3 b,float t){return a+(b-a)*t;}
inline float Ramp(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
inline P::ColliderSet BodyRig(const BodyBones& bones,const BodyProfile* profile=nullptr){
 auto c=HeadColliders();auto& p=bones.p;auto& v=bones.valid;using B=BodyBones;
 float span=v[B::LArm]&&v[B::RArm]?std::clamp((p[B::RArm]-p[B::LArm]).Length(),18.f,38.f):24.f;
 auto up=v[B::Neck]&&v[B::Spine2]?(p[B::Neck]-p[B::Spine2]).Normalized():M::Vec3{0,0,1};
 auto right=v[B::LArm]&&v[B::RArm]?(p[B::RArm]-p[B::LArm]).Normalized():M::Vec3{1,0,0};
 right=(right-up*right.Dot(up)).Normalized();auto fwd=up.Cross(right).Normalized();
 if(bones.forwardHintValid&&Finite(bones.forwardHint)){
  // FNV aiming can move the clavicles across the original sign-test threshold. The resulting
  // 180-degree flip mirrors an asymmetric fitted back/chest envelope. Skin bind axes give a
  // pose-following anatomical forward without inferring its sign from animated shoulder positions.
  auto hinted=(bones.forwardHint-up*bones.forwardHint.Dot(up)).Normalized();
  if(hinted.LengthSq()>.5f){fwd=hinted;right=fwd.Cross(up).Normalized();}
 }else if(v[B::Neck]&&(v[B::LClav]||v[B::RClav])){
  auto mid=v[B::LClav]&&v[B::RClav]?(p[B::LClav]+p[B::RClav])*.5f:(v[B::LClav]?p[B::LClav]:p[B::RClav]);
  if(fwd.Dot(mid-p[B::Neck])<-.5f){fwd=-fwd;right=fwd.Cross(up).Normalized();}
 }
 if(up.LengthSq()<.5f||right.LengthSq()<.5f||fwd.LengthSq()<.5f)return c;
 c.torsoValid=v[B::Neck]&&v[B::Spine2];c.torsoOrigin=p[B::Neck];c.torsoRight=right;c.torsoFwd=fwd;c.torsoUp=up;
 if(profile&&profile->grid.valid&&c.torsoValid)c.torsoSurface=profile->grid;
 // Follow the live articulated spine instead of leaving a cylinder glued to the head.
 struct Knot{float z,x,y;};std::vector<Knot> knots;
 for(auto id:{B::Neck,B::Spine2,B::Spine1,B::Spine0,B::Pelvis})if(v[id]){auto r=p[id]-c.torsoOrigin;knots.push_back({r.Dot(up),r.Dot(right),r.Dot(fwd)});}
 std::sort(knots.begin(),knots.end(),[](auto a,auto b){return a.z>b.z;});
 if(!knots.empty())for(size_t r=0;r<P::TorsoSurfaceGrid::kZRows;r++){
  float z=P::TorsoSurfaceGrid::kZMin+r*P::TorsoSurfaceGrid::kZStep,x=knots.back().x,y=knots.back().y;
  if(z>=knots.front().z){x=knots.front().x;y=knots.front().y;}
  else for(size_t k=0;k+1<knots.size();k++)if(z>=knots[k+1].z){float t=std::clamp((knots[k].z-z)/std::max(.001f,knots[k].z-knots[k+1].z),0.f,1.f);x=knots[k].x+(knots[k+1].x-knots[k].x)*t;y=knots[k].y+(knots[k+1].y-knots[k].y)*t;break;}
  c.torsoSurface.centerX[r]=x;c.torsoSurface.centerY[r]=y+c.torsoSurface.spineFwdOffset[r];
 }
 const bool surface=c.torsoSurface.valid;
 auto cap=[&](int i,M::Vec3 a,M::Vec3 b,float radius){if(Finite(a)&&Finite(b)&&radius>0)c.capsules[i]={true,a,b,radius,false};};
 if(v[B::Head]&&v[B::Neck])cap(0,Lerp(p[B::Head],p[B::Neck],.72f),v[B::Spine2]?Lerp(p[B::Neck],p[B::Spine2],.16f):p[B::Neck]-up*3.5f,.145f*span);
 if(v[B::Neck]&&v[B::Spine2])cap(1,Lerp(p[B::Neck],p[B::Spine2],.28f),p[B::Spine2],(surface?.19f:.29f)*span);
 if(!surface&&v[B::Spine2]&&v[B::Spine1])cap(2,p[B::Spine2],p[B::Spine1],.26f*span);
 for(int side=0;side<2;side++){
  auto clav=side?B::RClav:B::LClav,arm=side?B::RArm:B::LArm,fore=side?B::RFore:B::LFore;
  if(v[clav]&&v[arm])cap(3+side,Lerp(p[clav],p[arm],.22f)-up*.8f,p[arm]-up*.8f,.14f*span);
  if(v[arm]&&v[fore])cap(5+side,p[arm],Lerp(p[arm],p[fore],.85f),.165f*span);
 }
 if((!surface||c.torsoSurface.activeZMin> -34)&&v[B::Spine1]&&v[B::Spine0])cap(7,p[B::Spine1],p[B::Spine0],.25f*span);
 if((!surface||c.torsoSurface.activeZMin> -42)&&v[B::Pelvis]&&v[B::Spine0])cap(8,p[B::Spine0],p[B::Pelvis]+(p[B::Pelvis]-p[B::Spine0]).Normalized()*4,.30f*span);
 if(!surface&&v[B::Neck]&&v[B::Spine2]){
  auto chest=Lerp(p[B::Neck],p[B::Spine2],.52f)+fwd*(.22f*span);cap(9,chest-right*(.21f*span),chest+right*(.21f*span),.25f*span);
  auto back=Lerp(p[B::Neck],p[B::Spine2],.34f)-fwd*(.04f*span);cap(12,back-right*(.32f*span),back+right*(.32f*span),.25f*span);
  auto rib=Lerp(p[B::Neck],p[B::Spine2],.78f)+fwd*(.04f*span);cap(13,rib-right*(.20f*span),rib+right*(.20f*span),.25f*span);
  auto neck=Lerp(p[B::Neck],p[B::Spine2],.22f);
  if(v[B::LArm])cap(14,neck-right*(.08f*span),p[B::LArm]-fwd*(.08f*span),.16f*span);
  if(v[B::RArm])cap(15,neck+right*(.08f*span),p[B::RArm]-fwd*(.08f*span),.16f*span);
 }
 return c;
}
// Points must be visible torso/neck skin or armor, with arm/head/weapon samples excluded.
inline BodyProfile FitTorsoSurface(const std::vector<M::Vec3>& points,const P::ColliderSet& c){
 BodyProfile out;out.samples=points.size();if(!c.torsoValid||points.size()<80)return out;
 auto& grid=out.grid;grid.centerX=c.torsoSurface.centerX;grid.centerY=c.torsoSurface.centerY;
 std::array<unsigned,P::TorsoSurfaceGrid::kZRows> counts{};size_t accepted=0;
 for(auto point:points){auto d=point-c.torsoOrigin;float z=d.Dot(c.torsoUp);if(z< -50||z>4)continue;
  float row=(z+50)/P::TorsoSurfaceGrid::kZStep;int r=std::clamp((int)std::round(row),0,27);
  float x=d.Dot(c.torsoRight)-grid.centerX[r],y=d.Dot(c.torsoFwd)-grid.centerY[r];float radius=std::sqrt(x*x+y*y);
  if(radius<1||radius>30)continue;float theta=std::atan2(y,x);
  // Upstream grid column zero is -pi, not zero: preserve front/back orientation.
  int col=(int)std::round((theta+3.141592654f)/6.283185307f*36)%36;
  grid.radii[r*36+col]=std::max(grid.radii[r*36+col],radius);counts[r]++;accepted++;
 }
 unsigned rows=0;for(auto n:counts)if(n>=8)rows++;
 if(accepted<80||rows<4)return out;
 // The upstream finalizer fills narrow holes and tapers the nape without extruding the back above it.
 P::FinalizeTorsoSurfaceGrid(grid,3.6f);return out;
}
struct BodyVertexRest {
 std::array<float,P::ColliderSet::kMaxCapsules> sd{};float side=0,forward=0;
};
inline std::vector<BodyVertexRest> BodyRest(const std::vector<M::Vec3>& positions,const P::ColliderSet& c,const std::vector<A::MeshEdge>& edges){
 std::vector<BodyVertexRest> cache(positions.size());M::Vec3 normal;
 for(size_t v=0;v<positions.size();v++){
  auto p=positions[v];auto& r=cache[v];r.side=Ramp(1.5f,4.5f,p.y)-Ramp(-1.f,-4.f,p.y);r.forward=(p-c.torsoOrigin).Dot(c.torsoFwd);
  for(size_t i=0;i<r.sd.size();i++){r.sd[i]=320;if(c.capsules[i].valid)P::EvalCapsuleSignedDist(p,c.capsules[i],r.sd[i],normal);}
 }
 // Continuous front/back hints across connected cards, as in the original final-vertex pass.
 for(int pass=0;pass<8;pass++){
  std::vector<float> sum(cache.size()),weight(cache.size(),2);
  for(size_t i=0;i<cache.size();i++)sum[i]=cache[i].side*2;
  for(auto e:edges)if(e.u<cache.size()&&e.v<cache.size()){sum[e.u]+=cache[e.v].side;sum[e.v]+=cache[e.u].side;weight[e.u]++;weight[e.v]++;}
  for(size_t i=0;i<cache.size();i++)cache[i].side=sum[i]/weight[i];
 }
 return cache;
}
inline float BodyMobility(M::Vec3 rest,float pin){return 1-std::clamp(pin,0.f,1.f)*(1-Ramp(-1.5f,-4.5f,rest.z));}
struct BodyProjection {bool valid=true,hit=false,limited=false;};
struct BodyBounds {
 struct Capsule {size_t index;M::Vec3 lo,hi,a,ab;float invLengthSq,reachSq;};
 std::vector<Capsule> capsules;
};
inline BodyBounds MakeBodyBounds(const P::ColliderSet& c,float margin){
 BodyBounds bounds;bounds.capsules.reserve(c.capsules.size());
 for(size_t i=0;i<c.capsules.size();i++)if(c.capsules[i].valid){auto& cap=c.capsules[i];
  float reach=cap.radius+(c.torsoSurface.valid?0.f:margin)+.001f;auto ab=cap.b-cap.a;
  bounds.capsules.push_back({i,{std::min(cap.a.x,cap.b.x)-reach,std::min(cap.a.y,cap.b.y)-reach,std::min(cap.a.z,cap.b.z)-reach},{std::max(cap.a.x,cap.b.x)+reach,std::max(cap.a.y,cap.b.y)+reach,std::max(cap.a.z,cap.b.z)+reach},cap.a,ab,ab.LengthSq()>1e-8f?1/ab.LengthSq():0,reach*reach});
 }return bounds;
}
inline bool NearCapsule(M::Vec3 point,const BodyBounds::Capsule& b){
 if(point.x<b.lo.x||point.x>b.hi.x||point.y<b.lo.y||point.y>b.hi.y||point.z<b.lo.z||point.z>b.hi.z)return false;
 auto ap=point-b.a;float t=std::clamp(ap.Dot(b.ab)*b.invLengthSq,0.f,1.f);return (ap-b.ab*t).LengthSq()<b.reachSq;
}
inline BodyProjection ProtectBody(M::Vec3 rest,M::Vec3& target,float pin,const BodyVertexRest& cached,const P::ColliderSet& c,float margin,float motionLimit,float correctionLimit,const BodyBounds* bounds=nullptr,float mobilityScale=1.f){
 BodyProjection result;const auto original=target;float mobility=BodyMobility(rest,pin)*std::clamp(mobilityScale,0.f,1.f);
 if(!Finite(rest)||!Finite(target)){result.valid=false;return result;}
 if(!c.torsoValid||mobility<.001f)return result;
 auto side=(int8_t)(cached.side>.35f?1:cached.side<-.35f?-1:0);
 float z=(target-c.torsoOrigin).Dot(c.torsoUp),lift=P::CollarMaskLift(c.torsoSurface,side);
 float zone=1-Ramp(lift-1.5f,lift+1.5f,z),torsoWeight=zone*mobility;
 bool bodyZone=(rest-c.torsoOrigin).Dot(c.torsoUp)<1.5f;
 // Preserve the authored side of the chest/back; never flip a strand through the torso centerline.
 if(bodyZone&&std::abs(cached.side)>.001f&&torsoWeight>.001f){
  float lateral=std::abs((target-c.torsoOrigin).Dot(c.torsoRight));float fade=1-std::clamp((lateral-8)/4.5f,0.f,1.f);
  auto projected=target;if(P::ProjectPointToTorsoCoronalSide(projected,cached.side>0?1:-1,cached.forward,5.5f,c.torsoOrigin,c.torsoFwd))target+=(projected-target)*(std::abs(cached.side)*torsoWeight*fade);
 }
 for(int pass=0;pass<3;pass++){
  const auto passStart=target;
  if(c.torsoSurface.valid&&torsoWeight>.001f){auto p=target;
   if(P::ProjectPointOutsideTorsoSurfaceDirectional(p,c,margin+P::BackHairExtraMargin(cached.side),side,bodyZone))target+=(p-target)*torsoWeight;
  }
  const auto projectCapsule=[&](size_t i){
   float r=cached.sd[i];float floor=c.torsoSurface.valid?(r>=0?std::min(r-.02f,0.f):r-.02f):(r>=0?std::clamp(r-.02f,0.f,margin):r-.02f);
   if(i>=16&&c.capsules[i].isFitted)floor=.12f;
   auto p=target;if(P::ProjectPointOutsideCapsuleSmooth(p,c.capsules[i],floor,cached.side,bodyZone,c.torsoFwd,c.torsoRight,c.torsoOrigin))target+=(p-target)*mobility;
  };
  if(bounds){for(const auto& b:bounds->capsules)if(NearCapsule(target,b))projectCapsule(b.index);}
  else for(size_t i=0;i<c.capsules.size();i++)if(c.capsules[i].valid)projectCapsule(i);
  // All projections are pure: an unchanged pass is already a fixed point.
  if(target.x==passStart.x&&target.y==passStart.y&&target.z==passStart.z)break;
 }
 // Body contacts may need more travel than the ordinary two-unit sway, but never unbounded travel.
 auto correction=target-original;float maxCorrection=correctionLimit*mobility;
 result.limited=correction.Length()>maxCorrection+.0001f;target=original+M::ClampLength(correction,maxCorrection);
 target=rest+M::ClampLength(target-rest,motionLimit+maxCorrection);
 result.hit=(target-original).LengthSq()>1e-6f;result.valid=Finite(target);return result;
}
}
