#include "CorotatedReference.h"

#include <Eigen/Geometry>
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using Vec = Eigen::Vector3d;
using Mat = Eigen::Matrix3d;
using Positions = phase10::Positions;
using Model = phase10::ElasticModel;
using Reference = phase11reference::CorotatedReference;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

phase11reference::Evaluation evaluateChecked(const Reference& reference, const Positions& x) {
    auto evaluated = reference.evaluate(x);
    const auto residual = reference.residualOnly(x);
    require(residual.size() == evaluated.residual.size()
        && (residual.array() == evaluated.residual.array()).all(),
        "residualOnly must exactly match evaluate().residual component by component");
    return evaluated;
}

void close(double actual, double expected, double relative, double absolute,
           const std::string& label) {
    require(std::isfinite(actual) && std::abs(actual - expected)
        <= absolute + relative * std::abs(expected), label);
}

Eigen::VectorXd flatten(const Positions& x) {
    Eigen::VectorXd out(3 * x.size());
    for (std::size_t i = 0; i < x.size(); ++i) out.segment<3>(3 * i) = x[i];
    return out;
}

Positions zero(std::size_t count) { return Positions(count, Vec::Zero()); }

Model base() {
    Model model;
    model.young = 25000.;
    model.poisson = .35;
    model.massDamping = 8.;
    model.strainDamping = .015;
    return model;
}

Model tetrahedron(double length = .01) {
    Model model = base();
    model.rest = {Vec::Zero(), Vec(length, 0., 0.), Vec(0., length, 0.), Vec(0., 0., length)};
    model.tets = {{0, 1, 2, 3}};
    const double volume = length * length * length / 6.;
    model.masses.assign(4, 1000. * volume / 4.);
    return model;
}

Positions affine(const Positions& rest, const Mat& f, const Vec& translation) {
    Positions x(rest.size());
    for (std::size_t i = 0; i < rest.size(); ++i) x[i] = f * rest[i] + translation;
    return x;
}

Mat rotation(double radians, const Vec& axis) {
    return Eigen::AngleAxisd(radians, axis.normalized()).toRotationMatrix();
}

Eigen::VectorXd inertial(const Model& model, double h, const Positions& old,
                         const Positions& velocity, const Positions& x) {
    Eigen::VectorXd result(3 * x.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        // This is the direct momentum equation, without using the reference's
        // predictor or any of its evaluation helpers.
        result.segment<3>(3 * i) = model.masses[i]
            * ((1. + h * model.massDamping) * (x[i] - old[i]) - h * velocity[i]);
    }
    return result;
}

void restAndAnalyticTangent() {
    const Model model = tetrahedron();
    const double h = .01;
    Reference reference(model);
    reference.begin(h, model.rest, zero(4));
    const auto evaluated = evaluateChecked(reference, model.rest);
    require(evaluated.residual.cwiseAbs().maxCoeff() < 1e-18, "Rest residual must vanish");
    const double mu = model.young / (2. * (1. + model.poisson));
    const double lame = model.young * model.poisson / ((1. + model.poisson) * (1. - 2. * model.poisson));
    const double length = .01;
    const double volume = length * length * length / 6.;
    const std::array<Vec, 4> gradients{Vec(-1., -1., -1.) / length,
        Vec(1., 0., 0.) / length, Vec(0., 1., 0.) / length, Vec(0., 0., 1.) / length};
    Eigen::MatrixXd expected = Eigen::MatrixXd::Zero(12, 12);
    for (int i = 0; i < 4; ++i) {
        expected.block<3, 3>(3 * i, 3 * i)
            += model.masses[i] * (1. + h * model.massDamping) * Mat::Identity();
        for (int j = 0; j < 4; ++j) {
            const Vec& a = gradients[i];
            const Vec& b = gradients[j];
            const Mat stiffness = mu * a.dot(b) * Mat::Identity()
                + mu * b * a.transpose() + lame * a * b.transpose();
            expected.block<3, 3>(3 * i, 3 * j) += h * (h + model.strainDamping) * volume * stiffness;
        }
    }
    const Eigen::MatrixXd actual = evaluated.jacobian;
    const double relativeError = (actual - expected).cwiseAbs().maxCoeff() / expected.cwiseAbs().maxCoeff();
    require(relativeError < 2e-13, "Rest Jacobian differs from independent isotropic linear FEM tangent");
    std::cout << "PASS rest_and_analytic_tangent relative_error=" << relativeError << '\n';
}

