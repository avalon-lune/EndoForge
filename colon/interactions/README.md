# Jaw contact and guarded replay

These offline calculations accept solved contact data. They have no hardware interface. The limits below belong to a simulation experiment and have no clinical calibration.

## Friction at a material point

[JawHistory](friction.py) accepts every contact in a time interval together. A pair is identified by material sample and jaw number, so reordering the input list has no effect on the history. Jaw numbers are 0 and 1.

For unit normal $n$, the tangent projector is $P=I-nn^T$. The trial extension is $P(e_{old}+\Delta x)$, where $\Delta x$ is the relative motion of tissue with respect to the jaw. Projection onto a disk of radius $\mu F_n C_t$ gives the new extension $e$. The tangential force is $-e/C_t$ and the excess extension becomes sliding. Stored energy is $\lVert e\rVert^2/(2C_t)$.

```python
from colon.interactions.friction import JawContact, JawHistory

history = JawHistory(mu=0.5, compliance_mm_n=0.1)
touch = JawContact(sample=4, jaw=0, normal=(0, 0, 1),
                   force_n=0.1, motion_mm=(0.007, 0, 0))
loaded = history.step(0, [touch])
print(loaded.force_n, loaded.slip_mm)
released = history.step(1, [])
print(released.loss_nmm)
```

Here the tangential force saturates at 0.05 N, the extension reaches 0.005 mm and sliding accounts for 0.002 mm. A missing pair, zero normal force or skipped time index clears the preload. The loss includes energy released by a disappearing contact. The reported work uses the negative of tangential force dotted with relative motion.

## One guarded grasp

[ReplayGuard](guard.py) checks five consecutive phases at 480 Hz. For proposed step $k$, call `allow(k, phase, previous)` with the observation from step $k-1$. The first proposal takes `None`. Only an accepted proposal can advance the simulation. Call `finish(last)` once with the final observation. The first refusal sets `reason` and blocks further proposals.

| Phase | Selected checks |
| --- | --- |
| `close` | Accumulate 24 consecutive observations with both inner reactions ≥ 0.06 N, total ≥ 0.16 N and full opening ≤ 10°. Limit axial retreat before loading. |
| `pull` | Require the full preload interval. Cumulative mean tangential travel must stay within 0.60 mm. |
| `hold` | Limit cumulative travel in this phase to 0.12 mm. The weaker inner reaction must remain ≥ 0.04 N once the grip is established and until release. |
| `release` | Once opposition is lost, allow residual load on only one consistent side, up to 0.025 N for at most 120 steps. |
| `withdraw` | Require 24 consecutive unloaded measurements with positive gap before withdrawal. Reject further contact. |

For each `Observation`, supply the total and inner-face normal loads of each jaw separately. Compute `slide_mm` by averaging the lengths of relative tangential steps with normal force as the weight. That measurement includes elastic motion. The irreversible part returned by `JawHistory` is a different quantity.

The [tests](../tests/test_mechanics_interactions.py) exercise an accepted sequence, 23-step near misses, loss of contact, jaw switching and late observations.

## Research correspondence

The tangential projection is derived from the material contact law in `guard72/guard72.cpp`. Here the normal force and relative motion are prescribed and the jaw correction is evaluated independently. The production solver also updates contact mobility and actuator motion in a coupled iteration.

The replay checks implement a single grasp from the criteria in `guard_policy72/policy72.py`. Callers supply the phase and axial increment directly. The implementation omits the full trajectory schedule, tissue identification, one-sided probing, command geometry, path planning and collision detection. A rejection can prevent the next simulated step. It cannot reverse a completed observation.
