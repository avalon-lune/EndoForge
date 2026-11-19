#pragma once
#include <array>

namespace phase10::packed {
// These plain-data types form the boundary of the AVX-only translation unit.
// The solver, SOFA and their Eigen objects keep their original compilation ABI.
using Displacement = std::array<double,3>;
using Matrix = double[3][3][4];
struct alignas(32) TetBlock {
    int ids[4][4];
    double gradient[4][3][4];
    double volume[4];
    Matrix previousStrain;
    Matrix rotation;
};
struct alignas(32) ForceBlock {
    double impulses[4][3][4];
};
struct Parameters { double twiceMu, lame, dampingOverH, barrier, minusHSquared; };
// A set bit denotes a lane requiring the established scalar polar/SVD path.
unsigned history(TetBlock& block,const Displacement* displacements,bool reuseRotation);
unsigned force(TetBlock& block,const Displacement* displacements,const Parameters& p,ForceBlock& output);
}