void uniaxialSIForce() {
    Model model = tetrahedron();
    model.massDamping = model.strainDamping = 0.;
    const double h = .01, strain = .1, length = .01;
    Mat f = Mat::Identity();
    f(0, 0) += strain;
    f(1, 1) -= model.poisson * strain;
    f(2, 2) -= model.poisson * strain;
    const Positions x = affine(model.rest, f, Vec::Zero());
    Reference reference(model);
    reference.begin(h, model.rest, zero(4));
    const auto evaluated = evaluateChecked(reference, x);
    const Eigen::VectorXd forceForm = (evaluated.residual - inertial(model, h, model.rest, zero(4), x)) / (h * h);
    // The stress is sigma_xx=E*epsilon, sigma_yy=sigma_zz=0. This right
    // tetrahedron's node at +x has integrated area L^2/6 in that direction.
    const double expectedNewtons = model.young * strain * length * length / 6.;
    close(forceForm[3], expectedNewtons, 2e-12, 1e-14, "Uniaxial SI nodal force is incorrect");
    close(forceForm[0], -expectedNewtons, 2e-12, 1e-14, "Uniaxial opposite nodal force is incorrect");
    for (int i = 0; i < 12; ++i)
        if (i != 0 && i != 3) close(forceForm[i], 0., 0., 1e-13, "Unexpected lateral stress in uniaxial test");
    std::cout << "PASS uniaxial_si_force expected_n=" << expectedNewtons << " measured_n=" << forceForm[3] << '\n';
}

void rigidRotationHasNoMaterialForce() {
    const Model model = tetrahedron();
    const double h = .006;
    const Positions old = affine(model.rest, rotation(.31, Vec(.2, -.3, 1.)), Vec(.001, -.002, .0005));
    const Positions x = affine(model.rest, rotation(1.04, Vec(.7, .3, -.1)), Vec(.003, .001, -.001));
    const Positions velocity = zero(4);
    Reference reference(model);
    reference.begin(h, old, velocity);
    const auto evaluated = evaluateChecked(reference, x);
    const double materialForce = ((evaluated.residual - inertial(model, h, old, velocity, x)) / (h * h)).norm();
    require(materialForce < 1e-11, "Rigid rotation generated corotated material/Kelvin force");
    std::cout << "PASS rigid_rotation_no_material_force force_norm_n=" << materialForce << '\n';
}

void massDampingAndFixedCorrection() {
    Model model = base();
    model.rest = {Vec::Zero(), Vec(.01, 0., 0.)};
    model.masses = {.001, .002};
    model.fixed = {0};
    const double h = .01;
    const Positions old = {model.rest[0], Vec(.012, .001, 0.)};
    const Positions velocity = {Vec::Zero(), Vec(.1, -.02, .003)};
    const Positions x = {Vec(.001, -.002, .003), Vec(.014, .0012, .0005)};
    const Positions impulse = {Vec(4., 3., 2.), Vec(.0002, -.0001, .0003)};
    Reference reference(model);
    reference.begin(h, old, velocity);
    const auto evaluated = evaluateChecked(reference, x);
    const Positions correction = reference.solveCorrection(x, impulse);
    require((correction[0] + x[0] - model.rest[0]).norm() < 1e-15,
        "Fixed correction must restore rest and ignore fixed impulses");
    const Vec expected = old[1] + h * velocity[1] / (1. + h * model.massDamping) - x[1]
        + impulse[1] / (model.masses[1] * (1. + h * model.massDamping));
    require((correction[1] - expected).norm() < 1e-13, "Mass-damping correction is incorrect");
    const Eigen::MatrixXd jacobian = evaluated.jacobian;
    require((jacobian.topRows(3) - Eigen::MatrixXd::Identity(3, 6)).norm() < 1e-15,
        "Fixed Jacobian rows must be identity");
    std::cout << "PASS mass_damping_and_fixed_correction\n";
}

