#pragma once

#include "../Physics/XPBDElastic.h"
#include <Eigen/SparseCore>
#include <memory>

namespace phase11reference {

using Positions = phase10::Positions;

struct Evaluation {
    // Position-form momentum residual, in kg*m (force multiplied by h^2).
    // Fixed rows instead contain x-rest in metres and have identity Jacobian.
    Eigen::VectorXd residual;
    Eigen::SparseMatrix<double> jacobian;
};

struct CoupledContact {
    std::array<int, 3> ids{};
    phase10::Vec3 bary = phase10::Vec3::Zero();
    phase10::Vec3 impulse = phase10::Vec3::Zero(); // World position impulse, kg*m.
    phase10::Vec3 residual = phase10::Vec3::Zero(); // World natural-map residual, m.
    Eigen::Matrix3d positionDerivative = Eigen::Matrix3d::Zero(); // dR/d(world point), dimensionless.
    Eigen::Matrix3d impulseDerivative = Eigen::Matrix3d::Zero(); // dR/d(world impulse), 1/kg.
};

struct CoupledCorrection {
    Positions positions; // Nodal dx, m; fixed-node increments are exactly zero.
    Positions impulses; // One world dq, kg*m, per supplied contact.
    double linearRelativeResidual = 0.; // Residual of the regularized linear solve.
    double regularizationInverseKg = 0.;
    double unregularizedLinearRelativeResidual = 0.; // Original coupled J*delta+R.
};

// An independent evaluation of the Phase10 polar-corotated material law and
// its exact differential. This class does not call ElasticBlock, its metric,
// its strain/rotation routines, or its projection implementation.
//
// The old material strain and old bed lengths are frozen by begin(). A call to
// solveCorrection performs one unconstrained Newton correction for a supplied
// nodal contact load; contact iteration and globalization belong to the caller.
// This validates a numerical target, not biological material accuracy or the
// different QR/Rayleigh law used by the production SOFA FEM mode.
class CorotatedReference {
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Evaluation evaluateImpl(const Positions& x, bool withJacobian) const;

public:
    explicit CorotatedReference(phase10::ElasticModel model);
    ~CorotatedReference();
    CorotatedReference(CorotatedReference&&) noexcept;
    CorotatedReference& operator=(CorotatedReference&&) noexcept;
    CorotatedReference(const CorotatedReference&) = delete;
    CorotatedReference& operator=(const CorotatedReference&) = delete;

    void begin(double h, const Positions& old, const Positions& velocities);
    Evaluation evaluate(const Positions& x) const;
    // Identical residual arithmetic to evaluate(), without polar derivatives,
    // local Jacobian columns, sparse assembly or a matrix factorization.
    Eigen::VectorXd residualOnly(const Positions& x) const;

    // nodalPositionImpulse = J^T*lambda_position, in kg*m. It must be
    // assembled directly from the current contact multipliers and stencils.
    // Fixed-row impulses are ignored. Returns dx, never an updated position.
    // Uses SparseLU because the Kelvin history tangent can be nonsymmetric.
    Positions solveCorrection(const Positions& x,
                              const Positions& nodalPositionImpulse) const;

    // Solve [materialJac, -J^T; contactPosJac*J, contactImpulseJac]
    // against the independent bulk residual minus J^T*q and the supplied
    // contact residual. Stencils and world-coordinate contact derivatives are
    // frozen by the caller for this correction. No off-diagonal contact-q
    // blocks are invented, and no contact law is evaluated in this class.
    //
    // Optional diagonalRegularization (1/kg) changes ONLY the Newton system's
    // contact-q diagonal. Original residuals have no added compliance. Both
    // regularized and original linear residuals are returned. Default zero
    // has no automatic fallback; singular systems throw for explicit caller
    // rejection/regularization and logging. Fixed rows solve dx=0.
    CoupledCorrection solveCoupledCorrection(const Positions& x,
        const std::vector<CoupledContact>& contacts, double diagonalRegularization = 0.) const;
};

} // namespace phase11reference
