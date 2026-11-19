#include "CorotatedReference.h"

#include <Eigen/Geometry>
#include <Eigen/LU>
#include <Eigen/SVD>
#include <Eigen/SparseLU>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace phase11reference {
namespace {
using Mat = Eigen::Matrix3d;
using Vec = Eigen::Vector3d;
constexpr double CompressionOnset = .38;
constexpr double CompressionBulkMultiplier = 8.;

struct PolarState {
    Mat rotation;
    Mat stretch;
    Mat axes;
    Vec signedSingularValues;
};

// SVD is deliberately independent of ElasticBlock's bounded polar iteration.
// With an inverted F, use the closest proper rotation, matching its SVD
// fallback. The proper-polar derivative need not exist at repeated signed
// stretches whose sum is zero; fail explicitly at that nondifferentiability.
PolarState polar(const Mat& f) {
    Eigen::JacobiSVD<Mat> svd(f, Eigen::ComputeFullU | Eigen::ComputeFullV);
    Mat left = svd.matrixU();
    Vec signedValues = svd.singularValues();
    if ((left * svd.matrixV().transpose()).determinant() < 0.) {
        left.col(2) *= -1.;
        signedValues[2] *= -1.;
    }
    PolarState out;
    out.rotation = left * svd.matrixV().transpose();
    out.axes = svd.matrixV();
    out.signedSingularValues = signedValues;
    const Mat local = out.rotation.transpose() * f;
    out.stretch = .5 * (local + local.transpose());
    return out;
}

Mat rotationDifferential(const PolarState& p, const Mat& df) {
    const Mat local = p.axes.transpose() * p.rotation.transpose() * df * p.axes;
    Mat omega = Mat::Zero();
    const double scale = std::max(1e-15, p.signedSingularValues.cwiseAbs().maxCoeff());
    for (int i = 0; i < 3; ++i) {
        for (int j = i + 1; j < 3; ++j) {
            const double denominator = p.signedSingularValues[i] + p.signedSingularValues[j];
            if (std::abs(denominator) <= 1e-12 * scale)
                throw std::runtime_error("Reference proper-polar derivative is singular");
            omega(i, j) = (local(i, j) - local(j, i)) / denominator;
            omega(j, i) = -omega(i, j);
        }
    }
    return p.axes * omega * p.axes.transpose();
}

Mat cofactor(const Mat& f) {
    Mat out;
    out.col(0) = f.col(1).cross(f.col(2));
    out.col(1) = f.col(2).cross(f.col(0));
    out.col(2) = f.col(0).cross(f.col(1));
    return out;
}

Mat cofactorDifferential(const Mat& f, const Mat& df) {
    Mat out;
    out.col(0) = df.col(1).cross(f.col(2)) + f.col(1).cross(df.col(2));
    out.col(1) = df.col(2).cross(f.col(0)) + f.col(2).cross(df.col(0));
    out.col(2) = df.col(0).cross(f.col(1)) + f.col(0).cross(df.col(1));
    return out;
}

void checkPositions(const Positions& positions, std::size_t count, const char* what) {
    if (positions.size() != count) throw std::invalid_argument(what);
    for (const auto& p : positions)
        if (!p.allFinite()) throw std::invalid_argument(what);
}
} // namespace

struct CorotatedReference::Impl {
    struct Element {
        std::array<int, 4> ids;
        std::array<Vec, 4> gradients;
        Mat restInverse;
        Mat previousStrain = Mat::Zero();
        double volume;
    };

    phase10::ElasticModel model;
    std::vector<Element> elements;
    std::vector<bool> fixed;
    std::vector<double> restBedLengths;
    std::vector<double> previousBedLengths;
    Positions target;
    double mu = 0., lame = 0., compressionModulus = 0., h = 0.;
    bool begun = false;

