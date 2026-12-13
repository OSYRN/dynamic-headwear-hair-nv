#include "GearCollision.h"
#include <cstdio>
#include <stdexcept>
using namespace HairPort;
static void Check(bool x,const char* m){if(!x)throw std::runtime_error(m);}
int main(){try{
 Check(HairAnchor("FaceGenHairHat",true)&&HairAnchor("FaceGenHairHat:0",true)&&!HairAnchor("FaceGenHairHat",false),"hat switch failed");for(auto n:{"FaceGenHead","WeaponHat","Hat","FaceGenHairHatExtra"})Check(!HairAnchor(n,true),"unrelated geometry accepted");
 Check(!FitBackpack({}).valid,"empty pack accepted");std::vector<M::Vec3> pts;for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)for(int z=-1;z<=1;z++)pts.push_back({13.f*x,-12.f+7*y,-24.f+17*z});auto fit=FitBackpack(pts);Check(fit.valid&&fit.capsules[0].isFitted,"pack fit failed");
 for(int turn=0;turn<360;turn++){float a=turn*.01745329252f;M::Transform frame;frame.rot=M::Mat3::FromColumns({std::cos(a),std::sin(a),0},{-std::sin(a),std::cos(a),0},{0,0,1});frame.pos={2,3,4};P::ColliderSet c;TransformGear(fit,frame,c);for(int i=0;i<2;i++){auto cap=c.capsules[16+i];Check(cap.valid&&Finite(cap.a)&&Finite(cap.b),"invalid gear transform");Check((cap.a-frame.ApplyPoint(fit.capsules[i].a)).Length()<.0001f,"pack failed to follow pose");Check(std::abs(cap.radius-7)<.0001f,"pack radius changed");}for(int i=0;i<16;i++)Check(!c.capsules[i].valid,"body collider overwritten");}
 pts[0].x=std::numeric_limits<float>::quiet_NaN();Check(!FitBackpack(pts).valid,"nonfinite pack accepted");printf("PASS gear fit, 360 attachment transforms, separate capsule slots, finite bounds and exact hat-hair discovery\n");return 0;
 }catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
