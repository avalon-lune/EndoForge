#include "TravelClock.h"
#include <iostream>
#include <stdexcept>
#include <vector>

using Point=std::array<double,3>;
using phase11travel::Status;
struct Row {
    std::array<int,3> nodes;
    Point bary,normal,oldPoint,nextPoint;
    double normalImpulse,dt;
};
using Rows=std::vector<Row>;
using Vels=std::vector<Point>;
static auto evaluate(const Rows& rows,const Vels& v){
    return phase11travel::estimate(rows,v,.5,[](const Row& r){
        return std::make_pair(r.oldPoint,r.nextPoint);
    });
}
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void near(double a,double b){require(std::isfinite(a) && std::abs(a-b)<1e-12,"analytic travel mismatch");}
static Point rotate(Point a){return {a[1],-a[0],a[2]};}

int main(){
    try{
        Vels v{{1.,0.,100.},{5.,0.,200.},{0.,0.,0.},{300.,1.,0.}};
        Rows rows{
            {{0,1,2},{.25,.75,0.},{0.,0.,-1.},{0.,0.,0.},{10.,0.,95.},1.,.5},
            {{3,3,3},{1.,0.,0.},{2.,0.,0.},{0.,0.,0.},{10.,4.5,0.},1.5,.25},
        };
        auto x=evaluate(rows,v);
        require(x.resolved() && x.rows==2 && x.shortTicks==6,"pressure-weighted selection");
        near(x.loadN,8.);near(x.wallM,.875);near(x.sweepM,5.);near(x.ratio,.175);
        auto turned=rows;
        for(auto& r:turned){r.normal=rotate(r.normal);r.oldPoint=rotate(r.oldPoint);r.nextPoint=rotate(r.nextPoint);}
        auto rotatedV=v;for(auto& vel:rotatedV)vel=rotate(vel);
        auto y=evaluate(turned,rotatedV);
        near(y.wallM,x.wallM);near(y.sweepM,x.sweepM);require(y.shortTicks==6,"rotated frame");
        std::reverse(turned.begin(),turned.end());
        for(auto& r:turned)for(double& n:r.normal)n=-n;
        auto reversed=evaluate(turned,rotatedV);
        near(reversed.wallM,x.wallM);near(reversed.sweepM,x.sweepM);
        auto one=Rows{rows[0]};
        one[0].nextPoint={2.,0.,999.};
        require(evaluate(one,v).status==Status::unresolvedSweep,"co-moving tangent");
        one[0].oldPoint={10000.,0.,0.};one[0].nextPoint={10002.+1e-12,0.,999.};
        require(evaluate(one,v).status==Status::unresolvedSweep,"roundoff-sized residual");
        auto quiet=v;for(auto& vel:quiet)vel={0.,0.,0.};
        auto zeroSpeed=evaluate(rows,quiet);
        require(zeroSpeed.resolved() && zeroSpeed.shortTicks==1,"resolved wall at rest");
        one[0].normalImpulse=0.;one[0].nodes[0]=-1;
        require(evaluate(one,v).status==Status::noRows,"zero load");
        one[0].normalImpulse=1.;
        require(evaluate(one,v).status==Status::invalidSample,"invalid material node");
        one=Rows{rows[0]};one[0].bary[0]=.5;
        require(evaluate(one,v).status==Status::invalidSample,"invalid barycentric coordinates");
        one=Rows{rows[0]};one[0].dt=0.;
        require(evaluate(one,v).status==Status::invalidSample,"invalid sample duration");
        one=Rows{rows[0]};one[0].normal={0.,0.,0.};
        require(evaluate(one,v).status==Status::invalidSample,"missing row normal");
        one=Rows{rows[0]};one[0].nextPoint[0]=std::numeric_limits<double>::quiet_NaN();
        require(evaluate(one,v).status==Status::invalidSample,"invalid rigid sweep");
        require(phase11travel::shortTicks(9./32.)==8 && phase11travel::shortTicks(14./32.)==12 &&
                phase11travel::shortTicks(7.)==16,"original tie choice and upper bound");
        std::cout<<"TravelClockChecks passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