    explicit Impl(phase10::ElasticModel input) : model(std::move(input)) {
        const std::size_t count = model.rest.size();
        if (count == 0 || model.masses.size() != count)
            throw std::invalid_argument("Invalid reference node/mass count");
        checkPositions(model.rest, count, "Invalid reference rest positions");
        if (!(model.young > 0.) || !std::isfinite(model.young) ||
            !(model.poisson > -1. && model.poisson < .5) ||
            !std::isfinite(model.massDamping) || model.massDamping < 0. ||
            !std::isfinite(model.strainDamping) || model.strainDamping < 0.)
            throw std::invalid_argument("Invalid reference material/damping parameters");
        for (const double mass : model.masses)
            if (!(mass > 0.) || !std::isfinite(mass))
                throw std::invalid_argument("Invalid reference nodal mass");

        mu = model.young / (2. * (1. + model.poisson));
        lame = model.young * model.poisson / ((1. + model.poisson) * (1. - 2. * model.poisson));
        compressionModulus = CompressionBulkMultiplier * (lame + 2. * mu / 3.);
        fixed.assign(count, false);
        for (const int id : model.fixed) {
            if (id < 0 || std::size_t(id) >= count)
                throw std::invalid_argument("Invalid reference fixed node");
            fixed[std::size_t(id)] = true;
        }
        elements.reserve(model.tets.size());
        for (const auto& ids : model.tets) {
            for (const int id : ids)
                if (id < 0 || std::size_t(id) >= count)
                    throw std::invalid_argument("Invalid reference tetrahedron node");
            Mat restEdges;
            for (int k = 0; k < 3; ++k)
                restEdges.col(k) = model.rest[ids[k + 1]] - model.rest[ids[0]];
            const double volume = std::abs(restEdges.determinant()) / 6.;
            if (!(volume > 1e-19))
                throw std::invalid_argument("Degenerate reference tetrahedron");
            Element element;
            element.ids = ids;
            element.restInverse = restEdges.inverse();
            element.volume = volume;
            element.gradients[0].setZero();
            for (int k = 1; k < 4; ++k) {
                element.gradients[k] = element.restInverse.row(k - 1).transpose();
                element.gradients[0] -= element.gradients[k];
            }
            elements.push_back(std::move(element));
        }
        for (const auto& bed : model.bed) {
            if (bed.node < 0 || std::size_t(bed.node) >= count || !bed.anchor.allFinite() ||
                !std::isfinite(bed.stiffness) || bed.stiffness < 0. ||
                !std::isfinite(bed.damping) || bed.damping < 0.)
                throw std::invalid_argument("Invalid reference bed attachment");
            restBedLengths.push_back((model.rest[bed.node] - bed.anchor).norm());
        }
        previousBedLengths = restBedLengths;
    }

    static Mat deformation(const Element& element, const Positions& x) {
        Mat edges;
        for (int k = 0; k < 3; ++k)
            edges.col(k) = x[element.ids[k + 1]] - x[element.ids[0]];
        return edges * element.restInverse;
    }

    Mat elasticity(const Mat& strain) const {
        return 2. * mu * strain + lame * strain.trace() * Mat::Identity();
    }
};

CorotatedReference::CorotatedReference(phase10::ElasticModel model)
    : impl_(std::make_unique<Impl>(std::move(model))) {}
CorotatedReference::~CorotatedReference() = default;
CorotatedReference::CorotatedReference(CorotatedReference&&) noexcept = default;
CorotatedReference& CorotatedReference::operator=(CorotatedReference&&) noexcept = default;

void CorotatedReference::begin(double h, const Positions& old, const Positions& velocities) {
    auto& p = *impl_;
    if (!(h > 0.) || !std::isfinite(h)) throw std::invalid_argument("Invalid reference timestep");
    checkPositions(old, p.model.rest.size(), "Invalid reference old positions");
    checkPositions(velocities, p.model.rest.size(), "Invalid reference old velocities");
    p.begun = false;
    p.h = h;
    p.target.resize(old.size());
    for (std::size_t i = 0; i < old.size(); ++i)
        p.target[i] = p.fixed[i] ? p.model.rest[i]
            : old[i] + (h / (1. + h * p.model.massDamping)) * velocities[i];
    for (auto& element : p.elements)
        element.previousStrain = polar(Impl::deformation(element, old)).stretch - Mat::Identity();
    for (std::size_t k = 0; k < p.model.bed.size(); ++k)
        p.previousBedLengths[k] = (old[p.model.bed[k].node] - p.model.bed[k].anchor).norm();
    p.begun = true;
}

