[EndoForge](../../README.md) / Native verification

# A two-site contact check in C++20

Two nearby indenters share a symmetric surface compliance. Each indenter can
be open or closed, so there are four possible active sets. The
[standalone C++ solver](two_site.cpp) enumerates the possibilities. The
[NumPy solver](../mechanics/contact.py) instead alternates projected sweeps
over all sites. Comparison of the two checks the contact update independently
of the iteration scheme.

For step duration $h$ and retardation time $T$, define $b=h/(T+h)$. With
material compliance $C$, probe compliance $c$, probe travel $d$ and previous
displacement $u$, the new displacement is $(1-b)u+bCf$. The gap is the new
displacement plus $cf-d$. Each component of the normal force and gap is
nonnegative, and their product vanishes.

## Build and compare

Run from the repository root in a Visual Studio x64 Developer PowerShell.

```powershell
cl /nologo /std:c++20 /EHsc /O2 colon/native/two_site.cpp /Fe:two_site.exe
python -m colon.validation.native_check ./two_site.exe
```

With a C++20 compiler on Linux or macOS, use the equivalent commands.

```sh
c++ -std=c++20 -O2 colon/native/two_site.cpp -o two_site
python -m colon.validation.native_check ./two_site
```

The [driver](../validation/native_check.py) constructs the two-site compliance
with the public patch builder. It feeds that identical matrix and a prescribed
motion to both solvers. The comparison checks every force, displacement and
gap with an absolute tolerance of $5\times10^{-10}$ in N or mm. It also
requires all four active sets to occur.

| Rate | States | Largest force difference | Largest displacement difference |
|---:|---:|---:|---:|
| 240 Hz | 241 | 1.21 × 10⁻¹² N | 9.87 × 10⁻¹³ mm |
| 480 Hz | 481 | 1.87 × 10⁻¹² N | 9.93 × 10⁻¹³ mm |
| 960 Hz | 961 | 3.19 × 10⁻¹² N | 9.92 × 10⁻¹³ mm |

These are observed Windows x64 results with MSVC, CPython 3.12 and NumPy 2.3.5.
The check isolates the algebraic normal contact step. The two solvers share
their input compliance, so this test cannot establish that the material
parameters are biologically correct.
