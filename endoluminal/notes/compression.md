# How does compression rate change the response of a layered coupon?

Compress a flat synthetic specimen to 40% of its initial thickness. At the same
60% engineering compression, the tenth loading ramp ends at **37.62 kPa**
for 0.01 s⁻¹ and **228.56 kPa** for 1 s⁻¹. The faster ramp gives the material
less time to relax. The radial memory term contributes most strongly near
the end, when individual thickness stretches fall below 0.50.

P1 identifies a sample in the synthetic wall model. The stresses below are
numerical predictions for a bonded slab. They do not establish clinical
limits, measure human tissue, or predict the load on a forceps jaw.

## Run the experiment

From the repository root with Python and NumPy installed, run

```sh
python -m endoluminal.examples.compression
```

| Rate (s⁻¹) | Time per ramp (s) | Stress at 0% (kPa) | Stress at 60% (kPa) | Minimum J on tenth loading |
| ---: | ---: | ---: | ---: | ---: |
| 0.01 | 60 | −1.246458 | 37.621661 | 0.912675 |
| 1 | 0.6 | −2.284683 | 228.562854 | 0.901579 |

The start of the recorded ramp is the end of the ninth unloading ramp.
The specimen has recovered its prescribed mean thickness, but its memory
has yet to relax. The negative stress at zero compression is a tensile
reaction. Keeping its sign makes an accidental history reset easy to spot.

The command checks 241 points per rate. It also prints the lowest local
volume ratio $J$ over **all** steps, including conditioning. Those minima
are 0.911352 and 0.899107, respectively.

Try an intermediate rate and save the computed branch to a new file.

```sh
python -m endoluminal.examples.compression --rate 0.1 --csv compression-0.1.csv
```

This gives about 97.53 kPa at 60% compression. Only 0.01 and 1 s⁻¹ have
reference curves. Other positive rates are exploratory. Use `--csv`
without `--rate` to export both reference-rate simulations.

## Follow one loading step

1. **Prescribe thickness.** Each ramp uses 240 equal steps of 0.0025
   compression. The time increment is that step divided by the strain rate.
   Start from rest, load and unload nine times, then load once more. Count
   each reversal once, with no dwell or memory reset.
2. **Balance the slab.** All eight intervals share the longitudinal and
   circumferential stretches $\lambda_L$ and $\lambda_C$. Each has its own
   radial stretch $\lambda_{R,i}$. For positive compression $e$, the
   reference volume fractions $w_i$ impose
   $\sum_i w_i\lambda_{R,i}=1-e$. Each pair of adjacent intervals shares
   a set of material coefficients, giving four distinct material groups.
   The eight unequal weights come from the local reference volumes.
3. **Update the material.** Each interval combines a compressible elastic
   matrix, a volume penalty, fibers that recruit in tension and time-dependent
   stresses. The volume ratio is $J_i=\lambda_L\lambda_C\lambda_{R,i}$.
   A 23 MPa radial coefficient enters the equations as 23,000 kPa.
4. **Solve equilibrium.** A constrained Newton solve balances zero net
   in-plane tractions and a common radial traction. Its multiplier is
   engineering stress (radial force divided by reference area), positive
   in compression. The flat specimen has no prestress, jaw contact, or
   external supports.

### Elastic response

For each interval, the matrix energy per unit reference volume is

$$
W=\frac{\mu}{2}\left(\sum_a \lambda_a^2-3\right)-\mu\log J
+\frac{K}{2}(J-1)^2+3.2 K\frac{(J-1)^4}{J^2}.
$$

The [material model](../mechanics/coupon.py) differentiates this energy
with respect to each stretch. Each in-plane fiber family adds a stress
$k_a u_a(1+2.6u_a^2)$ with $u_a=\max(\lambda_a-1,0)$. Extra linear
terms activate at higher extensions. The longitudinal terms use a
fixed P1 band weight of 0.6304881614457206.

### How history enters the solve

For the shape history, define $m$ as the mean of the three squared stretches
in the interval and $D_a=(\lambda_a^2-m)/(2\sqrt m)$. Two relaxation arms
track each component of $D$. Their weights are 0.85 and 0.45. The first time
constant varies by interval and the second is 98 s. A Kelvin term uses
0.00045 s times the discrete rate of change of $D$.

Two more histories track the positive parts of $0.50-\lambda_R$ and
$\lambda_L-1.372$, with time constants 0.62 and 0.72 s. The radial term
adds compressive stress proportional to the square of its positive lag
while the interval is below half thickness.

For any such coordinate $q$, the lag $z$ obeys
$\dot z=\dot q-z/\tau$. The solver integrates
a linear ramp in $q$ over each time increment. With $x=\Delta t/\tau$,

$$
z_{n+1}=e^{-x}z_n+\frac{1-e^{-x}}{x}(q_{n+1}-q_n).
$$

Every Newton trial starts from the same previous history. Only the
converged state advances the clock. This integration rule belongs to the
coupon experiment. The example does not replay the full wall dynamics.

## Reproduce the checks

```sh
python -m unittest discover -s endoluminal/tests -p "test_coupon*.py" -v
```

The [example](../examples/compression.py) compares the compression grid
to within 10⁻¹², stress to within 10⁻⁷ kPa and each row's minimum and maximum
$J$ to within 10⁻⁹. These absolute tolerances measure numerical agreement.
The tests also check weighted thickness, the analytical tangent by finite
differences, the pressure units and failure handling.

The solver requires positive finite stretches and volume ratios. At each
step it requires absolute force-balance residuals below 2 × 10⁻⁹ kPa and
a thickness mismatch below 2 × 10⁻⁹. It limits each Newton correction to
a maximum stretch change of 0.04. Failure to converge within 30 iterations
raises an error. The command exits unsuccessfully before exporting a curve
if a solve or a reference check fails.

## Inputs and reuse

- [Layer coefficients](../fixtures/coupon/layers.csv) give the eight volume
  fractions, matrix and fiber coefficients in kPa, and short relaxation
  times in seconds. The solver reads only this table.
- [Reference curves](../fixtures/coupon/reference.csv) retain the P1 radial
  loading branches from the synthetic material tests. The example reads
  these separately after the solve. Exported curves use the same five
  columns. Compression and $J$ are dimensionless.
- For the underlying experimental context, see the
  [material study](https://doi.org/10.1016/j.actbio.2026.09.033).
  The bundled curves come from the simulation.
- See [rights and reuse](../../RIGHTS.md) for the data terms.
