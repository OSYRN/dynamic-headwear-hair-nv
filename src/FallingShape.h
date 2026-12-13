#pragma once
#include "PortCore.h"
namespace HairPort {
// Extra travel is reserved for loose hanging ends, never the scalp/crown band.
inline float FallingWeight(M::Vec3 rest,const A::VertexBinding& bind){
 if(bind.pinWeight>=.999f||bind.influenceCount==0)return 0;
 const float hang=std::clamp((-rest.z-2.f)/12.f,0.f,1.f);
 return hang*hang*(3.f-2.f*hang)*(1-std::clamp(bind.pinWeight,0.f,1.f));
}
inline float FallingAmount(float previous,float airflow,float dt){
 if(!std::isfinite(previous)||!std::isfinite(airflow)||!std::isfinite(dt)||dt<=0)return 0;
 const float target=std::clamp(airflow/450.f,0.f,1.f);
 const float tau=target>previous?.05f:.30f;
 const float next=previous+(target-previous)*(1-std::exp(-std::min(dt,.05f)/tau));
 return next<.0001f?0:std::clamp(next,0.f,1.f);
}
inline float FallingLimit(float ordinary,float extra,float amount,float weight){return ordinary+extra*amount*weight;}
inline bool DeformFalling(const M::Vec3& rest,const A::VertexBinding& bind,
 const std::vector<P::SegmentTransform>& segments,const std::vector<uint32_t>& offsets,
 float ordinary,float extra,float amount,float weight,M::Vec3 up,M::Vec3& out){
 const float limit=FallingLimit(ordinary,extra,amount,weight);
 if(limit<=ordinary)return Deform(rest,bind,segments,offsets,ordinary,out);
 if(!Finite(up)||up.LengthSq()<.99f||up.LengthSq()>1.01f)return false;
 if(!Deform(rest,bind,segments,offsets,limit,out))return false;
 const auto delta=out-rest;const float vertical=delta.Dot(up);
 if(vertical<=0){out=rest+M::ClampLength(delta,ordinary);return Finite(out);}
 const auto lateral=M::ClampLength(delta-up*vertical,ordinary);
 out=rest+M::ClampLength(lateral+up*std::clamp(vertical,-ordinary,limit),limit);
 return Finite(out);
}
}
