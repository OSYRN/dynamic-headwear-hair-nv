#include "PortCore.h"
#include "ScalpProtection.h"
#include "BodyCollision.h"
#include "nif.h"
#include <cstdio>
#include <fstream>
#include <limits>
#include <stdexcept>
using namespace HairPort;
static void Require(bool c,const char* m){if(!c)throw std::runtime_error(m);}
static float Motion(const std::shared_ptr<const A::AnalyzedHairAsset>& asset,const std::vector<M::Vec3>& vertices){
 BodyBones bones;bones.valid.fill(true);bones.p={M::Vec3{0,0,0},{0,0,-7.3f},{0,-1,-22},{0,-1,-31},{0,-1,-39},{0,-1,-46},{-4,1,-10},{4,1,-10},{-11,1,-12},{11,1,-12},{-14,1,-24},{14,1,-24}};
 P::HairPhysicsInstance physics;auto colliders=BodyRig(bones);M::Transform frame{};physics.Initialize(*asset,colliders,frame);
 auto cache=BodyRest(vertices,colliders,asset->meshEdges);
 P::SolverConfig config;config.gravity=220;config.shortHairStiffness=.88f;config.idleMotion=.25f;
 std::vector<P::SegmentTransform> segments;std::vector<uint32_t> offsets;float maximum=0;
 std::vector<float> restClearance(vertices.size());
 for(auto v:asset->activeVertexIndices)restClearance[v]=RestSkullClearance(vertices[v],colliders.head);
 for(int f=0;f<240;f++){
  float a=std::sin(f/60.f*2)*.5f;frame.rot=M::Mat3::FromColumns({std::cos(a),std::sin(a),0},{-std::sin(a),std::cos(a),0},{0,0,1});frame.pos={std::sin(f/90.f)*3,0,0};
  physics.Step(1.f/60,frame,colliders,config);physics.ComputeSegmentTransforms(segments,offsets);
  for(auto v:asset->activeVertexIndices){M::Vec3 out;Require(v<vertices.size(),"bad active vertex");Require(Deform(vertices[v],asset->bindings[v],segments,offsets,2,out),"nonfinite deformation");auto result=ProtectBody(vertices[v],out,asset->bindings[v].pinWeight,cache[v],colliders,.35f,2,8);Require(result.valid,"invalid body result");float limit=2+8*BodyMobility(vertices[v],asset->bindings[v].pinWeight);Require(ProtectSkullSurface(vertices[v],out,colliders.head,restClearance[v],.2f,limit),"invalid skull guard");Require(RestSkullClearance(out,colliders.head)>=std::min(.2f,restClearance[v]-.02f)-.0002f,"curved skull clearance violated");auto move=(out-vertices[v]).Length();Require(move<=limit+.001f,"displacement exceeded cap");maximum=std::max(maximum,move);}
 }
 return maximum;
}
int main(int argc,char** argv){try{
 Require(argc>=2,"manifest required");
 Require(HairAnchor("FaceGenHairNoHat")&&HairAnchor("facegenhair")&&HairAnchor("FaceGenHairNoHat:0"),"standard hair discovery failed");
 for(auto name:{"FaceGenHead","FaceGenEyes","FaceGenBeard","FaceGenHairHat","WeaponHair","HairBrush"})Require(!HairAnchor(name),"non-hair geometry accepted");
 Require(PhysicsTag("HDT Havok Path")&&PhysicsTag("SMP Bones")&&!PhysicsTag("NoHat"),"physics exclusion failed");
 Require(!ValidTopology(20,{0,1,20})&&!ValidTopology(20,{0,1})&&!ValidTopology(60001,{0,1,2}),"invalid topology accepted");
 M::Transform a,b;a.pos={18,-7,70};b.pos={3,5,10};a.rot=M::Mat3::FromColumns({0,1,0},{-1,0,0},{0,0,1});a.scale=1.15f;
 auto head=a.Inverse().Compose(b).ApplyPoint({1,2,3});auto local=b.Inverse().Compose(a).ApplyPoint(head);Require((local-M::Vec3{1,2,3}).Length()<.0001f,"head/local roundtrip failed");
 std::ifstream manifest(argv[1]);std::string path;unsigned files=0,shapes=0,moving=0,shorts=0,held=0,fineTotal=0;float maxMove=0;
 while(std::getline(manifest,path)){
  if(!path.empty()&&path.back()=='\r')path.pop_back();if(path.empty())continue;nif::File file;file.load(path);files++;
  for(size_t i=0;i<file.blocks.size();i++){
   auto type=file.typeOf(i);if(type!="NiTriShape"&&type!="NiTriStrips")continue;
   nif::Geometry geometry;geometry.read(file.blocks[i]);if(geometry.data<0)continue;
   std::string name=geometry.av.name<file.strings.size()?file.strings[geometry.av.name]:"";
   if(path.find("simple-inspect")==std::string::npos&&Lower(name).find("hat")!=std::string::npos&&Lower(name).find("nohat")==std::string::npos)continue;
   nif::GeometryData data;data.read(file.blocks[geometry.data],type=="NiTriStrips");std::vector<M::Vec3> vertices;std::vector<uint32_t> indices;
   for(auto v:data.vertices){Require(Finite({v.x,v.y,v.z}),"invalid input vertex");vertices.push_back({v.x,v.y,v.z});}
   for(auto t:data.triangles)for(auto v:t.v)indices.push_back(v);
   Require(ValidTopology(vertices.size(),indices),"invalid NIF topology");A::AnalyzerConfig cfg;cfg.enableFineStrands=argc>2;auto asset=A::AnalyzeHair(Input(vertices,indices,name.c_str()),cfg);shapes++;
   unsigned fine=0,totalNodes=0;for(auto& c:asset->chains){totalNodes+=(unsigned)c.restNodes.size();if(c.isFineStrand){fine++;Require(c.parentChain>=0&&(unsigned)c.parentChain<c.id,"invalid fine parent");}}Require(asset->chains.size()<=cfg.maxTotalChains&&totalNodes<=cfg.maxTotalNodes,"guide budget exceeded");fineTotal+=fine;
   if(asset->chains.empty()||asset->activeVertexIndices.empty()){shorts++;printf("SKIP rigid/short: %s [%s]\n",path.c_str(),name.c_str());continue;}
   float displacement=Motion(asset,vertices);maxMove=std::max(maxMove,displacement);if(displacement>.00001f)moving++;else held++;
   printf("PASS %s [%s] vertices=%zu chains=%zu fine=%u wisps=%u maxMove=%.4f\n",path.c_str(),name.c_str(),vertices.size(),asset->chains.size(),fine,asset->wispCount,displacement);
  }
 }
 Require(files>=10&&moving>=5,"too few hair fixtures tested");printf("SUMMARY files=%u shapes=%u moving=%u rigidOrShort=%u effectivelyPinned=%u fineGuides=%u framesPerShape=240 maxDisplacement=%.4f policyChecks=passed\n",files,shapes,moving,shorts,held,fineTotal,maxMove);return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
