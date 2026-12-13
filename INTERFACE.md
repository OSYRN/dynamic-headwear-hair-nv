# Optional physics interface

Headwear fitting lives in `DynamicHeadwearHairNV.dll`. Physics lives in `TTWPlayerHairPrototype.dll`. Each has its own INI and works without the other.

`DHHNV_GetInterface(1)` supplies the fixed-layout x86 ABI in `src/HeadwearAPI.h`. Calls are synchronous on the game thread. No C++ containers or allocations cross the boundary.

Headwear owns its fitted static baseline, original engine pointer, covered-vertex pins and visibility snapshot. Physics can acquire one lease, copy that baseline to its own simulation buffer and pin covered vertices. It restores the fitted baseline pointer before returning the lease.

Before cap removal, save loading or player 3D replacement, headwear revokes the lease synchronously. Physics detaches and returns it before the baseline can be freed. A refused detach keeps the baseline alive and suspends fitting. Unversioned or mismatched interfaces are rejected. Original source arrays remain untouched.

Without an interface-aware physics build, fitting still works, but covered hair has no dynamic simulation. Existing physics builds see retained/shared data and skip it safely.
