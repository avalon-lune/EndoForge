#include "XPBDElastic.h"
#include "PackedMaterial.h"
#include <windows.h>
#include <Eigen/Dense>
#include <Eigen/SparseCholesky>
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace phase10 {
using Mat = Eigen::Matrix3d;
struct Element {
    std::array<int,4> ids;
    std::array<Vec3,4> gradient;
    double volume;
    Mat previousStrain;
    Mat currentRotation;
};
struct Metric {
    Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>> factor;
    Eigen::MatrixXd inverse;
    std::vector<Eigen::MatrixXd> activeNodeColumns;
    Eigen::SparseMatrix<double> reference;
};
static Mat cofactor(const Mat& f) {
    Mat c;
    c.col(0)=f.col(1).cross(f.col(2));
    c.col(1)=f.col(2).cross(f.col(0));
    c.col(2)=f.col(0).cross(f.col(1));
    return c;
}
static Mat rotation(const Mat& f) {
    Mat r=f;
    for(int k=0;k<8;++k) {
        const Mat cof=cofactor(r);
        const double determinant=r.col(0).dot(cof.col(0));
        if(determinant<1e-9 || !std::isfinite(determinant)) {
            Eigen::JacobiSVD<Mat> svd(f,Eigen::ComputeFullU|Eigen::ComputeFullV);
            Mat u=svd.matrixU();
            if((u*svd.matrixV().transpose()).determinant()<0)u.col(2)*=-1.;
            return u*svd.matrixV().transpose();
        }
        Mat next=.5*(r+cof/determinant);
        double change=(next-r).squaredNorm();
        r=next;
        if(change<1e-17)break;
    }
    return r;
}
struct ElasticBlock::Impl {
    ElasticModel model;
    std::vector<Element> elements;
    std::vector<bool> fixed;
    std::vector<double> bedLengths,previousBedLengths;
    std::map<double,std::unique_ptr<Metric>> metrics;
    Positions target;
    bool reuseRotations=false;
    Positions lastEvaluatedPositions;
    std::vector<packed::TetBlock> packedTets;
    std::vector<packed::Displacement> displacements;
    Eigen::VectorXd rhs;
    double mu,lame,h=0;
    Metric* current=nullptr;
    explicit Impl(ElasticModel m):model(std::move(m)),fixed(model.rest.size(),false) {
        mu=model.young/(2*(1+model.poisson));
        lame=model.young*model.poisson/((1+model.poisson)*(1-2*model.poisson));
        for(int i:model.fixed)fixed.at(i)=true;
        for(const auto& ids:model.tets) {
            Mat reference;
            for(int k=0;k<3;++k)reference.col(k)=model.rest[ids[k+1]]-model.rest[ids[0]];
            Element e{ids,{},std::abs(reference.determinant())/6.,Mat::Zero(),Mat::Identity()};
            if(!(e.volume>1e-19))throw std::runtime_error("Degenerate XPBD tetrahedron");
            Mat gradients=reference.inverse().transpose();
            for(int k=0;k<3;++k)e.gradient[k+1]=gradients.col(k);
            e.gradient[0]=-gradients.rowwise().sum();
            elements.push_back(std::move(e));
        }
        for(const auto& a:model.bed)bedLengths.push_back((model.rest[a.node]-a.anchor).norm());
        previousBedLengths=bedLengths;
    }
    Mat gradient(const Element& e,const Positions& x) const {
        Mat f=Mat::Identity();
        Vec3 u0=x[e.ids[0]]-model.rest[e.ids[0]];
        for(int i=1;i<4;++i)f.noalias()+=(x[e.ids[i]]-model.rest[e.ids[i]]-u0)*e.gradient[i].transpose();
        return f;
    }
    static Mat strain(const Mat& f,const Mat& r) {
        Mat local=r.transpose()*f;
        return .5*(local+local.transpose())-Mat::Identity();
    }
    void gatherDisplacements(const Positions& x) {
        for(size_t i=0;i<x.size();++i)for(int k=0;k<3;++k)
            displacements[i][k]=x[i][k]-model.rest[i][k];
    }
    Metric& metric(double dt) {
        auto& cached=metrics[dt];
        if(cached)return *cached;
        const int n=int(model.rest.size()), dim=3*n;
        std::vector<Eigen::Triplet<double>> triplets;
        triplets.reserve(elements.size()*144);
        auto addBlock=[&](int i,int j,const Mat& block) {
            if(fixed[i]||fixed[j])return;
            for(int a=0;a<3;++a)for(int b=0;b<3;++b)triplets.emplace_back(3*i+a,3*j+b,block(a,b));
        };
        for(int i=0;i<n;++i)for(int a=0;a<3;++a)
            triplets.emplace_back(3*i+a,3*i+a,fixed[i]?1.:model.masses[i]*(1+dt*model.massDamping));
        const double scale=dt*(dt+model.strainDamping);
        for(const auto& e:elements)for(int i=0;i<4;++i)for(int j=0;j<4;++j) {
            const auto& a=e.gradient[i];const auto& b=e.gradient[j];
            Mat block=mu*a.dot(b)*Mat::Identity()+mu*b*a.transpose()+lame*a*b.transpose();
            addBlock(e.ids[i],e.ids[j],scale*e.volume*block);
        }
        for(size_t k=0;k<model.bed.size();++k) {
            const auto& a=model.bed[k];
            Mat direction=Mat::Identity();
            if(bedLengths[k]>1e-12){Vec3 n0=(model.rest[a.node]-a.anchor)/bedLengths[k];direction=n0*n0.transpose();}
            addBlock(a.node,a.node,dt*(dt*a.stiffness+a.damping)*direction);
        }
        Eigen::SparseMatrix<double> a(dim,dim);a.setFromTriplets(triplets.begin(),triplets.end());
        auto built=std::make_unique<Metric>();
        built->reference=std::move(a);
        built->factor.compute(built->reference);
        if(built->factor.info()!=Eigen::Success)throw std::runtime_error("XPBD material metric factorization failed");
        // Only the columns in a contact stencil are needed during a sweep.
        // Compute once per substep size; fixed DOFs must have zero mobility.
        cached=std::move(built);
        return *cached;
    }
};
// This evaluator retains the published strain and damping law. The reference
// implementation in ../Reference independently differentiates the same law.
template<class Implementation>
static void scalarResidual(Implementation& p,Element& e,const Positions& x){
    const double h=p.h;
    const Mat f=p.gradient(e,x),r=rotation(f),s=p.strain(f,r);
    e.currentRotation=r;
    const Mat compliant=s+(p.model.strainDamping/h)*(s-e.previousStrain);
    Mat stress=r*(2*p.mu*compliant+p.lame*compliant.trace()*Mat::Identity());
    const double j=f.determinant();
    if(j<.38)stress+=8.*(p.lame+2.*p.mu/3.)*(j-.38)*cofactor(f);
    const Mat impulse=-h*h*e.volume*stress;
    for(int k=0;k<4;++k)p.rhs.segment<3>(3*e.ids[k]).noalias()+=impulse*e.gradient[k];
}

template<class Implementation>
static double assembleResidual(Implementation& p,const Positions& x) {
    const double h=p.h;
    for(size_t i=0;i<x.size();++i)p.rhs.segment<3>(3*i)=p.model.masses[i]*(1+h*p.model.massDamping)*(p.target[i]-x[i]);
    double maxRotation=0.;
    size_t element=0;
    if(!p.packedTets.empty()){
        p.gatherDisplacements(x);
        const packed::Parameters parameters{2*p.mu,p.lame,p.model.strainDamping/h,
                                            8.*(p.lame+2.*p.mu/3.),-h*h};
        packed::ForceBlock forces;
        for(auto& block:p.packedTets){
            const unsigned fallback=packed::force(block,p.displacements.data(),parameters,forces);
            // Accumulate in the original element, node, then component order.
            // A shared node gets the same succession of element contributions.
            for(int lane=0;lane<4;++lane,++element){
                auto& e=p.elements[element];
                if(fallback & (1u<<lane)){
                    scalarResidual(p,e,x);
                    for(int a=0;a<3;++a)for(int b=0;b<3;++b)block.rotation[a][b][lane]=e.currentRotation(a,b);
                }else{
                    for(int a=0;a<3;++a)for(int b=0;b<3;++b)e.currentRotation(a,b)=block.rotation[a][b][lane];
                    for(int k=0;k<4;++k)for(int axis=0;axis<3;++axis)
                        p.rhs[3*e.ids[k]+axis]+=forces.impulses[k][axis][lane];
                }
                maxRotation=std::max(maxRotation,(e.currentRotation-Mat::Identity()).squaredNorm());
            }
        }
    }
    for(;element<p.elements.size();++element){
        auto& e=p.elements[element];
        scalarResidual(p,e,x);
        maxRotation=std::max(maxRotation,(e.currentRotation-Mat::Identity()).squaredNorm());
    }
    for(size_t k=0;k<p.model.bed.size();++k){
        const auto& a=p.model.bed[k];Vec3 d=x[a.node]-a.anchor;double len=d.norm();
        if(len>1e-12)p.rhs.segment<3>(3*a.node)-=(h*h*a.stiffness*(len-p.bedLengths[k])+h*a.damping*(len-p.previousBedLengths[k]))*d/len;
    }
    for(int i:p.model.fixed)p.rhs.segment<3>(3*i).setZero();
    if(p.reuseRotations)p.lastEvaluatedPositions=x;
    return maxRotation;
}
ElasticBlock::ElasticBlock(ElasticModel m):impl(std::make_unique<Impl>(std::move(m))){}
ElasticBlock::~ElasticBlock()=default;
void ElasticBlock::prepareMetric(double h){impl->metric(h);}
const double* ElasticBlock::mobility(double h){
    auto& p=*impl;
    Metric& m=p.metric(h);
    if(m.inverse.size()==0){
        const auto dim=m.reference.rows();
        m.inverse=m.factor.solve(Eigen::MatrixXd::Identity(dim,dim));
        for(int i:p.model.fixed){m.inverse.middleRows(3*i,3).setZero();m.inverse.middleCols(3*i,3).setZero();}
    }
    return m.inverse.data();
}
const double* ElasticBlock::contactColumns(int node){
    auto& p=*impl;
    auto& m=*p.current;
    if(m.activeNodeColumns.empty())m.activeNodeColumns.resize(p.model.rest.size());
    auto& columns=m.activeNodeColumns.at(node);
    if(columns.size()==0){
        Eigen::MatrixXd basis=Eigen::MatrixXd::Zero(m.reference.rows(),3);
        if(!p.fixed[node])basis.middleRows<3>(3*node).setIdentity();
        columns=m.factor.solve(basis);
        for(int fixed:p.model.fixed)columns.middleRows<3>(3*fixed).setZero();
    }
    return columns.data();
}
void ElasticBlock::prepareNominalContactColumns(double h){
    auto& p=*impl;
    auto* previous=p.current;
    p.current=&p.metric(h);
    // This static metric depends only on the authored material, fixed nodes
    // and time step. Use the same three RHS, factor and arithmetic as a miss
    // in contactColumns; later substep sizes keep their lazy allocation.
    for(int i=0;i<int(p.model.rest.size());++i)contactColumns(i);
    p.current=previous;
}
void ElasticBlock::enableRotationReuse(){impl->reuseRotations=true;}
bool ElasticBlock::packedMaterialAvailable(){
    return IsProcessorFeaturePresent(PF_AVX_INSTRUCTIONS_AVAILABLE)!=0;
}
void ElasticBlock::enablePackedMaterial(){
    auto& p=*impl;
    if(!packedMaterialAvailable())return;
    p.packedTets.resize(p.elements.size()/4);
    p.displacements.resize(p.model.rest.size());
    for(size_t group=0;group<p.packedTets.size();++group){
        auto& block=p.packedTets[group];
        for(int lane=0;lane<4;++lane){
            const auto& e=p.elements[4*group+lane];
            block.volume[lane]=e.volume;
            for(int k=0;k<4;++k){
                block.ids[k][lane]=e.ids[k];
                for(int j=0;j<3;++j)block.gradient[k][j][lane]=e.gradient[k][j];
            }
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)block.rotation[i][j][lane]=e.currentRotation(i,j);
        }
    }
}
void ElasticBlock::begin(double h,const Positions& old,const Positions& v,Positions& predicted) {
    auto& p=*impl;p.h=h;p.current=&p.metric(h);
    p.target.resize(old.size());p.rhs.resize(3*old.size());
    for(size_t i=0;i<old.size();++i)p.target[i]=p.fixed[i]?p.model.rest[i]:old[i]+v[i]*(h/(1+h*p.model.massDamping));
    const bool identical=p.reuseRotations && p.lastEvaluatedPositions.size()==old.size() &&
        std::equal(old.begin(),old.end(),p.lastEvaluatedPositions.begin(),[](const Vec3& a,const Vec3& b){return (a.array()==b.array()).all();});
    // Resets, rejected trials and substep retries may start from a different field.
    // A byte-level change in any finite coordinate forces a fresh polar evaluation.
    size_t element=0;
    if(!p.packedTets.empty()){
        p.gatherDisplacements(old);
        for(auto& block:p.packedTets){
            const unsigned fallback=packed::history(block,p.displacements.data(),identical);
            for(int lane=0;lane<4;++lane,++element){
                auto& e=p.elements[element];
                if(fallback & (1u<<lane)){
                    const Mat f=p.gradient(e,old);
                    e.previousStrain=Impl::strain(f,rotation(f));
                    for(int a=0;a<3;++a)for(int b=0;b<3;++b)block.previousStrain[a][b][lane]=e.previousStrain(a,b);
                }else{
                    for(int a=0;a<3;++a)for(int b=0;b<3;++b)e.previousStrain(a,b)=block.previousStrain[a][b][lane];
                }
            }
        }
    }
    for(;element<p.elements.size();++element){
        auto& e=p.elements[element];
        Mat f=p.gradient(e,old);e.previousStrain=Impl::strain(f,identical?e.currentRotation:rotation(f));
    }
    for(size_t k=0;k<p.model.bed.size();++k){const auto& a=p.model.bed[k];p.previousBedLengths[k]=(old[a.node]-a.anchor).norm();}
    predicted=p.target;
}
void ElasticBlock::project(Positions& x,const Positions& external) {
    auto& p=*impl;const double h=p.h;
    const double maxRotation=assembleResidual(p,x);
    Eigen::VectorXd delta=p.current->factor.solve(p.rhs);
    for(size_t i=0;i<x.size();++i)delta.segment<3>(3*i)+=external[i];
    // At a stationary point, do not amplify floating-point polar-decomposition
    // noise through near-rigid modes of a thin tetrahedral shell.
    if(delta.cwiseAbs().maxCoeff()<1e-13)return;
    double fraction=1.;
    if(maxRotation>.02){
        // The reuse of the rest metric must not increase the step length when
        // the current tangent is stiffer along the search direction. Evaluate
        // its corotated elastic and attachment directional curvature.
        double curvature=0;
        for(size_t i=0;i<x.size();++i)curvature+=p.model.masses[i]*(1+h*p.model.massDamping)*delta.segment<3>(3*i).squaredNorm();
        for(const auto& e:p.elements){
            Mat df=Mat::Zero();
            for(int k=1;k<4;++k)df.noalias()+=(delta.segment<3>(3*e.ids[k])-delta.segment<3>(3*e.ids[0]))*e.gradient[k].transpose();
            const Mat local=e.currentRotation.transpose()*df;
            const Mat de=.5*(local+local.transpose());
            curvature+=h*(h+p.model.strainDamping)*e.volume*(2*p.mu*de.squaredNorm()+p.lame*de.trace()*de.trace());
        }
        for(const auto& a:p.model.bed){
            Vec3 d=x[a.node]-a.anchor;double len=d.norm();
            const auto step=delta.segment<3>(3*a.node);
            double tangent=len>1e-12?std::pow(d.dot(step)/len,2):step.squaredNorm();
            curvature+=h*(h*a.stiffness+a.damping)*tangent;
        }
        const double reference=delta.dot(p.current->reference*delta);
        if(curvature>reference&&reference>0)fraction=reference/curvature;
    }
    for(size_t i=0;i<x.size();++i)if(!p.fixed[i])x[i]+=fraction*delta.segment<3>(3*i);
}

