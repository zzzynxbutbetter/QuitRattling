# GearShuffle (planned)

- **Triggers:** moving, turning, jumping, landing, crouching, leaning (Uneducated Shooter).
- **Varies by:** worn gear (none / cloth / leather / combat / metal / power armor, plus backpack) and
  movement speed.
- **Worn gear** comes from armor keywords and weight, read on equip change and cached per actor.
- **Verify** what the vanilla armor footstep sets already layer in, so gear noise isn't doubled.

## Logic to port from GunsAreHeavy

| GunsAreHeavy | Use here |
|---|---|
| `JumpImpulse`, `CrouchLower`, `LeanPositioning` | How jump, crouch and lean state are detected |
| `LookInertia`, `MovementScaling` | Turn rate and movement speed |
| `WeightScaling` | Worn weight |
