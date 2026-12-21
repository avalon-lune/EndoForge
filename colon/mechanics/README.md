# Local contact and supported equilibrium

These independent NumPy implementations isolate the mechanics of a small specimen. All inputs are arrays or scalars. Length is in millimeters, force in newtons and time in seconds. The code converts the supplied Young modulus from kPa to N/mm².

## Indentation experiment

Run from the repository root with Python 3.10 or later and NumPy installed.

```sh
python -m colon.examples.indentation
python -m colon.examples.indentation --thickness 0.8 --hz 960 --csv trial.csv
python -m unittest discover -s colon/tests -p "test_mechanics*.py"
```

A prescribed probe advances 1 mm over 0.25 s, holds for 0.25 s, then retracts to 0.05 mm above the original surface by 0.75 s. The observation continues to 2 s. The default specimen has one central material point, a 20 mm patch radius and 20 cells per axis. Its elastic modulus is 5 kPa, the local retardation time is 0.065 s and the tool compliance is 0.055 mm/N.

| Time (s) | Probe travel (mm) | Normal force (N) | Local displacement (mm) | Recovery amplitude |
| ---: | ---: | ---: | ---: | ---: |
| 0.25 | 1.00 | 0.081228 | 0.995532 | 0.480983 |
| 0.50 | 1.00 | 0.064514 | 0.996452 | 0.530982 |
| 0.75 | −0.05 | 0 | 0.085192 | 0.141464 |
| 1.00 | −0.05 | 0 | 0.001933 | 0.051341 |

The probe force decreases during the hold. At 0.75 s the force has vanished while a small displacement persists. The last column is the dimensionless mixture of two creep states driven by the computed force. It is observed separately from displacement and exerts no feedback on the probe.

The [reference CSV](../examples/indentation_reference.csv) contains nine synthetic checkpoints at 480 Hz. The command prints this selection. Supplying `--csv` writes every interval and the initial state, giving 961 data rows at 480 Hz. The supported rates are 240, 480 and 960 Hz. Varying `--thickness` changes both the normal correction and recovery times.

## How the contact solve works

[contact.py](contact.py) forms the periodic stiffness in Fourier space. Each cube contains six linear tetrahedra sharing a diagonal. Along each three-edge path through the cube, the directional differences of a plane wave give its interpolated gradient. Averaging the gradient products across all paths gives the elastic block at each wave vector. A positive foundation supports uniform motion and a squared discrete Laplacian adds bending stiffness. Inverting each 3 × 3 block and transforming back yields a displacement Green tensor in mm/N.

The local wall correction uses a difference of two anisotropic Gaussians in a material frame. Its spectrum is clipped at zero and its constant coefficient is set to zero. Only this added term has zero mean. Relative thickness $r$ multiplies its compliance by $r^{-1.45}$. The caller supplies a representative thickness, which can be estimated from `thickness_field` at reference coordinates.

The material points use the same tapered quadratic B-spline weights for load transfer and displacement sampling. The resulting normal compliance $D$ is symmetric. For a fixed set of points with a common normal, a step with prescribed inward travel $d$ solves

$$
u_{k+1} = (1-\beta) u_k + \beta D f, \qquad
\beta = \frac{\Delta t}{\tau + \Delta t}.
$$

The compliant gap is $g = u_{k+1} + c f - d$ with tool compliance $c$. Projected Gauss–Seidel sweeps enforce $g \geq 0$, $f \geq 0$ and $g_i f_i=0$ to the requested gap tolerance. An open point can continue to move in response to its neighbors.

```python
from colon.mechanics.contact import build_patch

patch = build_patch([[0, 0, 0], [2, 0, 0]])
state = patch.step([0.05, -0.1], dt_s=1 / 480)
print(state.force_n, state.gap_mm)
```

## Constitutive history and support

[MaxwellAttachment](memory.py) places a spring in series with a dashpot. Recruitment initializes the spring at zero extension. Eliminating the junction by backward Euler gives $k_{eff}=k/(1+\Delta t/\tau)$. The three-component seat map updates the carrier mobility through the Woodbury identity. The loss includes viscous dissipation and the discrete spring contribution. The unit tests check work against stored energy and loss.

[WallRecovery](memory.py) advances fast and slow Kelvin branches with thickness exponents 0.65 and 1.2. The loading rate increases with positive drive minus state. The unloaded branches follow exponential decay. The indentation experiment uses $F/(F+0.049\,\mathrm{N})$ as the bounded drive.

[support.py](support.py) evaluates Gaussian Ritz fields and their spatial derivatives. It fits nonnegative posterior support forces by adjusting a depth and orientation prior to match the specified load and horizontal centroid. The reaction of each bearing vanishes on separation.

The initial stress calculation minimizes the volume-weighted squared Frobenius norm subject to modal force balance. With basis gradients $G_e$ and volumes $V_e$, the force map is $D(S)=\sum_e V_e G_e S_e$. Its weighted adjoint on symmetric tensors is $D^*(L)_e=\operatorname{sym}(G_e^T L)$. A least-squares solve for the multipliers accommodates redundant modes. An incompatible requested load raises an error. The returned geometric stiffness can have negative eigenvalues.

## Relationship to the research implementation

The paths below identify the mathematical definitions in the research tree. The portable modules have separate interfaces and use only the small inputs supplied by the caller.

| Portable entry point | Research source | Scope |
| --- | --- | --- |
| `build_patch`, `ContactPatch.step` | `Mechanics/local_v40.py`, `Mechanics/local40.h`, `Mechanics/transfer40.h` | Fixed sites with one shared normal |
| `normal_kernel`, `thickness_field` | `Mechanics/V60/coupled.py` | Local normal correction |
| `WallRecovery` | `Mechanics/V60/layer.py` | Two creep histories |
| `MaxwellAttachment` | `Mechanics/V51/memory.h` | Single recruited attachment |
| `ritz_basis` | `Mechanics/v21_material.py` | User-defined window centers and widths |
| `balance_bed`, `prestress`, `bearing_force` | `Mechanics/Gravity70/model.py`, `Mechanics/Gravity70/gravity.h` | Static force balance and one bearing pair |

The experiment excludes moving collision geometry, bulk inertia, full anatomical registration and the downstream fold solve. Its numerical checks apply to these kernels and synthetic inputs. [Jaw friction and replay checks](../interactions/README.md) can be tested separately.
