#include "../../Physics/XPBDDualNewton.h"
#include <iostream>
#include <stdexcept>

int main(){
    constexpr double friction=.8;
    Eigen::MatrixXd b(9,9);
    for(int i=0;i<9;++i)for(int j=0;j<9;++j)
        b(i,j)=std::sin((i+1.)*(j+2.)*.43)+.37*std::cos((i+2.)*(j+1.)*.21);
    Eigen::MatrixXd d=70.*(b.transpose()*b+Eigen::MatrixXd::Identity(9,9)*.2);
    Eigen::VectorXd expected(9),velocity(9);
    expected<<3e-5,4e-6,-2e-6,2e-5,-1.6e-5,0., 0.,0.,0.;
    velocity<<0.,0.,0.,0.,7e-4,0., 2e-3,-2e-4,1e-4;
    const Eigen::VectorXd free=velocity-d*expected;
    Eigen::VectorXd trial(9);trial<<2e-5,2e-6,-1e-6,1.7e-5,-1.2e-5,1e-6, 1e-6,0.,0.;
    Eigen::VectorXd f,plus,minus,solution;
    Eigen::MatrixXd jac;
    phase10dual::evaluate(d,free,trial,friction,f,&jac);
    double derivativeError=0.;
    for(int j=0;j<9;++j){
        const double eps=1e-11;auto pos=trial,neg=trial;pos[j]+=eps;neg[j]-=eps;
        phase10dual::evaluate(d,free,pos,friction,plus,nullptr);
        phase10dual::evaluate(d,free,neg,friction,minus,nullptr);
        derivativeError=std::max(derivativeError,((plus-minus)/(2*eps)-jac.col(j)).cwiseAbs().maxCoeff());
    }
    if(!phase10dual::solve(d,free,trial,friction,solution,1e-10))return 1;
    phase10dual::evaluate(d,free,solution,friction,f,nullptr);
    std::cout<<"Maximum Jacobian difference "<<derivativeError<<"\nMaximum complementarity residual (m) "<<f.cwiseAbs().maxCoeff()
             <<"\nMaximum impulse difference "<<(solution-expected).cwiseAbs().maxCoeff()<<"\n";
    return derivativeError<1e-4&&f.cwiseAbs().maxCoeff()<1e-8&&(solution-expected).cwiseAbs().maxCoeff()<1e-10?0:2;
}
