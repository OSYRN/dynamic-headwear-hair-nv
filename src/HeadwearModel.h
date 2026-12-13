#pragma once
#include "HeadwearFit.h"
#include "../tools/nif.h"
namespace HeadwearModel {
struct Part {std::string name,type;bool skinned=false;std::vector<HeadwearFit::V> vertices;std::vector<uint32_t> indices;};
inline std::vector<Part> Read(const nif::Bytes& bytes){nif::File f;f.loadBytes(bytes);std::vector<Part> parts;
 for(size_t i=0;i<f.blocks.size();i++){const auto type=f.typeOf(i);if(type!="NiTriShape"&&type!="NiTriStrips")continue;nif::Geometry g;g.read(f.blocks[i]);if(g.data<0||g.data>=(int)f.blocks.size())throw std::runtime_error("cap data missing");nif::GeometryData d;d.read(f.blocks[g.data],type=="NiTriStrips");if(d.vertices.size()<3||d.vertices.size()>60000||d.triangles.size()>60000)throw std::runtime_error("cap geometry budget");Part p;p.skinned=g.skin>=0;p.name=g.av.name<f.strings.size()?f.strings[g.av.name]:"";p.type=type=="NiTriStrips"?"NiTriStripsData":"NiTriShapeData";for(auto v:d.vertices){HeadwearFit::V x{v.x,v.y,v.z};if(!HairPort::Finite(x)||x.Length()>250)throw std::runtime_error("invalid cap vertex");p.vertices.push_back(x);}for(auto t:d.triangles)for(auto j:t.v){if(j>=p.vertices.size())throw std::runtime_error("invalid cap triangle");p.indices.push_back(j);}parts.push_back(std::move(p));}
 if(parts.empty()||parts.size()>16)throw std::runtime_error("unsupported cap parts");return parts;
}
inline void AddTriangles(const std::vector<HeadwearFit::V>& vertices,const std::vector<uint32_t>& indices,std::vector<HeadwearFit::C::Triangle>& tris,HeadwearFit::C::Aabb& bounds){for(auto v:vertices)bounds.Expand(v);for(size_t i=0;i+2<indices.size();i+=3){HeadwearFit::C::Triangle t;if(HeadwearFit::C::MakeTriangle(vertices[indices[i]],vertices[indices[i+1]],vertices[indices[i+2]],t))tris.push_back(t);}}
}
