#include "XPBDElastic.h"
#include <Eigen/Geometry>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace phase10;

static ElasticModel fixture(){
    ElasticModel m;
    m.young=25000.;m.poisson=.35;m.massDamping=8.;m.strainDamping=.015;
    m.rest.emplace_back(0.,0.,0.);
    // One shared node receives every scattering operation. The fifth tet
    // exercises the scalar tail alongside one complete four-element packet.
    for(int index=0;index<5;++index){
        const int start=static_cast<int>(m.rest.size());
        for(int axis=0;axis<3;++axis)m.rest.push_back(.012*Vec3::Unit(axis));
        m.tets.push_back({0,start,start+1,start+2});
    }
    m.masses.resize(m.rest.size(),.015);
    m.fixed={1};
    m.bed.push_back({3,Vec3(.001,0,0),7.,.15});
    return m;
}

static Positions field(const ElasticModel& m,double fraction){
    Positions result=m.rest;
    for(size_t e=0;e<m.tets.size();++e){
        Eigen::Matrix3d f=Eigen::Matrix3d::Identity();
        if(e==1){f(0,0)=.2;f(1,0)=-.08;}
        if(e==2){f(1,1)=-.3;f(0,2)=.07;}
        if(e==3){f(2,2)=1e-12;}
        if(e==4){f=Eigen::AngleAxisd(.7,Vec3(1.,2.,3.).normalized()).toRotationMatrix();f(1,0)+=.08;}
        for(int k=1;k<4;++k){
            const int node=m.tets[e][k];
            result[node]+=fraction*(f-Eigen::Matrix3d::Identity())*m.rest[node];
        }
    }
    return result;
}

static double difference(const Positions& a,const Positions& b){
    double maximum=0;
    for(size_t i=0;i<a.size();++i){
        const double error=(a[i]-b[i]).norm();
        if(!std::isfinite(error))throw std::runtime_error("Nonfinite position or residual direction");
        maximum=std::max(maximum,error);
    }
    return maximum;
}

int main(){
    if(!ElasticBlock::packedMaterialAvailable()){
        std::cerr<<"AVX dispatch unavailable; packed equivalence unverified\n";return 77;
    }
    const auto m=fixture();
    ElasticBlock scalar(m),accelerated(m);
    scalar.enableRotationReuse();accelerated.enableRotationReuse();accelerated.enablePackedMaterial();
    Positions v(m.rest.size(),Vec3(.001,-.0004,0)),load(m.rest.size(),Vec3::Zero()),old=m.rest;
    load[3]=Vec3(1e-8,-5e-8,3e-8);
    double maxPosition=0,maxForce=0;
    // The second and third steps reuse the exact prior evaluated positions.
    // The last begins from different positions, invalidating that reuse.
    for(int pass=0;pass<4;++pass){
        if(pass==3)old=field(m,.21);
        const double h=pass%2?1./120:1./60;
        Positions a,b;
        scalar.begin(h,old,v,a);accelerated.begin(h,old,v,b);
        maxPosition=std::max(maxPosition,difference(a,b));
        a=b=field(m,pass%2?.62:1.);
        scalar.project(a,load);accelerated.project(b,load);
        maxPosition=std::max(maxPosition,difference(a,b));
        a=b=field(m,pass%2?.21:1.);
        Positions da,db;
        auto left=scalar.balance(a,load,&da),right=accelerated.balance(b,load,&db);
        maxPosition=std::max({maxPosition,difference(da,db),std::abs(left.maximumCorrectionM-right.maximumCorrectionM)});
        maxForce=std::max({maxForce,std::abs(left.forceRmsN-right.forceRmsN),
                          std::abs(left.forceMaximumN-right.forceMaximumN)});
        old=a;
    }
    std::cout<<"max position/residual-direction difference m = "<<maxPosition
             <<", max force difference N = "<<maxForce<<"\n";
    return maxPosition<2e-11 && maxForce<2e-8 ? 0 : 1;
}
