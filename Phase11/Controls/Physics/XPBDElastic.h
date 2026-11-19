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
    void begin(double h,const Positions& old,const Positions& velocities,Positions& predicted);
    void project(Positions& positions,const Positions& externalCorrections);
};
}