ElasticBlock::Balance ElasticBlock::balance(const Positions& x,const Positions& impulse,
                                            Positions* restDisplacement) {
    auto& p=*impl;
    assembleResidual(p,x);
    for(size_t i=0;i<x.size();++i)if(!p.fixed[i])p.rhs.segment<3>(3*i)+=impulse[i];
    const Eigen::VectorXd displacement=p.current->factor.solve(p.rhs);
    if(restDisplacement){
        restDisplacement->resize(x.size());
        for(size_t i=0;i<x.size();++i)(*restDisplacement)[i]=displacement.segment<3>(3*i);
    }
    Balance result;
    double squareForce=0;
    size_t freeNodes=0;
    for(size_t i=0;i<x.size();++i)if(!p.fixed[i]) {
        const double force=p.rhs.segment<3>(3*i).norm()/(p.h*p.h);
        result.maximumCorrectionM=std::max(result.maximumCorrectionM,displacement.segment<3>(3*i).norm());
        result.forceMaximumN=std::max(result.forceMaximumN,force);
        squareForce+=force*force;
        ++freeNodes;
    }
    result.forceRmsN=std::sqrt(squareForce/std::max(size_t(1),freeNodes));
    return result;
}

Positions ElasticBlock::precondition(const Eigen::VectorXd& negativeResidual) const {
    const auto& p=*impl;
    Eigen::VectorXd rhs=negativeResidual;
    for(int i:p.model.fixed)rhs.segment<3>(3*i).setZero();
    const Eigen::VectorXd delta=p.current->factor.solve(rhs);
    Positions result(p.model.rest.size());
    for(size_t i=0;i<result.size();++i)result[i]=delta.segment<3>(3*i);
    return result;
}

