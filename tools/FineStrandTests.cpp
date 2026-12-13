#include "PortCore.h"
#include "nif.h"
#include <fstream>
#include <cstdio>
#include <stdexcept>
using namespace HairPort;
int main(int argc,char** argv){try{if(argc<2)throw std::runtime_error("manifest required");std::ifstream in(argv[1]);std::string path;size_t shapes=0,locked=0,fine=0;
 while(std::getline(in,path)){if(!path.empty()&&path.back()=='\r')path.pop_back();if(path.empty())continue;nif::File file;file.load(path);for(size_t i=0;i<file.blocks.size();i++){
 auto type=file.typeOf(i);if(type!="NiTriShape")continue;nif::Geometry g;g.read(file.blocks[i]);if(g.data<0)continue;std::string name=g.av.name<file.strings.size()?file.strings[g.av.name]:"";if(name!="NoHat"&&path.find("simple-inspect")==std::string::npos)continue;nif::GeometryData d;d.read(file.blocks[g.data],false);std::vector<M::Vec3> vertices;std::vector<uint32_t> indices;for(auto v:d.vertices)vertices.push_back({v.x,v.y,v.z});for(auto t:d.triangles)for(auto v:t.v)indices.push_back(v);auto input=Input(vertices,indices,name.c_str());A::AnalyzerConfig cfg;auto old=A::AnalyzeHair(input,cfg);cfg.enableFineStrands=true;auto next=A::AnalyzeHair(input,cfg);if(old->bindings.size()!=next->bindings.size())throw std::runtime_error("binding count changed");for(size_t v=0;v<old->bindings.size();v++)if(old->bindings[v].pinWeight>=.999f){locked++;if(next->bindings[v].pinWeight<.999f)throw std::runtime_error("locked root loosened: "+path);}for(auto& c:next->chains)if(c.isFineStrand){fine++;if(c.parentChain<0||(unsigned)c.parentChain>=c.id)throw std::runtime_error("invalid fine parent");}shapes++;
 }}if(shapes<10||fine<10)throw std::runtime_error("insufficient fine fixtures");printf("PASS fine guides: %zu shapes, %zu locked vertices preserved, %zu bounded child guides with earlier parents\n",shapes,locked,fine);return 0;
 }catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}
