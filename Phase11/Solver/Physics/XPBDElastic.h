#pragma once
#include <Eigen/Core>
#include <memory>
#include <array>
#include <vector>

namespace phase10 {
using Vec3 = Eigen::Vector3d;
using Positions = std::vector<Vec3>;
struct Attachment { int node; Vec3 anchor; double stiffness, damping; };
struct ElasticModel {
    Positions rest;
    std::vector<double> masses;
    std::vector<int> fixed;
    std::vector<std::array<int,4>> tets;
    std::vector<Attachment> bed;
    double young, poisson, massDamping, strainDamping;
};
// A single material block for compliant positional strain constraints. Solve
// the coupled multipliers in primal space, retaining the same contact mobility.
class ElasticBlock {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit ElasticBlock(ElasticModel model);
    ~ElasticBlock();
    const double* mobility(double h);
    void prepareMetric(double h);
    void prepareNominalContactColumns(double h);
    const double* contactColumns(int node);
    void enableRotationReuse();
    void enablePackedMaterial();
    static bool packedMaterialAvailable();
    void begin(double h,const Positions& old,const Positions& velocities,Positions& predicted);
    void project(Positions& positions,const Positions& externalCorrections);
    // The contact contribution is assembled directly from J^T lambda in kg*m.
    // Diagnostics are evaluated against the full nonlinear material residual.
    struct Balance {
        double maximumCorrectionM = 0;
        double forceRmsN = 0;
        double forceMaximumN = 0;
    };
    Balance balance(const Positions& positions,const Positions& nodalPositionImpulse,
                    Positions* restDisplacement=nullptr);
    Positions correction(const Positions& positions,const Positions& nodalPositionImpulse,int iterations);
    // Apply the unchanged reference mobility to an independently assembled
    // negative momentum residual. Fixed rows always remain zero.
    Positions precondition(const Eigen::VectorXd& negativeResidual) const;
};
}