void bedAnalyticDistanceDamping() {
    Model model = base();
    model.rest = {Vec(.02, 0., 0.)};
    model.masses = {.0002};
    model.bed = {{0, Vec::Zero(), 8., .3}};
    const double h = .006;
    const Positions old = {Vec(.021, 0., 0.)}, velocity = {Vec(.003, 0., 0.)}, x = {Vec(.023, 0., 0.)};
    Reference reference(model);
    reference.begin(h, old, velocity);
    const auto evaluated = evaluateChecked(reference, x);
    const double radial = h * h * 8. * (.023 - .02) + h * .3 * (.023 - .021);
    const Eigen::VectorXd material = evaluated.residual - inertial(model, h, old, velocity, x);
    close(material[0], radial, 2e-13, 1e-18, "Distance spring/damper residual is incorrect");
    const double mass = model.masses[0] * (1. + h * model.massDamping);
    close(evaluated.jacobian.coeff(0, 0), mass + h * h * 8. + h * .3,
        2e-13, 1e-18, "Longitudinal bed tangent is incorrect");
    close(evaluated.jacobian.coeff(1, 1), mass + radial / .023,
        2e-13, 1e-18, "Transverse bed geometric tangent is incorrect");
    std::cout << "PASS bed_analytic_distance_damping radial_position_impulse=" << radial << '\n';
}

Model skewTetrahedron() {
    Model model = base();
    model.rest = {Vec(.004, -.003, .002), Vec(.017, -.001, .003),
        Vec(.006, .009, .001), Vec(.003, .002, .013)};
    model.tets = {{0, 1, 2, 3}};
    model.masses = {.00004, .00005, .000045, .000055};
    model.bed = {{1, model.rest[1] + Vec(-.002, -.003, -.001), 6., .2},
        {2, model.rest[2] + Vec(.001, -.002, -.001), 4., .12}};
    return model;
}

