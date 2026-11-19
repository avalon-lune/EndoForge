#pragma once

namespace phase11 {
struct SolverSettings {
    bool hybrid = false;
    bool reference = false;
    bool packedMaterial = true;
    int correctionIterations = 3;
    static constexpr double singleContactTolerance=3.5e-7,singlePositionTolerance=7e-7;
    int linearIterations = 0;
    int referenceIterations = 32;
    int minimumSubsteps = 1;
    double positionResidualTolerance = 2e-6;
    double referenceResidualTolerance = 2e-9;
    double contactTolerance = 5e-7;
};
}
