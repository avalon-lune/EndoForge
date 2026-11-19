#pragma once
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <vector>
#include "XPBDLocalCoulomb.h"
#include "XPBDReducedDirection.h"

namespace phase10dual {
// Contact coordinates are (outward normal, tangent1, tangent2), in metres;
// z contains position multipliers. D maps z to a relative displacement.
// Use a single coupled derivative for the normal complementarity projection
// and the tangent disk projection, including the change of sliding direction.
inline void evaluate(const Eigen::MatrixXd& d,const Eigen::VectorXd& free,
                     const Eigen::VectorXd& z,double mu,Eigen::VectorXd& residual,
                     Eigen::MatrixXd* jacobian) {
    const int dimensions=int(z.size());
    const Eigen::VectorXd u=free+d*z;
    residual.resize(dimensions);
    if(jacobian)jacobian->setZero(dimensions,dimensions);
    for(int n=0;n<dimensions;n+=3){
        const double normalScale=std::max(1e-12,d(n,n));
        const double tangentScale=std::max(1e-12,.5*(d(n+1,n+1)+d(n+2,n+2)));
        if(z[n]*normalScale>u[n]){
            residual[n]=u[n];
            if(jacobian)jacobian->row(n)=d.row(n);
        }else{
            residual[n]=z[n]*normalScale;
            if(jacobian)(*jacobian)(n,n)=normalScale;
        }
        const Eigen::Vector2d lt=z.segment<2>(n+1);
        const Eigen::Vector2d trial=lt-u.segment<2>(n+1)/tangentScale;
        const double radius=mu*std::max(0.,z[n]),len=trial.norm();
        if(len<radius){
            residual.segment<2>(n+1)=u.segment<2>(n+1);
            if(jacobian)jacobian->middleRows<2>(n+1)=d.middleRows<2>(n+1);
        }else{
            Eigen::Vector2d direction=Eigen::Vector2d::Zero();
            if(len>1e-26)direction=trial/len;
            residual.segment<2>(n+1)=tangentScale*(lt-radius*direction);
            if(!jacobian)continue;
            auto rows=jacobian->middleRows<2>(n+1);
            if(radius>0&&len>1e-26){
                const Eigen::Matrix2d slope=(radius/len)*(Eigen::Matrix2d::Identity()-direction*direction.transpose());
                rows.noalias()=slope*d.middleRows<2>(n+1);
                rows.middleCols<2>(n+1)+=tangentScale*(Eigen::Matrix2d::Identity()-slope);
            }else{
                rows.middleCols<2>(n+1)=tangentScale*Eigen::Matrix2d::Identity();
            }
            if(z[n]>0)rows.col(n)-=tangentScale*mu*direction;
        }
    }
}
inline Eigen::VectorXd feasible(Eigen::VectorXd z,double mu) {
    for(int n=0;n<z.size();n+=3){
        z[n]=std::max(0.,z[n]);auto tangent=z.segment<2>(n+1);
        const double limit=mu*z[n],m=tangent.norm();
        if(m>limit)tangent*=limit/m;
    }
    return z;
}
// Iterate in the reduced contact coordinates. Updating the residual by columns
// of the Delassus operator costs nothing for inactive rows with zero load.
inline bool projectedSweeps(const Eigen::MatrixXd& d,const Eigen::VectorXd& free,
                            const Eigen::VectorXd& initial,double mu,Eigen::VectorXd& out,
                            int budget=64,double target=5e-7,double omega=1.45){
    const int count=int(initial.size())/3;
    std::vector<std::array<double,9>> diagonal(count);
    for(int i=0;i<count;++i)for(int a=0;a<3;++a)for(int b=0;b<3;++b)diagonal[i][3*a+b]=d(3*i+a,3*i+b);
    Eigen::VectorXd z=initial,u=free+d*z,err;
    evaluate(d,free,z,mu,err,nullptr);const double first=err.squaredNorm();double best=first;
    std::vector<Eigen::VectorXd> histories,images;
    Eigen::VectorXd blockStart=z;
    for(int sweep=0;sweep<budget;++sweep){
        for(int k=0;k<count;++k){
            const int i=sweep%2?k:count-k-1,at=3*i;
            const auto old=z.segment<3>(at).eval();
            Eigen::Vector3d gap=u.segment<3>(at)-d.block<3,3>(at,at)*old;
            auto potential=localCoulomb(diagonal[i],{gap[0],gap[1],gap[2]},mu);
            Eigen::Vector3d update=old+omega*(Eigen::Vector3d(potential[0],potential[1],potential[2])-old);
            update[0]=std::max(0.,update[0]);const double limit=mu*update[0],tangent=update.tail<2>().norm();
            if(tangent>limit)update.tail<2>()*=limit/tangent;
            const Eigen::Vector3d diff=update-old;if(diff.squaredNorm()==0.)continue;
            z.segment<3>(at)=update;u.noalias()+=d.middleCols<3>(at)*diff;
        }
        if(sweep%4!=3&&sweep+1<budget)continue;
        evaluate(d,free,z,mu,err,nullptr);
        double measure=err.squaredNorm();
        if(histories.size()==5){histories.erase(histories.begin());images.erase(images.begin());}
        histories.push_back(d.diagonal().cwiseProduct(z-blockStart));images.push_back(z);
        const int depth=int(histories.size())-1;
        if(depth>0){
            Eigen::MatrixXd differences(z.size(),depth),mapped(z.size(),depth);
            for(int k=0;k<depth;++k){
                differences.col(k)=histories[k+1]-histories[k];
                mapped.col(k)=images[k+1]-images[k];
            }
            Eigen::MatrixXd gram=differences.transpose()*differences;
            gram.diagonal().array()+=1e-9*std::max(1e-28,gram.diagonal().maxCoeff());
            Eigen::VectorXd weights=gram.ldlt().solve(differences.transpose()*histories.back());
            if(weights.allFinite()&&weights.cwiseAbs().maxCoeff()<100.){
                Eigen::VectorXd candidate=feasible(z-mapped*weights,mu),trial;
                evaluate(d,free,candidate,mu,trial,nullptr);
                if(trial.squaredNorm()<measure){z=std::move(candidate);err=std::move(trial);measure=err.squaredNorm();u=free+d*z;}
            }
        }
        blockStart=z;
        if(measure<best){best=measure;out=z;}
        if(err.cwiseAbs().maxCoeff()<target)break;
    }
    return best<first*.98;
}
inline bool solve(const Eigen::MatrixXd& d,const Eigen::VectorXd& free,
                  const Eigen::VectorXd& initial,double mu,Eigen::VectorXd& out,double target=5e-7,int iterationBudget=12){
    if(initial.size()==0||initial.size()%3!=0)return false;
    Eigen::VectorXd z=initial,f,trialResidual;
    Eigen::MatrixXd jac;
    evaluate(d,free,z,mu,f,nullptr);
    double merit=f.squaredNorm(),best=merit;
    const double first=merit;
    if(!std::isfinite(first)||first<1e-22)return false;
    double bestMaximum=f.cwiseAbs().maxCoeff();
    double regularization=1e-5;
    for(int iteration=0;iteration<iterationBudget;++iteration){
        evaluate(d,free,z,mu,f,&jac);
        ReducedDirection reduced(d,jac,z,free+d*z,f,mu);
        bool accepted=false;
        // Change the Newton direction on near-dependent rows, maintaining
        // feasible Coulomb loads and testing the original physical equations.
        for(int attempt=0;attempt<4&&!accepted;++attempt){
            Eigen::VectorXd direction=reduced.solve(regularization);
            if(direction.allFinite()){
                for(double fraction=1.;fraction>=1./32;fraction*=.5){
                    Eigen::VectorXd trial=feasible(z+fraction*direction,mu);
                    evaluate(d,free,trial,mu,trialResidual,nullptr);
                    double measure=trialResidual.squaredNorm();
                    if(!(measure<merit*(1.-1e-4*fraction)))continue;
                    z=std::move(trial);merit=measure;accepted=true;
                    if(measure<best){best=measure;bestMaximum=trialResidual.cwiseAbs().maxCoeff();out=z;}
                    regularization=std::max(1e-8,regularization*(fraction>.5?.2:1.5));break;
                }
            }
            if(!accepted)regularization=std::min(1.,std::max(1e-4,regularization*10.));
        }
        if(!accepted){
            Eigen::VectorXd smoothed;
            if(!projectedSweeps(d,free,z,mu,smoothed,8,target,1.15))break;
            z=std::move(smoothed);evaluate(d,free,z,mu,trialResidual,nullptr);merit=trialResidual.squaredNorm();
            if(merit<best){best=merit;bestMaximum=trialResidual.cwiseAbs().maxCoeff();out=z;}
            regularization=.001;
        }
        if(bestMaximum<target)break;
    }
    return best<first*.98;
}
inline bool solvePatches(const Eigen::MatrixXd& d,const Eigen::VectorXd& free,
                         const Eigen::VectorXd& initial,double mu,const std::vector<int>& labels,
                         Eigen::VectorXd& out){
    if(labels.size()!=size_t(initial.size()/3)||labels.empty())return false;
    struct Patch { std::vector<int> ids; Eigen::MatrixXd local; };
    int groups=*std::max_element(labels.begin(),labels.end())+1;
    if(groups<2||groups>8)return false;
    std::vector<Patch> patches(groups);
    for(int i=0;i<int(labels.size());++i){if(labels[i]<0)return false;patches[labels[i]].ids.push_back(i);}
    for(auto& p:patches){
        const int dim=3*int(p.ids.size());p.local.resize(dim,dim);
        for(int i=0;i<dim/3;++i)for(int j=0;j<dim/3;++j)
            p.local.block<3,3>(3*i,3*j)=d.block<3,3>(3*p.ids[i],3*p.ids[j]);
    }
    Eigen::VectorXd z=initial,u=free+d*z,f;
    evaluate(d,free,z,mu,f,nullptr);
    const double first=f.squaredNorm();double best=first;
    for(int cycle=0;cycle<3;++cycle){
        for(int k=0;k<groups;++k){
            const auto& p=patches[cycle%2?groups-1-k:k];if(p.ids.empty())continue;
            const int dim=int(p.local.rows());Eigen::VectorXd localZ(dim),localU(dim),updated;
            for(int i=0;i<dim/3;++i){
                localZ.segment<3>(3*i)=z.segment<3>(3*p.ids[i]);
                localU.segment<3>(3*i)=u.segment<3>(3*p.ids[i]);
            }
            auto rhs=(localU-p.local*localZ).eval();
            if(!solve(p.local,rhs,localZ,mu,updated,5e-7,5)&&
               !projectedSweeps(p.local,rhs,localZ,mu,updated,12,5e-7,1.3))continue;
            for(int i=0;i<dim/3;++i){
                const int at=3*p.ids[i];
                Eigen::Vector3d difference=updated.segment<3>(3*i)-localZ.segment<3>(3*i);
                z.segment<3>(at)=updated.segment<3>(3*i);
                u.noalias()+=d.middleCols<3>(at)*difference;
            }
        }
        evaluate(d,free,z,mu,f,nullptr);
        const double merit=f.squaredNorm();
        if(merit<best){best=merit;out=z;}
        if(f.cwiseAbs().maxCoeff()<5e-7)break;
    }
    return best<first*.98;
}
}