Evaluation CorotatedReference::evaluate(const Positions& x) const {
    return evaluateImpl(x, true);
}

Eigen::VectorXd CorotatedReference::residualOnly(const Positions& x) const {
    return evaluateImpl(x, false).residual;
}

Evaluation CorotatedReference::evaluateImpl(const Positions& x, bool withJacobian) const {
    const auto& p = *impl_;
    if (!p.begun) throw std::logic_error("Reference begin() must precede evaluate()");
    checkPositions(x, p.model.rest.size(), "Invalid reference evaluation positions");
    const int dimensions = 3 * int(x.size());
    const double h2 = p.h * p.h;
    const double strainScale = 1. + p.model.strainDamping / p.h;
    Evaluation out;
    out.residual = Eigen::VectorXd::Zero(dimensions);
    std::vector<Eigen::Triplet<double>> entries;
    if (withJacobian)
        entries.reserve(3 * x.size() + 144 * p.elements.size() + 9 * p.model.bed.size());
    auto addBlock = [&](int rowNode, int columnNode, const Mat& block) {
        if (!withJacobian || p.fixed[rowNode]) return;
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b)
                entries.emplace_back(3 * rowNode + a, 3 * columnNode + b, block(a, b));
    };

    for (std::size_t i = 0; i < x.size(); ++i) {
        const double mass = p.model.masses[i] * (1. + p.h * p.model.massDamping);
        out.residual.segment<3>(3 * i) = mass * (x[i] - p.target[i]);
        if (withJacobian) addBlock(int(i), int(i), mass * Mat::Identity());
    }

    for (const auto& element : p.elements) {
        const Mat f = Impl::deformation(element, x);
        const PolarState polarState = polar(f);
        const Mat strain = polarState.stretch - Mat::Identity();
        const Mat dampedStrain = strainScale * strain
            - (p.model.strainDamping / p.h) * element.previousStrain;
        const Mat stress = p.elasticity(dampedStrain);
        Mat piola = polarState.rotation * stress;
        const double determinant = f.determinant();
        const Mat cof = cofactor(f);
        const bool compressed = determinant < CompressionOnset;
        if (compressed)
            piola += p.compressionModulus * (determinant - CompressionOnset) * cof;
        const double weight = h2 * element.volume;
        for (int i = 0; i < 4; ++i)
            out.residual.segment<3>(3 * element.ids[i]) += weight * piola * element.gradients[i];

        if (withJacobian) {
            // Twelve exact local columns: rotation, material, Kelvin-history
            // and compression differentials all contribute. No symmetry is
            // imposed. residualOnly() skips this entire block.
            std::array<Mat, 4> localBlocks;
            for (int j = 0; j < 4; ++j) {
                for (auto& block : localBlocks) block.setZero();
                for (int axis = 0; axis < 3; ++axis) {
                    Mat df = Mat::Zero();
                    df.row(axis) = element.gradients[j].transpose();
                    const Mat omega = rotationDifferential(polarState, df);
                    const Mat local = polarState.rotation.transpose() * df - omega * polarState.stretch;
                    const Mat de = .5 * (local + local.transpose());
                    Mat dp = polarState.rotation * (omega * stress + strainScale * p.elasticity(de));
                    if (compressed) {
                        const double dj = (cof.array() * df.array()).sum();
                        dp += p.compressionModulus * (dj * cof
                            + (determinant - CompressionOnset) * cofactorDifferential(f, df));
                    }
                    for (int i = 0; i < 4; ++i)
                        localBlocks[i].col(axis) = weight * dp * element.gradients[i];
                }
                for (int i = 0; i < 4; ++i) addBlock(element.ids[i], element.ids[j], localBlocks[i]);
            }
        }
    }

    for (std::size_t k = 0; k < p.model.bed.size(); ++k) {
        const auto& bed = p.model.bed[k];
        const Vec offset = x[bed.node] - bed.anchor;
        const double length = offset.norm();
        // Match the material target's zero-length branch exactly.
        if (length <= 1e-12) continue;
        const Vec direction = offset / length;
        const double elasticWeight = h2 * bed.stiffness;
        const double dampingWeight = p.h * bed.damping;
        const double radial = elasticWeight * (length - p.restBedLengths[k])
            + dampingWeight * (length - p.previousBedLengths[k]);
        out.residual.segment<3>(3 * bed.node) += radial * direction;
        if (withJacobian) {
            const Mat normal = direction * direction.transpose();
            const Mat tangent = (elasticWeight + dampingWeight) * normal
                + (radial / length) * (Mat::Identity() - normal);
            addBlock(bed.node, bed.node, tangent);
        }
    }

    for (std::size_t i = 0; i < x.size(); ++i) {
        if (!p.fixed[i]) continue;
        out.residual.segment<3>(3 * i) = x[i] - p.model.rest[i];
        if (withJacobian)
            for (int axis = 0; axis < 3; ++axis)
                entries.emplace_back(3 * int(i) + axis, 3 * int(i) + axis, 1.);
    }
    if (!out.residual.allFinite()) throw std::runtime_error("Nonfinite reference residual");
    if (withJacobian) {
        out.jacobian.resize(dimensions, dimensions);
        out.jacobian.setFromTriplets(entries.begin(), entries.end());
        out.jacobian.makeCompressed();
        for (int k = 0; k < out.jacobian.nonZeros(); ++k)
            if (!std::isfinite(out.jacobian.valuePtr()[k]))
                throw std::runtime_error("Nonfinite reference Jacobian");
    }
    return out;
}