Positions ElasticBlock::correction(const Positions& x,const Positions& impulse,int iterations) {
    auto& p=*impl;const double h=p.h;
    assembleResidual(p,x);
    for(size_t i=0;i<x.size();++i)if(!p.fixed[i])p.rhs.segment<3>(3*i)+=impulse[i];
    // A current rotated FEM tangent supplies a positive approximate operator.
    // PCG solves this approximation. Acceptance uses the nonlinear residual.
    auto multiply=[&](const Eigen::VectorXd& direction) {
        Eigen::VectorXd out(direction.size());
        for(size_t i=0;i<x.size();++i)
            out.segment<3>(3*i)=p.model.masses[i]*(1+h*p.model.massDamping)*direction.segment<3>(3*i);
        for(const auto& e:p.elements) {
            Mat df=Mat::Zero();
            for(int k=1;k<4;++k)
                df.noalias()+=(direction.segment<3>(3*e.ids[k])-direction.segment<3>(3*e.ids[0]))*e.gradient[k].transpose();
            const Mat local=e.currentRotation.transpose()*df;
            const Mat strain=.5*(local+local.transpose());
            const Mat stress=e.currentRotation*(2*p.mu*strain+p.lame*strain.trace()*Mat::Identity());
            const Mat scaled=h*(h+p.model.strainDamping)*e.volume*stress;
            for(int k=0;k<4;++k)out.segment<3>(3*e.ids[k]).noalias()+=scaled*e.gradient[k];
            const Mat f=p.gradient(e,x);
            if(f.determinant()<.38) {
                const Mat cof=cofactor(f);
                const double change=(cof.array()*df.array()).sum();
                const Mat barrier=h*h*e.volume*8*(p.lame+2*p.mu/3.)*change*cof;
                for(int k=0;k<4;++k)out.segment<3>(3*e.ids[k]).noalias()+=barrier*e.gradient[k];
            }
        }
        for(const auto& a:p.model.bed) {
            const Vec3 d=x[a.node]-a.anchor;
            const double length=d.norm();
            if(length>1e-12)out.segment<3>(3*a.node)+=h*(h*a.stiffness+a.damping)*d*(d.dot(direction.segment<3>(3*a.node))/(length*length));
        }
        for(int i:p.model.fixed)out.segment<3>(3*i)=direction.segment<3>(3*i);
        return out;
    };
    Eigen::VectorXd delta=Eigen::VectorXd::Zero(p.rhs.size()),residual=p.rhs;
    Eigen::VectorXd z=p.current->factor.solve(residual),direction=z;
    if(iterations==0)delta=z;
    double rz=residual.dot(z);
    for(int k=0;k<iterations && rz>1e-30;++k) {
        const Eigen::VectorXd product=multiply(direction);
        const double curvature=direction.dot(product);
        if(!(curvature>0) || !std::isfinite(curvature))break;
        const double alpha=rz/curvature;
        delta+=alpha*direction;residual-=alpha*product;
        z=p.current->factor.solve(residual);
        const double next=residual.dot(z);
        direction=z+(next/rz)*direction;rz=next;
    }
    Positions result(x.size());
    for(size_t i=0;i<x.size();++i)result[i]=delta.segment<3>(3*i);
    return result;
}
}