void finiteDifferenceTangent(const std::string& label, bool compressed, bool fixed) {
    Model model = skewTetrahedron();
    if (fixed) model.fixed = {0};
    Mat oldLocal;
    oldLocal << 1.06, .08, -.03, .02, .95, .04, -.01, .03, 1.02;
    Mat local;
    if (compressed) local << .51, .07, -.02, .01, .62, .03, -.01, .02, .69;
    else local << 1.11, .13, -.04, .03, .87, .06, -.02, .04, 1.04;
    const Positions old = affine(model.rest,
        rotation(.24, Vec(.2, -.3, 1.)) * oldLocal, Vec(.001, -.002, .0005));
    const Positions x = affine(model.rest,
        rotation(.82, Vec(.7, .3, -.1)) * local, Vec(.002, -.001, .003));
    const Positions velocity = {Vec(.01, -.02, .003), Vec(-.02, .005, .001),
        Vec(.003, -.004, .002), Vec(-.001, .002, -.005)};
    constexpr double h = .004;
    Reference reference(model);
    reference.begin(h, old, velocity);
    const auto evaluated = evaluateChecked(reference, x);
    const Eigen::MatrixXd jacobian = evaluated.jacobian;
    const double scale = jacobian.cwiseAbs().maxCoeff();
    double length = 0.;
    for (const auto& p : model.rest) length = std::max(length, (p - model.rest[0]).norm());
    std::array<double, 2> errors{};
    for (int refinement = 0; refinement < 2; ++refinement) {
        const double epsilon = length * (refinement == 0 ? 1e-6 : 1e-7);
        Eigen::MatrixXd numeric(12, 12);
        for (int column = 0; column < 12; ++column) {
            Positions plus = x, minus = x;
            plus[column / 3][column % 3] += epsilon;
            minus[column / 3][column % 3] -= epsilon;
            numeric.col(column) = (evaluateChecked(reference, plus).residual - evaluateChecked(reference, minus).residual) / (2. * epsilon);
        }
        errors[refinement] = (numeric - jacobian).cwiseAbs().maxCoeff() / scale;
        require(errors[refinement] < 3e-6, label + ": exact tangent failed central finite differences");
    }
    // The same reference state is reused by all perturbations. This also checks
    // that evaluation does not update the frozen old strain or old bed length.
    require((evaluateChecked(reference, x).residual - evaluated.residual).norm() == 0.,
        label + ": evaluate mutated frozen history");
    const double asymmetry = (jacobian - jacobian.transpose()).norm() / jacobian.norm();
    std::cout << "PASS " << label << " fd_coarse=" << errors[0] << " fd_fine=" << errors[1]
              << " tangent_relative_asymmetry=" << asymmetry << '\n';

    Positions impulse = zero(4);
    impulse[1] = Vec(1e-7, -2e-8, 3e-8);
    impulse[2] = Vec(-1e-8, 4e-8, -2e-8);
    if (fixed) impulse[0] = Vec(1., 2., 3.);
    const Positions correction = reference.solveCorrection(x, impulse);
    Eigen::VectorXd rhs = flatten(impulse) - evaluated.residual;
    if (fixed) rhs.head<3>() = -evaluated.residual.head<3>();
    const double linearError = (jacobian * flatten(correction) - rhs).norm() / std::max(1e-30, rhs.norm());
    require(linearError < 1e-10, label + ": SparseLU correction failed original nonsymmetric system");
    std::cout << "PASS " << label << "_sparse_lu linear_relative_residual=" << linearError << '\n';

    // This comparison is only a same-target consistency check. The analytic SI
    // cases and finite differences above do not call the production evaluator.
    // In particular, matching norms cannot independently validate a force law.
    phase10::ElasticBlock production(model);
    Positions predicted;
    production.begin(h, old, velocity, predicted);
    const auto balance = production.balance(x, impulse);
    double squareForce = 0., maximumForce = 0.;
    int freeNodes = 0;
    for (int node = 0; node < 4; ++node) {
        if (fixed && node == 0) continue;
        const double force = rhs.segment<3>(3 * node).norm() / (h * h);
        squareForce += force * force;
        maximumForce = std::max(maximumForce, force);
        ++freeNodes;
    }
    const double rmsForce = std::sqrt(squareForce / freeNodes);
    close(balance.forceRmsN, rmsForce, 2e-7, 1e-11,
        label + ": production/reference RMS residual targets differ");
    close(balance.forceMaximumN, maximumForce, 2e-7, 1e-11,
        label + ": production/reference maximum residual targets differ");
    std::cout << "PASS " << label << "_same_target_balance reference_rms_n=" << rmsForce
              << " production_rms_n=" << balance.forceRmsN
              << " reference_max_n=" << maximumForce << " production_max_n=" << balance.forceMaximumN << '\n';
}

void nonlinearCorrectionConverges() {
    Model model = tetrahedron();
    const double h = .003;
    Reference reference(model);
    reference.begin(h, model.rest, zero(4));
    Mat f;
    f << 1.08, .04, -.01, .02, .94, .03, -.01, .02, 1.05;
    Positions x = affine(model.rest, rotation(.12, Vec(.4, .3, 1.)) * f, Vec(.0003, -.0002, .0001));
    const Positions impulse = zero(4);
    const double initial = evaluateChecked(reference, x).residual.norm();
    int accepted = 0;
    for (int iteration = 0; iteration < 12; ++iteration) {
        const double before = evaluateChecked(reference, x).residual.norm();
        if (before <= initial * 1e-10) break;
        const Positions dx = reference.solveCorrection(x, impulse);
        bool improved = false;
        for (double fraction = 1.; fraction >= 1. / 128.; fraction *= .5) {
            Positions trial = x;
            for (std::size_t i = 0; i < x.size(); ++i) trial[i] += fraction * dx[i];
            if (evaluateChecked(reference, trial).residual.norm() < before) {
                x = std::move(trial);
                improved = true;
                ++accepted;
                break;
            }
        }
        require(improved, "Nonlinear reference correction could not decrease original residual");
    }
    const double ratio = evaluateChecked(reference, x).residual.norm() / initial;
    require(ratio < 1e-9, "Nonlinear reference correction did not converge to rest equilibrium");
    require((flatten(x) - flatten(model.rest)).cwiseAbs().maxCoeff() < 1e-9,
        "Nonlinear reference equilibrium has unexpected displacement");
    std::cout << "PASS nonlinear_correction_converges accepted_steps=" << accepted
              << " residual_ratio=" << ratio << '\n';
}

