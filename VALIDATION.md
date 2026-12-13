# 0.1.3 headwear fitting check

The fitter uses the current hair and worn headwear geometry. There is no hairstyle or headwear FormID list. The player-only build discovers the head, hair, headband and hat slots and selects the equipped model.

## Focused live check

Two styles from each requested group fitted under the Pre-War Baseball Cap:

| Source | Styles | Actual full-hair vertex counts |
| --- | --- | --- |
| Mannequin Races | Kayle, Shaine | 17,627; 9,241 |
| Megaton Hairs | Ponytail Out Of Fashion, Sky244 | 2,208; 10,186 |
| Character Kit Remake | Frazzled, Seductress | 10,049; 7,345 |
| Original vanilla meshes | Frazzled, Seductress | 835; 704 |

The full hair was visible, the fitted buffer was active and the cap was equipped in every check. Mesh counts were verified against the source assets. Eight unedited in-game screenshots were saved separately. Shaine still showed clothing/backpack overlap below the hat; these checks do not establish perfect body collision.

## Other checks

- The generic selector also fitted styles under a cowboy hat, Recon beret and combat helmet, including the installed combat-helmet replacement. Simple Hairs was tested separately.
- Three settled cap swaps: 360 hat frames and 90 bare frames, with zero unfitted-hat or stale-fit frames in the display callback probe.
- Twelve rapid cap equips: 96 hat and 96 bare frames, with the same zero counts. A replacement hairstyle with native Hat/NoHat variants was used. The old build produced 267 unfitted frames and an 89-frame maximum run in the settled test.
- These are CPU/display-callback ownership checks, supported by in-game views; they are not a GPU frame capture.
- The same headwear DLL fitted and restored hair with all hair-physics providers disabled. The optional physics interface acquired and returned fitted baselines during the cooperative checks.
- No simulation faults or foreign-buffer warnings were recorded. Original vertex arrays were not edited. The normal plugin list, movement settings and 84 existing manual save files were verified unchanged after the focused test. Private fixture plugins and assets were disabled.
- The unchanged analysis/physics core passed 71 tests. Lease tests passed, including refused-detach retention and multi-part detach-all.
- Earlier geometry checks covered 166 static hairstyles and nine density/volume cases. Covered fitting stayed intact, rim gradients were smoothed, and distant hanging lengths remained unchanged. That collection contained single-part styles; multi-part ownership has unit coverage but limited live coverage.

Fitting ran once per hairstyle/headwear change, taking roughly 2.5–26 ms in the sampled checks. It stayed cached while weapons were drawn or holstered. This does not measure total frame time.

SMP hair, wigs and NPCs are outside this build's scope. Other headwear and unusually bulky hair still need broader testing. Matching source and license notices accompany the candidate; game assets, saves, private test drivers and logs are excluded.
