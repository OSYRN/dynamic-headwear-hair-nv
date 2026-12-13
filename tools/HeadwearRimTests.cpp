#include "HeadwearModel.h"
#include "LegacyHeadwearFit.h"
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <stdexcept>
using namespace HeadwearFit;
static void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static std::vector<C::Triangle> Ellipsoid(V center,V radii,C::Aabb& bounds){
 std::vector<C::Triangle> triangles;
 for(unsigned z=0;z<32;z++)for(unsigned a=0;a<64;a++){
  auto point=[&](unsigned zz,unsigned aa){const float t=zz*3.14159265f/32,s=aa*6.2831853f/64;return center+V{radii.x*std::sin(t)*std::cos(s),radii.y*std::sin(t)*std::sin(s),radii.z*std::cos(t)};};
  auto p=point(z,a),q=point(z+1,a),r=point(z+1,a+1),s=point(z,a+1);bounds.Expand(p);bounds.Expand(q);bounds.Expand(r);bounds.Expand(s);C::Triangle t;if(C::MakeTriangle(p,q,r,t))triangles.push_back(t);if(C::MakeTriangle(p,r,s,t))triangles.push_back(t);
 }return triangles;
}
static std::vector<C::Triangle> Cylinder(C::Aabb& bounds){
 std::vector<C::Triangle> triangles;for(unsigned a=0;a<128;a++){
  const float u=a*6.2831853f/128,v=(a+1)*6.2831853f/128;V p{6*std::cos(u),6*std::sin(u),8},q{6*std::cos(v),6*std::sin(v),8},r{q.x,q.y,16},s{p.x,p.y,16};for(auto x:{p,q,r,s})bounds.Expand(x);C::Triangle t;for(auto x: {std::array<V,3>{p,q,r},std::array<V,3>{p,r,s},std::array<V,3>{s,r,V{0,0,16}}})if(C::MakeTriangle(x[0],x[1],x[2],t))triangles.push_back(t);
 }return triangles;
}
static float Gradient(const std::vector<V>& source,const std::vector<V>& fitted){float peak=0;for(size_t i=1;i<source.size();i++){const auto a=fitted[i]-source[i],b=fitted[i-1]-source[i-1];peak=std::max(peak,(a-b).Length()/(source[i]-source[i-1]).Length());}return peak;}
static void Synthetic(){
 C::Aabb capBounds,headBounds;C::TriangleBVH cap,head;cap.Build(Cylinder(capBounds));head.Build(Ellipsoid({0,0,-1.4f},{4,4,14},headBounds));const auto origin=C::SkullOriginFromHeadAabb(headBounds);Check(capBounds.min.z>origin.z,"Fixture must reproduce a cap edge above the skull origin");
 for(float radius:{7.f,8.f,10.f})for(float spacing:{.05f,.20f,.50f}){
  std::vector<V> source;for(float z=-10;z<=16;z+=spacing)source.push_back({radius,0,z});const auto untouched=source;
  auto legacy=HeadwearFitLegacy::Fit(source,cap,capBounds,head,headBounds,{});auto result=Fit(source,cap,capBounds,head,headBounds,{});Check(legacy.valid&&result.valid,"Synthetic fit rejected");Check(std::memcmp(source.data(),untouched.data(),source.size()*sizeof(V))==0,"Fitting changed original positions");const float before=Gradient(source,legacy.vertices),after=Gradient(source,result.vertices);Check(after<1.5f&&after<before*.5f,"Abrupt cap-edge bend was not smoothed");size_t partial=0;for(auto p:result.pins)if(p>0&&p<1)partial++;Check(partial>3,"Motion hold did not taper below the rim");
  printf("SYNTH radius=%.1f spacing=%.2f slopeBefore=%.4f slopeAfter=%.4f blended=%zu partialPins=%zu\n",radius,spacing,before,after,result.blended,partial);
 }
 Check(Smooth(0)==0&&Smooth(1)==1,"Taper endpoints changed");const auto rim=BuildRim(cap,origin,capBounds);Check(rim.valid,"High cap rim was not detected");float za=0,ra=0,zb=0,rb=0;Check(SampleRim(rim,{-1,.00001f,0},za,ra)&&SampleRim(rim,{-1,-.00001f,0},zb,rb),"Rim lookup failed at angle wrap");Check(std::abs(za-zb)<.01f&&std::abs(ra-rb)<.01f,"Circular rim seam appeared");
}
int main(int argc,char** argv){try{
 Synthetic();Check(argc>=3,"cap NIF and hair manifest required");std::ifstream input(argv[1],std::ios::binary);nif::Bytes bytes((std::istreambuf_iterator<char>(input)),{});const auto parts=HeadwearModel::Read(bytes);C::Aabb capBounds,headBounds;std::vector<C::Triangle> triangles;for(auto& p:parts)HeadwearModel::AddTriangles(p.vertices,p.indices,triangles,capBounds);C::TriangleBVH cap,head;cap.Build(triangles);head.Build(Ellipsoid({0,.66f,6.88f},{6.03f,6.92f,7.86f},headBounds));
 std::ifstream manifest(argv[2]);std::string path;size_t styles=0,shapes=0,blendStyles=0,splitStyles=0,unsupported=0,locked=0,free=0;float maximum=0;
 while(std::getline(manifest,path)){
  if(!path.empty()&&path.back()=='\r')path.pop_back();if(path.empty())continue;nif::File file;
  try{file.load(path);}catch(const std::exception& e){unsupported++;printf("SKIP_PARSE %s reason=%s\n",path.c_str(),e.what());continue;}
  size_t count=0,blended=0;for(size_t b=0;b<file.blocks.size();b++){
   const auto type=file.typeOf(b);if(type!="NiTriShape"&&type!="NiTriStrips")continue;nif::Geometry g;g.read(file.blocks[b]);const auto name=HairPort::Lower(g.av.name<file.strings.size()?file.strings[g.av.name]:"");if(g.skin>=0||g.data<0||(name!="nohat"&&name.rfind("nohat:",0)!=0))continue;nif::GeometryData data;data.read(file.blocks[g.data],type=="NiTriStrips");std::vector<V> rest;for(auto p:data.vertices)rest.push_back({p.x,p.y,p.z});
   const auto original=rest;auto result=Fit(rest,cap,capBounds,head,headBounds,{});if(!result.valid){unsupported++;auto diagnostic=Settings{};diagnostic.maxPush=32;auto wide=Fit(rest,cap,capBounds,head,headBounds,diagnostic);printf("SKIP_FIT %s reason=%s diagnosticPeak=%.3f\n",path.c_str(),result.reason.c_str(),wide.maxPush);continue;}Check(std::memcmp(rest.data(),original.data(),rest.size()*sizeof(V))==0,"Real-hair source modified");auto old=HeadwearFitLegacy::Fit(rest,cap,capBounds,head,headBounds,{});auto oldRim=C::BuildRimProfile(cap,C::SkullOriginFromHeadAabb(headBounds),capBounds);
   for(size_t i=0;i<rest.size();i++){
    Check(HairPort::Finite(result.vertices[i])&&(result.vertices[i]-rest[i]).Length()<=16.001f,"Real-hair displacement safety limit failed");Check(result.pins[i]>=0&&result.pins[i]<=1,"Invalid real-hair motion pin");
    if(old.valid){auto hard=HeadwearFitLegacy::Evaluate(rest[i],C::SkullOriginFromHeadAabb(headBounds),cap,head,oldRim,{});if(hard.moved&&!hard.feathered)Check((result.vertices[i]-old.vertices[i]).Length()<1e-4f,"Covered hair was loosened through the cap");}
    if(rest[i].z<capBounds.min.z-40)Check((result.vertices[i]-rest[i]).Length()<1e-5f,"Distant hanging length changed");if(result.pins[i]>=.999f)locked++;else free++;
   }count++;shapes++;blended+=result.blended;maximum=std::max(maximum,result.maxPush);
  }
  if(count){styles++;if(count>1)splitStyles++;if(blended)blendStyles++;printf("STYLE %s shapes=%zu blended=%zu\n",path.c_str(),count,blended);fflush(stdout);}
 }
 Check(styles>=8&&blendStyles>=5,"Insufficient real hairstyles exercised");printf("PASS rim continuity across 9 density/volume cases; styles=%zu shapes=%zu blendedStyles=%zu multiPartStyles=%zu unsupported=%zu locked=%zu free=%zu maxPush=%.4f; sources unchanged, covered fit retained, free distant lengths retained\n",styles,shapes,blendStyles,splitStyles,unsupported,locked,free,maximum);return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}


