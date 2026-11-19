#pragma once
#include "XPBDElastic.h"
#include "XPBDContact.h"
#include <Eigen/Cholesky>
#include <Eigen/Geometry>

namespace phase10 {
inline constexpr int DefaultSubsteps=1,MaterialIterations=3,ContactIterations=192;
inline constexpr int IntermediateContactIterations=12,ClosingContactIterations=48;
inline constexpr double IntermediateContactTarget=8e-6,FinalContactTarget=5e-6;
inline Vec3 eigenVector(const V& v){return Vec3(v[0],v[1],v[2]);}
inline V tissueVector(const Vec3& v){return V(v[0],v[1],v[2]);}
class TissueSolver {
    ElasticBlock elastic;
    std::vector<double> inverseMass;
    phase10contact::Solver jaws;
    std::vector<V> old,predicted;
    Positions oldX,oldV,x,external,before;

public:
    double residual=0,jawResidual=0,hepaticResidual=0;
    int accelerationAttempts()const{return jaws.accelerationAttempts;}
    int accelerationAccepted()const{return jaws.accelerationAccepted;}
    int sweepsUsed=0;size_t jawConstraints=0,liverConstraints=0,liverQueries=0;
    double predictMs=0,contactsMs=0,materialMs=0,dualMs=0;
    bool sampled=false;
    void resetMeasurements(){sampled=false;liverQueries=jawConstraints=liverConstraints=0;}
    phase10contact::ResidualDiagnostic worstJaw()const {return jaws.worstResidual(predicted);}
    TissueSolver(ElasticModel model,const std::vector<V>& rest,const std::vector<std::array<int,3>>& triangles):
        elastic(model),inverseMass(rest.size()),old(rest.size()),predicted(rest.size()),oldX(rest.size()),oldV(rest.size()),external(rest.size()) {
        for(size_t i=0;i<rest.size();++i)inverseMass[i]=1./model.masses[i];
        for(int i:model.fixed)inverseMass[i]=0;
        jaws.setTopology(rest,triangles);
        // A cold factorization in a loaded pull would stall the input loop.
        // The adaptive integration ladder and immutable material admit reuse
        // of each exact reference mobility across resets and contact changes.
        for(int subdivisions:{1,2,4,8,16})elastic.mobility(Dt/subdivisions);
    }
    template<class Tools>void step(MO& body,Tools& tools,const phase10contact::JawFrames& previous,
              double h,double friction,const phase6collision::Collider& liver){
        auto startTime=Clock::now();
        const auto& start=body.x.getValue();const auto& velocity=body.v.getValue();
        const int n=int(start.size());
        for(int i=0;i<n;++i){old[i]=start[i];oldX[i]=eigenVector(start[i]);oldV[i]=eigenVector(velocity[i]);external[i].setZero();}
        elastic.begin(h,oldX,oldV,x);
        auto gatheredAt=Clock::now();predictMs=std::chrono::duration<double,std::milli>(gatheredAt-startTime).count();
        for(int i=0;i<n;++i)predicted[i]=tissueVector(x[i]);
        const double* dense=elastic.mobility(h);
        const phase10contact::JawFrames next{tools[0].poses,tools[1].poses};
        bool changingGap=false;
        for(int tool=0;tool<2;++tool){
            const double oldGap=length(previous[tool][0].center-previous[tool][1].center);
            const double newGap=length(next[tool][0].center-next[tool][1].center);
            changingGap|=std::abs(newGap-oldGap)>.00002;
        }
        jaws.begin(old,predicted,inverseMass,previous,next,h,friction,dense,true);
        jawConstraints=jaws.size();liverConstraints=0;liverQueries=0;
        for(int i=0;i<n;++i)if(inverseMass[i]>0){
            ++liverQueries;
            phase6collision::Vec q,normal;const auto& v=x[i];
            if(liver.nearbySurface({v[0],v[1],v[2]},std::max(.00080,.00060+h*oldV[i].norm()),q,normal))
                {jaws.addRigidSurface(i,V(q.x,q.y,q.z),V(normal.x,normal.y,normal.z));++liverConstraints;}
        }
        contactsMs=std::chrono::duration<double,std::milli>(Clock::now()-gatheredAt).count();
        sweepsUsed=0;materialMs=dualMs=0;
        for(int pass=0;pass<MaterialIterations;++pass){
            auto materialStart=Clock::now();
            elastic.project(x,external);
            before=x;
            for(int i=0;i<n;++i)predicted[i]=tissueVector(x[i]);
            auto dualStart=Clock::now();materialMs+=std::chrono::duration<double,std::milli>(dualStart-materialStart).count();
            // The next material correction changes the contact equations.
            // Reserve the strict solve for the final, publishable geometry.
            const bool finalPass=pass==MaterialIterations-1;
            const int budget=finalPass?ContactIterations:(changingGap?ClosingContactIterations:IntermediateContactIterations);
            const bool allowAcceleration=finalPass || changingGap || jawConstraints<110;
            jaws.beginSolveBatch(predicted);
            for(int sweep=0;sweep<budget;++sweep){
                jaws.solve(predicted,inverseMass,allowAcceleration);
                ++sweepsUsed;residual=jaws.residual(predicted);
                if(residual<(finalPass?FinalContactTarget:IntermediateContactTarget))break;
            }
            jaws.endSolveBatch(predicted);
            for(int i=0;i<n;++i){x[i]=eigenVector(predicted[i]);external[i]+=x[i]-before[i];}
            dualMs+=std::chrono::duration<double,std::milli>(Clock::now()-dualStart).count();
        }
        jawResidual=jaws.residual(predicted,0);hepaticResidual=jaws.residual(predicted,1);
        jaws.finish(predicted);jaws.publish(tools,h);
        auto out=start,vel=velocity;
        for(int i=0;i<n;++i){out[i]=predicted[i];vel[i]=(out[i]-old[i])/h;}
        body.x.setValue(out);body.v.setValue(vel);body.xfree.setValue(out);body.vfree.setValue(vel);
        sampled=true;
    }
};
}
