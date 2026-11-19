#include <Eigen/Dense>
#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>

// The same three-component contract used by the existing standalone contact tests.
struct V {
    std::array<double,3> coordinates{};
    V() = default;
    V(double x,double y,double z) : coordinates{x,y,z} {}
    double& operator[](std::size_t i) { return coordinates[i]; }
    double operator[](std::size_t i) const { return coordinates[i]; }
    V& operator+=(const V& other) { for(int i=0;i<3;++i)coordinates[i]+=other[i]; return *this; }
    V& operator-=(const V& other) { for(int i=0;i<3;++i)coordinates[i]-=other[i]; return *this; }
    V& operator*=(double scale) { for(auto& value:coordinates)value*=scale; return *this; }
    V& operator/=(double scale) { return *this*=1./scale; }
};
V operator+(V value,const V& other) { return value+=other; }
V operator-(V value,const V& other) { return value-=other; }
V operator-(V value) { return value*=-1.; }
V operator*(V value,double scale) { return value*=scale; }
V operator*(double scale,V value) { return value*=scale; }
V operator/(V value,double scale) { return value/=scale; }
constexpr double JawL=.0145,JawW=.0025,JawT=.0014;
struct JawPose { V center,axis,side,normal; };
#include "../Physics/XPBDContact.h"

int main(){
    using namespace phase10contact;
    Settings settings;settings.contactOffset=0.;Solver solver(settings);
    const std::vector<double> masses{1.,1.};const Eigen::MatrixXd identity=Eigen::MatrixXd::Identity(6,6);
    std::vector<V> initial{V(0,0,0),V(.1,.1,.1)};JawFrames frames{};
    solver.setTopology(initial,{});
    solver.setContactLift([](const std::vector<V>& load,std::vector<V>& x){for(size_t i=0;i<x.size();++i)x[i]+=load[i];});
    // One real projected rigid-contact solve ends at its plane regardless of
    // the applied load. Different trial impulses can therefore yield exactly
    // the same coordinates, reproducing the position-only guard's blind spot.
    auto stage=[&](double h,double normalForce,double plane){
        auto x=initial;x[0][2]=plane-normalForce*h*h;const auto old=x;
        solver.begin(old,x,masses,frames,frames,h,.5,identity.data(),true);
        solver.addRigidSurface(0,V(0,0,plane),V(0,0,1));
        solver.beginSolveBatch(x);solver.solve(x,masses,false);solver.endSolveBatch(x);solver.finish(x);
        if(x[0][2]!=plane||solver.nodalPositionImpulses()[0][2]!=normalForce*h*h)throw std::runtime_error("Analytic contact fixture failed");
        solver.rememberLoads(x);return x;
    };
    auto historyForce=[&](const std::vector<V>& old,double h){
        auto x=old,free=old;free[0][2]+=1.;
        solver.begin(old,x,masses,frames,frames,h,.5,identity.data(),true);
        solver.addRigidSurface(0,V(0,0,x[0][2]),V(0,0,1));
        double fraction=0.;const int mapped=solver.predictTraction(free,x,fraction);
        if(!mapped)return 0.;if(fraction!=1.)throw std::runtime_error("Unexpected fixture seed scale");
        return solver.nodalPositionImpulses()[0][2]/(h*h);
    };
    constexpr double coarse=1./64.,fine=1./128.;
    solver.beginTractionAttempt();const auto accepted=stage(coarse,1.,0.);solver.commitTractionAttempt();
    solver.beginTractionAttempt();const auto rejected=stage(coarse,3.,0.);
    if(rejected[0][2]!=accepted[0][2]||historyForce(rejected,fine)!=3.)throw std::runtime_error("No within-trial propagation");
    solver.discardTractionAttempt();solver.beginTractionAttempt();
    if(historyForce(accepted,fine)!=1.)throw std::runtime_error("Rejected same-coordinate force leaked into the retry");
    const auto displaced=stage(fine,4.,1./512.);
    if(historyForce(displaced,fine)!=4.)throw std::runtime_error("A later substep lost the current trial");
    solver.discardTractionAttempt();solver.beginTractionAttempt();
    if(historyForce(accepted,fine)!=1.)throw std::runtime_error("Rejected different-coordinate trial destroyed committed history");
    stage(fine,2.,0.);stage(fine,5.,0.);solver.commitTractionAttempt();solver.beginTractionAttempt();
    if(historyForce(accepted,coarse)!=5.||solver.lastCommittedTractionSubsteps!=2||solver.tractionCommits!=2||solver.tractionDiscardedAttempts!=2)
        throw std::runtime_error("Wrong main-step publication or retry accounting");
    solver.clearTractionHistory();solver.beginTractionAttempt();
    if(historyForce(accepted,coarse)!=0.)throw std::runtime_error("Explicit reset retained an old force");
    std::cout<<"same_coordinate_rejection=passed displaced_rejection=passed substep_scale=passed committed_frames="<<solver.tractionCommits<<'\n';
}
