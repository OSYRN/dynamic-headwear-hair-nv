# Headwear fitting notices

Fitting logic in `src/HeadwearFit.h` is adapted from hasaryo's DynamicHelmetHair 1.3.8 `HairSolver.cpp` / `EvaluateVertexPush`.

- Source: https://github.com/hasaryo/DynamicHelmetHair
- Revision: 96148b3b6e56789ff909e05219f1b9c818be34fb
- Copyright (C) 2026 hasaryo; GPL-3.0-or-later with the included upstream exceptions.
- Changes by OSYRN, 2026-12-13: bounded player-only New Vegas cap fitting, full-hair visibility ownership, covered-vertex pins and an optional versioned interface to the independent New Vegas hair-physics plugin.
- The 0.1.1 test adds full-height rim sampling, continuous angle lookup, a quintic taper measured at the hat opening, graded motion holds, transactional fitting of up to eight hair parts and a cache tied to headwear rather than weapons or backpacks.
- The 0.1.3 adaptation selects the actual equipped male/female headwear model through the New Vegas biped data, without a headwear FormID or hairstyle list. It replaces fixed frame delays with resource checks, preserves fitting across hidden parent states, and checks hair-subtree replacement.

The existing `vendor/dhp/DhhCompatCore.*` contains earlier DHH 1.3.4 compatibility math from DynamicHairPhysics. The new code reuses its BVH and rim helpers. Original notices remain in `vendor/dhp`.

Skyrim engine hooks, SKSE and CommonLibSSE-NG are not used by the New Vegas plugin. The headwear, head, hairstyles and their textures are read at runtime and are not included.