Positions CorotatedReference::solveCorrection(const Positions& x,
                                             const Positions& nodalPositionImpulse) const {
    const auto& p = *impl_;
    checkPositions(nodalPositionImpulse, p.model.rest.size(), "Invalid reference nodal position impulse");
    const Evaluation evaluation = evaluate(x);
    Eigen::VectorXd rhs = -evaluation.residual;
    for (std::size_t i = 0; i < x.size(); ++i)
        if (!p.fixed[i]) rhs.segment<3>(3 * i) += nodalPositionImpulse[i];
    Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
    solver.compute(evaluation.jacobian);
    if (solver.info() != Eigen::Success)
        throw std::runtime_error("Reference Jacobian SparseLU factorization failed");
    const Eigen::VectorXd dx = solver.solve(rhs);
    if (solver.info() != Eigen::Success || !dx.allFinite())
        throw std::runtime_error("Reference Jacobian SparseLU solve failed");
    const double relativeError = (evaluation.jacobian * dx - rhs).norm()
        / std::max(1e-30, rhs.norm());
    if (!std::isfinite(relativeError) || relativeError > 1e-7)
        throw std::runtime_error("Reference Newton linear residual is too large");
    Positions correction(x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        correction[i] = dx.segment<3>(3 * i);
    return correction;
}

CoupledCorrection CorotatedReference::solveCoupledCorrection(const Positions& x,
    const std::vector<CoupledContact>& contacts, double diagonalRegularization) const {
    const auto& p = *impl_;
    if (!std::isfinite(diagonalRegularization) || diagonalRegularization < 0.)
        throw std::invalid_argument("Invalid coupled reference diagonal regularization");
    const std::size_t maximumBlocks = std::size_t(std::numeric_limits<int>::max() / 3);
    if (x.size() > maximumBlocks || contacts.size() > maximumBlocks - x.size())
        throw std::invalid_argument("Coupled reference system exceeds index range");
    const Evaluation evaluation = evaluate(x);
    const int nodeDimensions = 3 * int(x.size());
    const int dimensions = nodeDimensions + 3 * int(contacts.size());
    Eigen::VectorXd residual = Eigen::VectorXd::Zero(dimensions);
    residual.head(nodeDimensions) = evaluation.residual;
    std::vector<Eigen::Triplet<double>> entries;
    entries.reserve(std::size_t(evaluation.jacobian.nonZeros()) + 45 * contacts.size());
    for (int column = 0; column < evaluation.jacobian.outerSize(); ++column)
        for (Eigen::SparseMatrix<double>::InnerIterator item(evaluation.jacobian, column); item; ++item)
            entries.emplace_back(int(item.row()), int(item.col()), item.value());

    for (std::size_t contactIndex = 0; contactIndex < contacts.size(); ++contactIndex) {
        const auto& contact = contacts[contactIndex];
        if (!contact.bary.allFinite() || !contact.impulse.allFinite() || !contact.residual.allFinite()
            || !contact.positionDerivative.allFinite() || !contact.impulseDerivative.allFinite())
            throw std::invalid_argument("Nonfinite coupled reference contact data");
        const int contactOffset = nodeDimensions + 3 * int(contactIndex);
        residual.segment<3>(contactOffset) = contact.residual;
        for (int k = 0; k < 3; ++k) {
            const int node = contact.ids[k];
            if (node < 0 || std::size_t(node) >= x.size())
                throw std::invalid_argument("Invalid coupled reference contact node");
            const double weight = contact.bary[k];
            if (weight == 0.) continue;
            if (!p.fixed[node]) {
                residual.segment<3>(3 * node) -= weight * contact.impulse;
                for (int axis = 0; axis < 3; ++axis)
                    entries.emplace_back(3 * node + axis, contactOffset + axis, -weight);
            }
            // Fixed-node columns may stay: their identity material rows enforce
            // zero dx. Repeated stencil nodes accumulate through triplets.
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    entries.emplace_back(contactOffset + row, 3 * node + column,
                        weight * contact.positionDerivative(row, column));
        }
        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 3; ++column)
                entries.emplace_back(contactOffset + row, contactOffset + column,
                    contact.impulseDerivative(row, column));
    }
    // The coupled problem uses projected fixed-node increments. The caller
    // already holds these nodes at their prescribed position; contact loads
    // do not enter those rows and they solve dx=0 rather than a reaction.
    for (std::size_t node = 0; node < x.size(); ++node)
        if (p.fixed[node]) residual.segment<3>(3 * node).setZero();
    if (!residual.allFinite()) throw std::runtime_error("Nonfinite coupled reference residual");
    Eigen::SparseMatrix<double> originalJacobian(dimensions, dimensions);
    originalJacobian.setFromTriplets(entries.begin(), entries.end());
    originalJacobian.makeCompressed();
    for (int k = 0; k < originalJacobian.nonZeros(); ++k)
        if (!std::isfinite(originalJacobian.valuePtr()[k]))
            throw std::runtime_error("Nonfinite coupled reference Jacobian");

    Eigen::SparseMatrix<double> solveJacobian = originalJacobian;
    if (diagonalRegularization > 0.) {
        for (int row = nodeDimensions; row < dimensions; ++row) {
            solveJacobian.coeffRef(row, row) += diagonalRegularization;
            if (!std::isfinite(solveJacobian.coeff(row, row)))
                throw std::runtime_error("Nonfinite coupled reference regularized diagonal");
        }
        solveJacobian.makeCompressed();
    }
    Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
    solver.compute(solveJacobian);
    if (solver.info() != Eigen::Success)
        throw std::runtime_error("Coupled reference SparseLU factorization failed; no fallback applied");
    Eigen::VectorXd correction = solver.solve(-residual);
    if (solver.info() != Eigen::Success || !correction.allFinite())
        throw std::runtime_error("Coupled reference SparseLU solve failed");
    for (std::size_t node = 0; node < x.size(); ++node)
        if (p.fixed[node]) correction.segment<3>(3 * node).setZero();
    const double denominator = std::max(1e-30, residual.norm());
    CoupledCorrection result;
    result.linearRelativeResidual = (solveJacobian * correction + residual).norm() / denominator;
    result.regularizationInverseKg = diagonalRegularization;
    result.unregularizedLinearRelativeResidual = (originalJacobian * correction + residual).norm() / denominator;
    if (!std::isfinite(result.linearRelativeResidual) || result.linearRelativeResidual > 1e-7)
        throw std::runtime_error("Coupled reference regularized linear residual is too large");
    if (!std::isfinite(result.unregularizedLinearRelativeResidual))
        throw std::runtime_error("Nonfinite original coupled reference linear residual");
    result.positions.resize(x.size());
    result.impulses.resize(contacts.size());
    for (std::size_t node = 0; node < x.size(); ++node)
        result.positions[node] = correction.segment<3>(3 * node);
    for (std::size_t contact = 0; contact < contacts.size(); ++contact)
        result.impulses[contact] = correction.segment<3>(nodeDimensions + 3 * contact);
    return result;
}

} // namespace phase11reference
