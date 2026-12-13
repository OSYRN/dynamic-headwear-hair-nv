#ifdef LEGACY_CONTACTS
#include "../baseline-src/BodyCollision.h"
#else
#include "BodyCollision.h"
#endif
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <execution>
#include <numeric>
using namespace HairPort;
int main(int argc,char** argv){
 BodyBones bones;bones.valid.fill(true);bones.p={M::Vec3{0,0,0},{0,0,-7.3f},{0,-1,-22},{0,-1,-31},{0,-1,-39},{0,-1,-46},{-4,1,-10},{4,1,-10},{-11,1,-12},{11,1,-12},{-14,1,-24},{14,1,-24}};
 auto rig=BodyRig(bones);std::vector<M::Vec3> samples;for(int r=0;r<21;r++)for(int c=0;c<100;c++){float z=-38+r*1.8f,a=c*6.283185307f/100;auto p=rig.torsoOrigin+rig.torsoRight*(9*std::cos(a))+rig.torsoFwd*((std::sin(a)>0?7.f:4.5f)*std::sin(a))+rig.torsoUp*z;samples.push_back(p);}auto profile=FitTorsoSurface(samples,rig);rig=BodyRig(bones,&profile);const auto bounds=MakeBodyBounds(rig,.35f);
 std::mt19937 random(130126);std::uniform_real_distribution<float> xy(-18,18),z(-45,16),delta(-3,3),pins(0,1);std::vector<M::Vec3> rest,target;std::vector<float> pin,clearance;for(int i=0;i<100000;i++){M::Vec3 p{xy(random),xy(random),z(random)};rest.push_back(p);target.push_back(p+M::Vec3{delta(random),delta(random),delta(random)});pin.push_back(pins(random));clearance.push_back(RestSkullClearance(p,rig.head));}auto cache=BodyRest(rest,rig,{});
 struct Result{M::Vec3 point;uint32_t flags;};std::vector<Result> results(300000);std::vector<size_t> ids(rest.size());std::iota(ids.begin(),ids.end(),0);
 bool parallel=argc>2;auto start=std::chrono::steady_clock::now();for(int pass=0;pass<3;pass++){
 auto work=[&](size_t i){auto out=target[i];auto hit=ProtectBody(rest[i],out,pin[i],cache[i],rig,.35f,2,8,&bounds);bool safe=ProtectSkullSurface(rest[i],out,rig.head,clearance[i],.2f,2+8*BodyMobility(rest[i],pin[i]));uint32_t flags=(int)hit.valid|(int)hit.hit<<1|(int)hit.limited<<2|(int)safe<<3;results[pass*rest.size()+i]={out,flags};};
 if(parallel)std::for_each(std::execution::par,ids.begin(),ids.end(),work);else for(auto i:ids)work(i);
 }
 auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();uint64_t hash=1469598103934665603ull;for(auto& r:results){uint32_t bits[3];memcpy(bits,&r.point,12);for(auto b:bits)hash=(hash^b)*1099511628211ull;hash=(hash^r.flags)*1099511628211ull;}
 printf("RESULT cases=300000 parallel=%d hash=%016llx elapsed=%.3fms\n",parallel,(unsigned long long)hash,ms);if(argc>1){FILE* f=nullptr;fopen_s(&f,argv[1],"wb");if(!f)return 2;fwrite(results.data(),sizeof(Result),results.size(),f);fclose(f);}return 0;
}