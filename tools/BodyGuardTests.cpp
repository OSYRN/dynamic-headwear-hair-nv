#include "BodyCollision.h"
#include <cstdio>
#include <stdexcept>
using namespace HairPort;
static void Require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
static BodyBones Bones(){BodyBones b;b.valid.fill(true);b.p={M::Vec3{0,0,0},{0,0,-7.3f},{0,-1,-22},{0,-1,-31},{0,-1,-39},{0,-1,-46},{-4,1,-10},{4,1,-10},{-11,1,-12},{11,1,-12},{-14,1,-24},{14,1,-24}};return b;}
int main(){try{
 auto bones=Bones();auto rig=BodyRig(bones);Require(rig.torsoValid,"missing torso frame");
 Require(rig.capsules[9].valid&&rig.capsules[12].valid&&rig.capsules[5].valid,"chest/back/arm fallback missing");
 auto empty=BodyRig({});Require(!empty.torsoValid,"invalid bones accepted");
 // Regression: the old clavicle sign heuristic can flip front/back as weapon animations cross -0.5.
 bool legacyFlip=false;for(int frame=0;frame<360;frame++){
  auto pose=bones;pose.p[BodyBones::Spine2]={0,0,-22};float shift=-.5f+std::sin(frame*.07f)*.25f;
  pose.p[BodyBones::LClav].y=pose.p[BodyBones::RClav].y=shift;
  auto old=BodyRig(pose);legacyFlip=legacyFlip||old.torsoFwd.y<-.9f;
  pose.forwardHint={0,1,0};pose.forwardHintValid=true;auto fixed=BodyRig(pose);
  Require(fixed.torsoValid&&fixed.torsoFwd.y>.999f&&fixed.torsoRight.x>.999f,"weapon pose flipped anatomical frame");
 }
 Require(legacyFlip,"old weapon-pose failure was not reproduced");
 for(int frame=0;frame<360;frame++){
  auto pose=bones;float a=frame*.01745329252f;auto rotation=M::Mat3::FromColumns({std::cos(a),std::sin(a),0},{-std::sin(a),std::cos(a),0},{0,0,1});
  for(auto& p:pose.p)p=rotation.MulVec(p);pose.forwardHint=rotation.MulVec({0,1,0});pose.forwardHintValid=true;
  auto fittedPose=BodyRig(pose);auto expected=(pose.forwardHint-fittedPose.torsoUp*pose.forwardHint.Dot(fittedPose.torsoUp)).Normalized();
  Require(fittedPose.torsoFwd.Dot(expected)>.999f&&fittedPose.torsoRight.Cross(fittedPose.torsoFwd).Dot(fittedPose.torsoUp)>.999f,"anatomical frame failed to follow torso turn");
 }
 std::vector<M::Vec3> samples;
 for(int row=0;row<21;row++)for(int col=0;col<144;col++){
  float z=-38+row*1.8f,a=-3.141592654f+col*6.283185307f/144;
  float depth=std::sin(a)>0?7.f:4.5f;auto p=rig.torsoOrigin+rig.torsoRight*(9*std::cos(a))+rig.torsoFwd*(depth*std::sin(a))+rig.torsoUp*z;samples.push_back(p);
 }
 auto profile=FitTorsoSurface(samples,rig);Require(profile.grid.valid,"mesh-fit envelope failed");auto fitted=BodyRig(bones,&profile);
 M::Vec3 normal;float front=0,back=0;
 Require(P::EvalTorsoSurfaceSignedDist(rig.torsoOrigin+rig.torsoFwd*6+rig.torsoUp*-16,fitted,front,normal),"front field unavailable");
 Require(P::EvalTorsoSurfaceSignedDist(rig.torsoOrigin-rig.torsoFwd*6+rig.torsoUp*-16,fitted,back,normal),"back field unavailable");
 Require(front<0&&back>0,"asymmetric front/back envelope rotated");
 std::vector<M::Vec3> rest;for(int row=0;row<10;row++)for(int angle=0;angle<72;angle++){
  float a=angle*6.283185307f/72;rest.push_back(rig.torsoOrigin+rig.torsoRight*(11*std::cos(a))+rig.torsoFwd*(10*std::sin(a))+rig.torsoUp*(-3-row*3));
 }
 auto cache=BodyRest(rest,fitted,{});auto bounds=MakeBodyBounds(fitted,.35f);uint64_t cases=0,hits=0;float maximum=0;
 for(size_t v=0;v<rest.size();v++)for(int frame=0;frame<180;frame++){
  auto p=rest[v]+M::ClampLength(M::Vec3{std::sin(frame*.23f)*4,std::cos(frame*.19f)*4,std::sin(frame*.17f)*3},2);
  auto reference=p;auto expected=ProtectBody(rest[v],reference,(v%2)?1.f:0.f,cache[v],fitted,.35f,2,8);
  auto result=ProtectBody(rest[v],p,(v%2)?1.f:0.f,cache[v],fitted,.35f,2,8,&bounds);
  Require((p-reference).Length()<.00001f&&result.hit==expected.hit&&result.limited==expected.limited,"collision filtering changed result");
  Require(result.valid&&Finite(p),"body projection nonfinite");Require((p-rest[v]).Length()<=10.001f,"body correction cap exceeded");
  float skullRest=RestSkullClearance(rest[v],fitted.head);Require(ProtectSkullSurface(rest[v],p,fitted.head,skullRest,.2f,10),"skull reprojection failed");
  Require(RestSkullClearance(p,fitted.head)>=std::min(.2f,skullRest-.02f)-.0002f,"body fix broke scalp clearance");
  maximum=std::max(maximum,(p-rest[v]).Length());hits+=result.hit;cases++;
 }
 M::Vec3 crown{0,1,13};auto original=crown;auto crownCache=BodyRest({crown},fitted,{});
 auto crownResult=ProtectBody(crown,original,1,crownCache[0],fitted,.35f,2,8);Require(!crownResult.hit&&(original-crown).LengthSq()==0,"pinned crown moved");
 M::Vec3 lower=rig.torsoOrigin+rig.torsoFwd*2+rig.torsoUp*-16;auto lowerCache=BodyRest({lower},fitted,{});auto p=lower;
 auto lowerResult=ProtectBody(lower,p,1,lowerCache[0],fitted,.35f,2,8);Require(lowerResult.hit,"rigid lower hair not protected");
 float sd=0;Require(P::EvalTorsoSurfaceSignedDist(p,fitted,sd,normal)&&sd>.30f,"rigid lower hair stayed inside torso");
 auto invalid=lower;invalid.x=(std::numeric_limits<float>::quiet_NaN)();Require(!ProtectBody(lower,invalid,0,lowerCache[0],fitted,.35f,2,8).valid,"nonfinite input accepted");
 // Force large connected collision rings through the upstream parallel reprojection path.
 std::vector<M::Vec3> sheet;std::vector<A::MeshEdge> edges;
 for(int row=0;row<50;row++)for(int col=0;col<50;col++)sheet.push_back(rig.torsoOrigin+rig.torsoRight*(-12+col*.5f)-rig.torsoFwd*6+rig.torsoUp*(-8-row*.5f));
 for(uint32_t row=0;row<50;row++)for(uint32_t col=0;col<50;col++){uint32_t v=row*50+col;if(col<49)edges.push_back({v,v+1});if(row<49)edges.push_back({v,v+50});}
 auto sheetCache=BodyRest(sheet,fitted,edges);auto positions=sheet;std::vector<float> mobility(sheet.size(),1),side(sheet.size(),-1);std::vector<uint8_t> touched(sheet.size(),1),flags(sheet.size());
 struct Context{const std::vector<M::Vec3>* rest;const std::vector<BodyVertexRest>* cache;const P::ColliderSet* rig;const BodyBounds* bounds;std::vector<uint8_t>* flags;};Context context{&sheet,&sheetCache,&fitted,&bounds,&flags};
 auto reproject=[](void* ptr,uint32_t v,M::Vec3& p){auto& c=*(Context*)ptr;auto result=ProtectBody((*c.rest)[v],p,0,(*c.cache)[v],*c.rig,.35f,2,8,c.bounds);float sd=RestSkullClearance((*c.rest)[v],c.rig->head);bool ok=ProtectSkullSurface((*c.rest)[v],p,c.rig->head,sd,.2f,10);(*c.flags)[v]|=result.valid&&ok?2:1;};
 for(uint32_t v=0;v<positions.size();v++){positions[v]+=rig.torsoFwd*(v%2?2.f:-2.f);reproject(&context,v,positions[v]);}
 P::EdgeRelaxScratch scratch;P::RelaxCollisionEdgeStretch(positions,sheet,mobility,side,edges,touched,fitted.torsoOrigin,fitted.torsoFwd,fitted.torsoRight,fitted.torsoUp,reproject,&context,scratch,3);
 Require(scratch.movedVerts.size()>=512,"parallel collision ring not exercised");
 for(uint32_t v=0;v<positions.size();v++){Require(!(flags[v]&1)&&Finite(positions[v])&&(positions[v]-sheet[v]).Length()<=10.001f,"relaxed output invalid");float sd=RestSkullClearance(sheet[v],fitted.head);Require(RestSkullClearance(positions[v],fitted.head)>=std::min(.2f,sd-.02f)-.0002f,"edge relaxation broke scalp clearance");}
 Require(hits>0,"no collision corrections");
 // A graded hat hold must scale both contact correction and the final movement budget together.
 uint32_t graded=0;for(size_t v=0;v<rest.size();v+=7)for(float scale:{0.f,.1f,.25f,.5f,.9f,1.f}){
  const float pin=v%2?1.f:0.f;auto incoming=rest[v]+M::Vec3{0,1.5f,0},point=incoming;
  auto result=ProtectBody(rest[v],point,pin,cache[v],fitted,.35f,2,8,&bounds,scale);
  const float budget=8*BodyMobility(rest[v],pin)*scale;
  Require(result.valid&&(point-rest[v]).Length()<=2+budget+.001f,"Graded contact escaped matching movement budget");
  Require((point-incoming).Length()<=budget+.001f,"Graded contact exceeded correction budget");
  if(scale==0)Require((point-incoming).LengthSq()==0,"Fully held hair received a body correction");
  if(scale==1){auto baseline=incoming;auto original=ProtectBody(rest[v],baseline,pin,cache[v],fitted,.35f,2,8,&bounds);Require((baseline-point).LengthSq()==0&&original.hit==result.hit,"Unheld hair body response changed");}graded++;
 }printf("PASS graded hat contacts: %u partial/full hold cases; exact ordinary-contact result retained\n",graded);
 printf("PASS body guard: %llu moving/rigid cases, %llu corrections; 720 weapon-sign/turn cases, old frame flip reproduced, anatomical frame stable; exact filtered/reference match, fitted asymmetric torso orientation, chest/back/arm fallback, pinned crown, rigid lower strands, skull clearance and bounded output; %zu relaxed vertices in parallel ring; max displacement %.4f\n",(unsigned long long)cases,(unsigned long long)hits,scratch.movedVerts.size(),maximum);return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
