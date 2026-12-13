#include "ScalpProtection.h"
#include <cstdio>
#include <stdexcept>
using namespace HairPort;
static void Require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
 P::EllipsoidCollider skull;skull.valid=true;skull.center={0,1.5f,5.5f};skull.radii={5.5f,6.2f,8};
 uint64_t cases=0,hits=0;
 for(int ring=0;ring<24;ring++)for(int angle=0;angle<48;angle++){
  float z=-.98f+1.96f*ring/23.f,a=6.2831853f*angle/48.f,r=std::sqrt(1-z*z);
  M::Vec3 normal{r*std::cos(a),r*std::sin(a),z};
  for(float layer:{.97f,1.f,1.03f,1.15f}){
   M::Vec3 rest=skull.center+M::Vec3{normal.x*skull.radii.x,normal.y*skull.radii.y,normal.z*skull.radii.z}*layer;
   float restSD=RestSkullClearance(rest,skull),floor=std::min(.2f,restSD-.02f);M::Vec3 original=rest;
   Require(ProtectSkullSurface(rest,original,skull,restSD,.2f,2)&& (original-rest).LengthSq()==0,"rest shape changed");
   for(int f=0;f<120;f++){
    // High-frequency changes exercise inward movement during fast yaw and sideways turns.
    M::Vec3 position=rest+M::Vec3{std::sin(f*.31f)*4,std::cos(f*.23f)*4,std::sin(f*.19f)*3};auto before=position;
    Require(ProtectSkullSurface(rest,position,skull,restSD,.2f,2),"nonfinite projection");
    Require((position-rest).Length()<=2.0001f,"displacement cap broken");
    Require(RestSkullClearance(position,skull)>=floor-.0002f,"curved skull clearance violated");
    if((position-before).LengthSq()>1e-6f)hits++;cases++;
   }
  }
 }
 // An authored overlap stays in place at rest and never becomes materially deeper during movement.
 M::Vec3 rest{0,1.5f,13.4f},inside{0,1.5f,12.8f};float baseline=RestSkullClearance(rest,skull);
 Require(ProtectSkullSurface(rest,inside,skull,baseline,.2f,2)&&RestSkullClearance(inside,skull)>=baseline-.0202f,"authored overlap worsened");
 M::Vec3 bad{(std::numeric_limits<float>::quiet_NaN)(),0,0};Require(!ProtectSkullSurface(rest,bad,skull,baseline,.2f,2),"nonfinite input accepted");
 printf("PASS curved skull guard: %llu fast-turn projections, %llu bounded corrections, authored-rest preservation and clearance-floor checks\n",(unsigned long long)cases,(unsigned long long)hits);return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
