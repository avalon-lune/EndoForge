#include "../../Physics/XPBDElastic.h"
#include <Eigen/Geometry>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace phase10;
static void check(bool accepted,const char* name){
    if(!accepted)throw std::runtime_error(name);
    std::cout<<"PASS "<<name<<"\n";
}
static ElasticModel specimen() {
    ElasticModel m;
    constexpr double side=.01;
    m.rest={{0,0,0},{side,0,0},{0,side,0},{0,0,side}};
    m.tets={{0,1,2,3}};
    m.masses.assign(4,1000*std::pow(side,3)/24.);
    m.young=25000;m.poisson=.35;m.massDamping=8;m.strainDamping=.015;
    return m;
}
int main(){
 try{
    auto m=specimen();constexpr double h=1./60.;
    ElasticBlock free(m);Positions old=m.rest,v(4,Vec3::Zero()),x,external(4,Vec3::Zero());
    const Eigen::AngleAxisd rotation(1.15,Vec3(1,2,3).normalized());
    for(auto& p:old)p=rotation*p+Vec3(.003,.027,-.0008);
    free.begin(h,old,v,x);for(int it=0;it<3;++it)free.project(x,external);
    double rigidError=0.;for(size_t i=0;i<4;++i)rigidError=std::max(rigidError,(x[i]-old[i]).norm());
    std::cout<<"rigid displacement error (m) "<<rigidError<<"\n";
    check(rigidError<1e-12,"rigid rotation and translation produce zero internal load");
    m.fixed={0,1,2};ElasticBlock fixed(m);old=m.rest;
    double initialVelocity=.06;v[3].z()=initialVelocity;
    const double mu=m.young/(2*(1+m.poisson)),lambda=m.young*m.poisson/((1+m.poisson)*(1-2*m.poisson));
    const double k=(lambda+2*mu)*.01/6.;
    for(double dt:{1./30.,1./60.,1./120.}){
        double z=m.masses[3]*dt*initialVelocity/(m.masses[3]*(1+dt*m.massDamping)+dt*(dt+m.strainDamping)*k);
        fixed.begin(dt,old,v,x);for(int it=0;it<3;++it)fixed.project(x,external);
        check(std::abs((x[3]-old[3]).z()-z)<1e-12,"axial Kelvin compliance agrees with analytic SI solution");
        for(int i:m.fixed)check((x[i]-old[i]).norm()==0.,"fixed material degree of freedom");
    }
    m.bed.push_back({3,Vec3(0,0,.02),40.,.05});ElasticBlock bed(m);
    bed.begin(h,old,v,x);for(int it=0;it<3;++it)bed.project(x,external);
    const double expected=m.masses[3]*h*initialVelocity/(m.masses[3]*(1+h*m.massDamping)+h*((h+m.strainDamping)*k+h*40.+.05));
    check(std::abs(x[3].z()-old[3].z()-expected)<1e-12,"weighted bed distance constraint has restoring sign and correct units");
    return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
