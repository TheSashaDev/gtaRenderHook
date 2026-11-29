# samm hostile review

## Verdict
**Blocked for production integration; accelerated search is ready to push.** The corrected copy now has production FK feature extraction, Holden-compatible 27D features, exact normalized fitting, allocation-free search, regular 16/64 AABBs, BVH conversion, and transition-offset composition. Integration still requires validating the actual SA animation hook addresses and asset-specific retarget/rest-pose data.

## Severity-sorted findings

### Critical — original feature vector was 33D, not Holden's 27D
- **Original:** `include/samm/samm.hpp:28`, `116-141`.
- Original stored 3 components for each trajectory position and direction. Holden's `database.h` stores three 2D ground-plane samples for each: 6+6 dimensions. Total is 27.
- **Fix:** `fixed/include/samm/samm.hpp` uses 27 dimensions and stores ground-plane `(x,y)` in GTA Z-up.

### Critical — original code had no feature extraction
- **Original:** `ClipFrame::feature` was accepted only as a precomputed input; there was no FK, clip-local 20/40/60 clamping, or per-second velocity derivation.
- **Fix:** `ComputeWorldPose`, `ExtractFeatureSample`, `ExtractFeatureSamples`, and `Database::BuildFromClips` now derive root-relative character-space foot positions, foot/hip velocities, and future trajectory samples.
- **Remaining:** production must provide the correct SA skeleton bone indices and decide whether root local translation is represented in `rootTranslation` or the root local-translation slot.

### Critical — normalization could be forgotten and did not match Holden
- **Original:** caller-supplied component stddevs; no database fitting. Holden computes per-dimension means and one average component stddev per feature group, then scales by weight.
- **Fix:** `FeatureConfig::Fit` implements this and `BuildFromClips` always fits before building.

### High — original accelerated search allocated on every query
- **Original:** recursive tree plus `std::priority_queue` in `Database::SearchRange`.
- **Fix:** fixed regular 16-frame and 64-frame AABB arrays, conservative filter-aware bounds, scalar early-outs, and no search-time vector/queue allocation.

### High — original AABB shape differed from Holden
- **Original:** binary recursive AABB tree with one configurable block size.
- **Reference:** Holden uses regular `BOUND_SM_SIZE=16` and `BOUND_LR_SIZE=64` blocks in `database.h`.
- **Fix:** fixed copy follows the regular two-level layout and keeps brute/accelerated indices and costs identical in randomized tests.

### High — original BVH conversion silently preserved wrong convention/units
- **Original:** `BvhToClip` copied CMU Y-up coordinates and source units unchanged.
- **Fix:** explicit `(x,y,z) -> (x,-z,y)` Y-up-to-Z-up conversion and configurable source-unit scale (default `0.01f` for centimetres).

### High — original inertializer was not transition-compositional
- **Original:** `BeginTransition` replaced offsets with direct old-minus-new offsets, losing a still-decaying prior offset.
- **Fix:** transition composes current offset with source pose and destination pose for root and local rotations/translations; shortest-path quaternion log is retained. Continuity is tested during a transition while a prior offset is decaying.
- **Remaining:** Holden's full root transition transforms source/destination poses into world space; callers must pass source/world-space root pose and velocities consistently.

### High — per-frame pose update could allocate
- **Original:** `Pose output = target` and repeated vector resize/copy in `Update`.
- **Fix:** `Inertializer::UpdateInto` reuses retained vectors. SA should use this API after first sizing.

### Medium — skeleton root validation rejected `-1`
- **Original:** `static_cast<size_t>(parents[bone]) >= parents.size()` was evaluated for `-1`, making every valid root invalid.
- **Fix:** parent upper-bound check is guarded by `parents[bone] >= 0`.

### Medium — trajectory controller was constant-velocity prediction
- The controller smooths velocity/facing with the exact spring but predicts future positions by constant velocity. This is a valid runtime approximation but is not a full data-driven trajectory rollout and should be calibrated against the motion database.

### Medium — retarget naming is incomplete
- `CanonicalBoneName` only strips left/right prefixes and does not cover all BVH/SA aliases. `sa_bones.hpp` supplies verified BoneTag IDs, but actual source names and rest-pose alignment remain asset-dependent.

### Medium — root-motion ownership was undocumented
- See `INTEGRATION.md`. Translation must have one owner; applying database root translation and CPed movement together will double-move the ped.

## Reference evidence

- Holden database features, normalization, trajectory clamping, and 16/64 bounds: <https://raw.githubusercontent.com/orangeduck/Motion-Matching/main/database.h>
- Holden exact springs and inertialization transition/update equations: <https://raw.githubusercontent.com/orangeduck/Motion-Matching/main/spring.h>
- SA BoneTag IDs: <https://gta-reversed.github.io/gta-reversed/eBoneTag_8h.html>
