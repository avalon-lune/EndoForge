#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace phase11travel {
enum class Status { noRows, invalidSample, unresolvedSweep, resolved };
struct Estimate {
    Status status=Status::noRows;
    int rows=0,shortTicks=0;
    double loadN=0.,wallM=0.,sweepM=0.,resolutionM=0.,ratio=0.;
    bool resolved()const{return status==Status::resolved;}
};
inline const char* statusName(Status status){
    switch(status){
    case Status::noRows:return "no_positive_rows";
    case Status::invalidSample:return "invalid_sample";
    case Status::unresolvedSweep:return "unresolved_sweep";
    case Status::resolved:return "resolved";
    }
    return "invalid_sample";
}
inline double norm(const std::array<double,3>& a){return std::hypot(a[0],a[1],a[2]);}
inline double tangentLength(std::array<double,3> a,const std::array<double,3>& n){
    const double along=a[0]*n[0]+a[1]*n[1]+a[2]*n[2];
    for(int i=0;i<3;++i)a[i]-=along*n[i];
    return norm(a);
}
inline int shortTicks(double ratio){
    constexpr std::array<int,11> ticks{1,2,3,4,5,6,7,8,10,12,16};
    const double t=32.*std::clamp(ratio,1./32.,.5);
    int nearest=ticks.front();
    for(int candidate:ticks)if(std::abs(candidate-t)<std::abs(nearest-t))nearest=candidate;
    return nearest;
}

// endpoints(row) maps the same rigid box-local point to the actual old and
// normally requested new jaw poses. All other data here belong to that same row.
template<class Rows,class Velocities,class Endpoints>
Estimate estimate(const Rows& rows,const Velocities& velocity,double h,Endpoints endpoints){
    auto invalid=[](){Estimate out;out.status=Status::invalidSample;return out;};
    if(!(h>0.) || !std::isfinite(h))return invalid();
    Estimate out;
    for(const auto& row:rows){
        if(!std::isfinite(row.normalImpulse) || row.normalImpulse<0.)return invalid();
        if(row.normalImpulse==0.)continue;
        if(!(row.dt>0.) || !std::isfinite(row.dt))return invalid();
        const double load=row.normalImpulse/row.dt;
        if(!(load>0.) || !std::isfinite(load))return invalid();
        std::array<double,3> n{row.normal[0],row.normal[1],row.normal[2]},wall{},relative{},old{},next{};
        const double normalLength=norm(n);
        if(!(normalLength>.5) || !std::isfinite(normalLength))return invalid();
        for(double& x:n)x/=normalLength;
        double barySum=0.;
        for(int i=0;i<3;++i){
            const auto id=row.nodes[i];
            const double b=row.bary[i];
            if(id<0 || static_cast<std::size_t>(id)>=velocity.size() || !std::isfinite(b) ||
               b< -1e-8 || b>1.+1e-8)return invalid();
            barySum+=b;
            for(int axis=0;axis<3;++axis)wall[axis]+=b*velocity[id][axis];
        }
        if(std::abs(barySum-1.)>1e-8)return invalid();
        const auto points=endpoints(row);
        for(int axis=0;axis<3;++axis){
            old[axis]=points.first[axis];next[axis]=points.second[axis];wall[axis]*=h;
            relative[axis]=next[axis]-old[axis]-wall[axis];
        }
        const double wallM=tangentLength(wall,n),sweepM=tangentLength(relative,n);
        const double resolution=64.*std::numeric_limits<double>::epsilon()*(norm(old)+norm(next)+norm(wall));
        if(!std::isfinite(wallM) || !std::isfinite(sweepM) || !std::isfinite(resolution))return invalid();
        // Equivalent force-weighted means without forming a large load*length product.
        const double total=out.loadN+load;
        if(!std::isfinite(total))return invalid();
        const double fraction=load/total;
        out.wallM+=fraction*(wallM-out.wallM);
        out.sweepM+=fraction*(sweepM-out.sweepM);
        out.resolutionM+=fraction*(resolution-out.resolutionM);
        out.loadN=total;++out.rows;
    }
    if(out.rows==0)return out;
    if(!(out.sweepM>out.resolutionM)){out.status=Status::unresolvedSweep;return out;}
    out.ratio=out.wallM/out.sweepM;
    if(!std::isfinite(out.ratio))return invalid();
    out.shortTicks=shortTicks(out.ratio);out.status=Status::resolved;return out;
}
}