void coupledSingleMassRigidConstraint() {
    Model model = base();
    model.rest = {Vec::Zero()};
    model.masses = {.0002};
    const double h = .005;
    const Positions velocity = {Vec(.01, -.005, .002)};
    const Positions x = {Vec(.0002, .0003, -.0001)};
    const Vec target(.001, -.0004, .0002);
    const Vec oldImpulse(1e-7, -2e-7, 3e-7);
    Reference reference(model);
    reference.begin(h, model.rest, velocity);
    phase11reference::CoupledContact contact;
    contact.ids = {0, 0, 0};
    contact.bary = Vec(1., 0., 0.);
    contact.impulse = oldImpulse;
    // A rigid prescribed point has x-target=0, independent of reaction.
    // This deliberately uses a simple analytical holonomic constraint,
    // rather than another implementation of the production Coulomb map.
    contact.residual = x[0] - target;
    contact.positionDerivative = Mat::Identity();
    const auto correction = reference.solveCoupledCorrection(x, {contact});
    require(correction.positions.size() == 1 && correction.impulses.size() == 1,
        "Coupled single-mass correction has incorrect dimensions");
    require((x[0] + correction.positions[0] - target).norm() < 1e-15,
        "Coupled rigid point constraint did not reach its analytical target");
    // Direct backward-Euler momentum: q=m*((1+h*a)*(target-old)-h*v).
    const Vec expectedImpulse = model.masses[0]
        * ((1. + h * model.massDamping) * target - h * velocity[0]);
    const Vec actualImpulse = oldImpulse + correction.impulses[0];
    require((actualImpulse - expectedImpulse).norm() < 1e-18,
        "Coupled reaction differs from analytical damped point-mass momentum");
    require(correction.regularizationInverseKg == 0., "Default coupled solve added regularization");
    require(correction.linearRelativeResidual < 1e-11
        && correction.unregularizedLinearRelativeResidual < 1e-11,
        "Coupled point-mass linear residual is too large");
    std::cout << "PASS coupled_single_mass_rigid_constraint reaction_n="
              << (actualImpulse / (h * h)).transpose()
              << " linear_relative_residual=" << correction.linearRelativeResidual << '\n';
}

void coupledFixedTetAnalyticReaction() {
    Model model = tetrahedron();
    model.fixed = {0, 2, 3};
    const double h = .004, length = .01, strain = .04, freeWeight = .5;
    Reference reference(model);
    reference.begin(h, model.rest, zero(4));
    const Positions x = model.rest;
    const Vec targetFree = Vec(length * (1. + strain), 0., 0.);
    const Vec targetPoint = freeWeight * targetFree + .25 * model.rest[0] + .25 * model.rest[2];
    const Vec initialPoint = freeWeight * x[1] + .25 * x[0] + .25 * x[2];
    phase11reference::CoupledContact contact;
    contact.ids = {1, 0, 2};
    contact.bary = Vec(freeWeight, .25, .25);
    contact.impulse = Vec(1e-8, -2e-8, 3e-8);
    contact.residual = initialPoint - targetPoint;
    contact.positionDerivative = Mat::Identity();
    const auto correction = reference.solveCoupledCorrection(x, {contact});
    for (const int fixed : model.fixed)
        require(correction.positions[fixed].isZero(0.), "Coupled fixed-node increment must be exactly zero");
    require((x[1] + correction.positions[1] - targetFree).norm() < 1e-14,
        "Coupled tetrahedron constraint did not produce the prescribed free-node displacement");
    // F=diag(1+strain,1,1), R=I. Constrained lateral strain gives the known
    // longitudinal modulus lambda+2*mu, not the free-contraction Young modulus.
    // The old strain is zero, so Kelvin stress multiplies it by 1+beta/h.
    const double mu = model.young / (2. * (1. + model.poisson));
    const double lame = model.young * model.poisson / ((1. + model.poisson) * (1. - 2. * model.poisson));
    const double volume = length * length * length / 6.;
    const double stress = (1. + model.strainDamping / h) * (lame + 2. * mu) * strain;
    const double nodeImpulse = model.masses[1] * (1. + h * model.massDamping) * length * strain
        + h * h * volume * stress / length;
    const Vec expectedContactImpulse(nodeImpulse / freeWeight, 0., 0.);
    const Vec actualContactImpulse = contact.impulse + correction.impulses[0];
    require((actualContactImpulse - expectedContactImpulse).norm() < 2e-12 * expectedContactImpulse.norm(),
        "Coupled tetrahedron reaction differs from the analytical constrained-strain/Kelvin response");
    require(correction.linearRelativeResidual < 1e-10,
        "Coupled fixed-tetrahedron linear residual is too large");
    std::cout << "PASS coupled_fixed_tet_analytic_reaction expected_contact_force_n="
              << expectedContactImpulse[0] / (h * h)
              << " measured_contact_force_n=" << actualContactImpulse[0] / (h * h) << '\n';
}

