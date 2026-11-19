#include "XPBDElastic.h"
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
        built->inverse=built->factor.solve(Eigen::MatrixXd::Identity(dim,dim));
        for(int i:model.fixed){built->inverse.middleRows(3*i,3).setZero();built->inverse.middleCols(3*i,3).setZero();}
        cached=std::move(built);
        return *cached;
    }
};
ElasticBlock::ElasticBlock(ElasticModel m):impl(std::make_unique<Impl>(std::move(m))){}
ElasticBlock::~ElasticBlock()=default;
const double* ElasticBlock::mobility(double h){return impl->metric(h).inverse.data();}
void ElasticBlock::begin(double h,const Positions& old,const Positions& v,Positions& predicted) {
    auto& p=*impl;p.h=h;p.current=&p.metric(h);
    p.target.resize(old.size());p.rhs.resize(3*old.size());
    for(size_t i=0;i<old.size();++i)p.target[i]=p.fixed[i]?p.model.rest[i]:old[i]+v[i]*(h/(1+h*p.model.massDamping));
    for(auto& e:p.elements){Mat f=p.gradient(e,old);e.previousStrain=Impl::strain(f,rotation(f));}
    for(size_t k=0;k<p.model.bed.size();++k){const auto& a=p.model.bed[k];p.previousBedLengths[k]=(old[a.node]-a.anchor).norm();}
    predicted=p.target;
}
void ElasticBlock::project(Positions& x,const Positions& external) {
    auto& p=*impl;const double h=p.h;
    for(size_t i=0;i<x.size();++i)p.rhs.segment<3>(3*i)=p.model.masses[i]*(1+h*p.model.massDamping)*(p.target[i]-x[i]);
    double maxRotation=0.;
    for(auto& e:p.elements) {
        const Mat f=p.gradient(e,x),r=rotation(f),s=Impl::strain(f,r);
        e.currentRotation=r;maxRotation=std::max(maxRotation,(r-Mat::Identity()).squaredNorm());
        const Mat compliant=s+(p.model.strainDamping/h)*(s-e.previousStrain);
        // The eliminated position multipliers are -h^2 V D C, with Kelvin
        // damping evaluated on the same corotated material strain.
        Mat stress=r*(2*p.mu*compliant+p.lame*compliant.trace()*Mat::Identity());
        const double j=f.determinant();
        if(j<.38)stress+=8.*(p.lame+2.*p.mu/3.)*(j-.38)*cofactor(f);
        const Mat impulse=-h*h*e.volume*stress;
        for(int k=0;k<4;++k)p.rhs.segment<3>(3*e.ids[k]).noalias()+=impulse*e.gradient[k];
    }
    for(size_t k=0;k<p.model.bed.size();++k){
        const auto& a=p.model.bed[k];Vec3 d=x[a.node]-a.anchor;double len=d.norm();
        if(len>1e-12)p.rhs.segment<3>(3*a.node)-=(h*h*a.stiffness*(len-p.bedLengths[k])+h*a.damping*(len-p.previousBedLengths[k]))*d/len;
    }
    for(int i:p.model.fixed)p.rhs.segment<3>(3*i).setZero();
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
}
