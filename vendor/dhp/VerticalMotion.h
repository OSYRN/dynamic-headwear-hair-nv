#pragma once
#include "MathTypes.h"
#include <algorithm>
#include <cmath>

// OSYRN, 2026-12-13. Bounded world-vertical additions to hasaryo's solver.
// GPL-3.0-or-later with the exceptions and original notices in this directory.
namespace DynamicHairPhysics::Physics {
struct VerticalMotion {
 Math::Vec3 extraInertiaHead{}, extraDragHead{};
 float activity=0, speed=0, drag=0;
};
inline float VerticalActivity(float speed) noexcept {
 if(!std::isfinite(speed))return 0;
 const float u=std::clamp((std::abs(speed)-60.f)/80.f,0.f,1.f);
 return u*u*(3.f-2.f*u);
}
inline VerticalMotion MakeVerticalMotion(float rawZ,float smoothZ,float previousZ,float deltaZ,
 const Math::Mat3& worldToHead,float jumpResponse,float fallingResponse,float inertiaScale,float maxNodeSpeed) noexcept {
 VerticalMotion out;
 if(!std::isfinite(rawZ)||!std::isfinite(smoothZ)||!std::isfinite(previousZ)||!std::isfinite(deltaZ))return out;
 out.speed=std::abs(smoothZ);
 out.activity=VerticalActivity(std::max({std::abs(rawZ),std::abs(smoothZ),std::abs(previousZ)}));
 jumpResponse=std::isfinite(jumpResponse)?std::clamp(jumpResponse,0.f,3.f):1.f;
 fallingResponse=std::isfinite(fallingResponse)?std::clamp(fallingResponse,0.f,2.f):0.f;
 inertiaScale=std::isfinite(inertiaScale)?std::clamp(inertiaScale,0.f,1.5f):0.f;
 maxNodeSpeed=std::isfinite(maxNodeSpeed)?std::clamp(maxNodeSpeed,0.f,1000.f):0.f;
 const float kick=std::clamp(-deltaZ*inertiaScale*(jumpResponse-1.f)*out.activity,
                            -maxNodeSpeed*.35f,maxNodeSpeed*.35f);
 out.extraInertiaHead=worldToHead.MulVec({0,0,kick});
 // Extra airflow opposes vertical travel. The deadband suppresses small vertical motions;
 // the cap handles long drops without increasing simulation or vertex limits.
 const float speed=std::min(out.speed,2000.f);
 // Descent only: stronger upward airflow, with takeoff drag left at its old strength.
 out.drag=smoothZ<0?std::min((.50f*speed+.003f*speed*speed)*fallingResponse*VerticalActivity(speed),900.f):0;
 out.extraDragHead=worldToHead.MulVec({0,0,out.drag});
 return out;
}
}