void coupledRedundantConstraintsExplicitRegularization() {
    Model model = base();
    model.rest = {Vec::Zero()};
    model.masses = {.0002};
    const double h = .005, regularization = 1e-8;
    const Positions x = model.rest;
    const Vec target(.001, -.0004, .0002);
    Reference reference(model);
    reference.begin(h, model.rest, zero(1));
    phase11reference::CoupledContact contact;
    contact.ids = {0, 0, 0};
    contact.bary = Vec(1., 0., 0.);
    contact.residual = -target;
    contact.positionDerivative = Mat::Identity();
    const std::vector<phase11reference::CoupledContact> contacts{contact, contact};
    bool singularRejected = false;
    try {
        (void)reference.solveCoupledCorrection(x, contacts);
    } catch (const std::runtime_error&) {
        singularRejected = true;
    }
    require(singularRejected, "Duplicate rigid constraints must not receive an automatic singular-system fallback");
    const auto correction = reference.solveCoupledCorrection(x, contacts, regularization);
    const Vec totalImpulse = correction.impulses[0] + correction.impulses[1];
    const Vec expectedTotalImpulse = model.masses[0] * (1. + h * model.massDamping) * target;
    require(totalImpulse.allFinite() && correction.positions[0].allFinite(),
        "Explicitly regularized redundant solve must be finite");
    require((totalImpulse - expectedTotalImpulse).norm() < 1e-8 * expectedTotalImpulse.norm() + 1e-18,
        "Regularized redundant constraints changed the analytical resultant excessively");
    require((correction.positions[0] - target).norm() < 1e-12,
        "Regularized duplicate-constraint displacement is unexpectedly far from target");
    require(correction.regularizationInverseKg == regularization
        && correction.linearRelativeResidual < 1e-8,
        "Explicit regularization or regularized linear residual was not reported correctly");
    const double originalResidual = std::sqrt(
        (model.masses[0] * (1. + h * model.massDamping) * correction.positions[0] - totalImpulse).squaredNorm()
        + 2. * (correction.positions[0] - target).squaredNorm()) / (std::sqrt(2.) * target.norm());
    close(correction.unregularizedLinearRelativeResidual, originalResidual, 1e-5, 1e-15,
        "Reported original linear residual silently includes regularization/compliance");
    std::cout << "PASS coupled_redundant_constraints_explicit_regularization inverse_kg=" << regularization
              << " regularized_linear_residual=" << correction.linearRelativeResidual
              << " original_linear_residual=" << correction.unregularizedLinearRelativeResidual
              << " individual_multipliers_nonunique=true\n";
}

} // namespace

int main() {
    try {
        std::cout << std::setprecision(17);
        restAndAnalyticTangent();
        uniaxialSIForce();
        rigidRotationHasNoMaterialForce();
        massDampingAndFixedCorrection();
        bedAnalyticDistanceDamping();
        finiteDifferenceTangent("rotated_prestrained_kelvin", false, false);
        finiteDifferenceTangent("compressed_rotated_kelvin", true, false);
        finiteDifferenceTangent("fixed_row_rotated_kelvin", false, true);
        nonlinearCorrectionConverges();
        coupledSingleMassRigidConstraint();
        coupledFixedTetAnalyticReaction();
        coupledRedundantConstraintsExplicitRegularization();
        std::cout << "REFERENCE TESTS PASSED\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "REFERENCE TESTS FAILED: " << error.what() << '\n';
        return 1;
    }
}
