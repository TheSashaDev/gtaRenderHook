# SA integration contract

## Translation and root motion

There is exactly one translation owner per ped tick:

1. The selected motion-matching frame supplies root velocity in character space.
2. Transform that velocity by the ped's current world rotation and pass it to the movement owner as the `CPed` move speed/input. The MM layer must not directly teleport the physical position.
3. Strip database root translation from the rendered pose (or subtract the root displacement before writing the animation hierarchy). Keep only pose-relative/root rotation data in the animation pose.
4. Vanilla collision, ground resolution, gravity, penetration correction, and physical position remain authoritative. The movement/physics step may alter the final world position; feed the resulting velocity/pose back into the next feature query.
5. Never apply both selected-frame root translation and `CPed` movement for the same tick.

If the integration intentionally chooses vanilla movement as owner, use the selected clip only for pose and do not apply MM root velocity. If MM owns locomotion, disable or blend it out whenever gameplay movement is not under MM control.

## States that disable MM locomotion

Disable MM root motion and pose replacement for at least:

- vehicle entry, driving, passenger, and vehicle-exit states;
- ragdoll/dead/physics-controlled states;
- cutscenes and cinematic/scripted camera sequences;
- swimming and water-specific movement;
- jumping, falling, landing, and other airborne states unless a dedicated airborne database exists;
- scripted tasks, animations, attack/reaction animations, and any task that owns an animation blend or movement path;
- network correction/replay modes where authoritative external movement is active.

The exact task/state predicates are game integration policy and must be reviewed per mod build.

## Required hooks

- Hook after `CPed::SetMoveAnim` or the equivalent move-animation selection point: collect the current local pose/velocity, choose the matching database frame, and start the inertialized transition.
- Hook the anim-blend update/writeback: apply `Inertializer::UpdateInto` to local rotations/translations after the selected animation pose is evaluated and before the final skeleton matrices are committed. Apply IK after MM pose writeback if IK owns foot placement.
- A direct gta-reversed source declaration/address for `CPed::SetMoveAnim` and the anim-blend update was not verified in this review. Do not ship hard-coded addresses from this document; resolve the exact build-specific symbols in the target gta-reversed checkout and record the commit/build map alongside the hook.

## Bone IDs

`fixed/include/samm/sa_bones.hpp` uses `eBoneTag` IDs from gta-reversed: pelvis 1, left leg 41/42/43/44, right leg 51/52/53/54, matching the existing IK contract. These are BoneTag IDs, not necessarily RenderWare hierarchy array indices.
