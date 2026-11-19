#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace phase10dual {
// Exact local non-associated Coulomb return in an anisotropic 3x3 mobility.
// Sliding retains normal equality while tangent traction opposes surface slip.
inline std::array<double,3> localCoulomb(const std::array<double,9>& a,const std::array<double,3>& g,double mu){
    if(g[0]>=0)return {0,0,0};
    const double inv=1./a[0],freeNormal=-g[0]*inv;
    if(mu<=0)return {freeNormal,0,0};
    const double s11=a[4]-a[3]*a[1]*inv,s12=a[5]-a[3]*a[2]*inv,s22=a[8]-a[6]*a[2]*inv;
    const double r1=-g[1]+a[3]*g[0]*inv,r2=-g[2]+a[6]*g[0]*inv;
    using Triple=std::array<double,3>;
    auto at=[&](double beta){
        const double a1=s11+beta,a2=s22+beta,den=a1*a2-s12*s12;
        const double t1=(a2*r1-s12*r2)/den,t2=(a1*r2-s12*r1)/den;
        return Triple{-(g[0]+a[1]*t1+a[2]*t2)*inv,t1,t2};
    };
    auto excess=[mu](const Triple& v){return v[1]*v[1]+v[2]*v[2]-mu*mu*v[0]*v[0];};
    auto p=at(0);
    if(p[0]>=0&&excess(p)<=0)return p;
    double lo=0.,hi=std::max({s11,s22,std::sqrt(r1*r1+r2*r2)/(mu*freeNormal),1e-20});
    auto upper=at(hi);
    for(int k=0;k<48&&(upper[0]<0||excess(upper)>0);++k){hi*=2;upper=at(hi);}
    double beta=(lo+hi)*.5;
    for(int k=0;k<48;++k){
        p=at(beta);
        const double f=excess(p);
        if(p[0]>=0 && std::abs(f)<=1e-12*std::max(1e-40,p[1]*p[1]+p[2]*p[2])){
            const double len=std::sqrt(p[1]*p[1]+p[2]*p[2]),bound=mu*p[0];
            if(len>bound){p[1]*=bound/len;p[2]*=bound/len;}
            return p;
        }
        if(p[0]<0||f>0)lo=beta;else{hi=beta;upper=p;}
        if(hi-lo<1e-13*std::max(1e-20,hi))break;
        const double a1=s11+beta,a2=s22+beta,det=a1*a2-s12*s12;
        const double dt1=(-a2*p[1]+s12*p[2])/det,dt2=(s12*p[1]-a1*p[2])/det;
        const double dn=-(a[1]*dt1+a[2]*dt2)*inv;
        const double slope=2*(p[1]*dt1+p[2]*dt2-mu*mu*p[0]*dn);
        const double next=(p[0]>=0&&slope<0)?beta-f/slope:-1.;
        beta=next>lo&&next<hi?next:(lo+hi)*.5;
    }
    return upper;
}
}
