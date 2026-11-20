#pragma once
#include "XPBDElastic.h"
#include "XPBDContact.h"
#include "HybridSettings.h"
#include "../Reference/CorotatedReference.h"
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
    phase11::SolverSettings settings;
    std::unique_ptr<phase11reference::CorotatedReference> reference;
    std::vector<double> inverseMass;
    phase10contact::Solver jaws;
    std::vector<V> old,predicted;
    Positions oldX,oldV,x,external,before;

public:
    double residual=0,jawResidual=0,hepaticResidual=0;
    int accelerationAttempts()const{return jaws.accelerationAttempts;}
    int accelerationAccepted()const{return jaws.accelerationAccepted;}
    double newtonMs()const{return jaws.globalNewtonMs+jaws.patchNewtonMs;}
    int newtonCalls()const{return jaws.dualNewtonAttempts;}
    void beginTractionAttempt(){if(settings.hybrid)jaws.beginTractionAttempt();}
    void discardTractionAttempt(){if(settings.hybrid)jaws.discardTractionAttempt();}
    void commitTractionAttempt(){if(settings.hybrid)jaws.commitTractionAttempt();}
    void clearTractionHistory(){if(settings.hybrid)jaws.clearTractionHistory();}
    std::uint64_t tractionCommits()const{return jaws.tractionCommits;}
    std::uint64_t tractionDiscards()const{return jaws.tractionDiscardedAttempts;}
    std::uint64_t tractionClears()const{return jaws.tractionClears;}
    int committedTractionSubsteps()const{return jaws.lastCommittedTractionSubsteps;}
    std::size_t committedTractionLoads()const{return jaws.committedLoadCount();}
    int sweepsUsed=0;size_t jawConstraints=0,liverConstraints=0,liverQueries=0;
    double predictMs=0,contactsMs=0,materialMs=0,dualMs=0;
    bool sampled=false;
    bool allowOpenJawForcing=true;
    int correctionPasses=0,lineSearchBacktracks=0;
    int coupledProposals=0,coupledAccepted=0;
    int seededContacts=0;
    const auto& seedFractions()const{return jaws.predictorFractions;}
    double seedFraction=0.;
    double balanceBeforeM=0,balanceAfterM=0,balanceForceN=0,frictionErrorM=0,correctionMs=0;
    double independentReferenceForceRmsN=0,independentReferenceForceMaximumN=0;
    bool correctionConverged=false;
    int referenceLinearFailures=0;double referenceRegularization=0,referenceLinearResidual=0;
    int advanceSubsteps=0,advanceUnconverged=0;
    double advanceMaximumBalanceM=0,advanceMaximumForceRmsN=0,advanceMaximumContactM=0;
    void beginAdvanceAudit(){advanceSubsteps=advanceUnconverged=0;advanceMaximumBalanceM=advanceMaximumForceRmsN=advanceMaximumContactM=0;}
    void resetMeasurements(){sampled=false;liverQueries=jawConstraints=liverConstraints=0;}
    phase10contact::ResidualDiagnostic worstJaw()const {return jaws.worstResidual(predicted);}
    TissueSolver(ElasticModel model,const std::vector<V>& rest,const std::vector<std::array<int,3>>& triangles,
                 const phase11::SolverSettings& options={}):
        elastic(model),settings(options),inverseMass(rest.size()),old(rest.size()),predicted(rest.size()),oldX(rest.size()),oldV(rest.size()),external(rest.size()) {
        if(settings.reference){reference=std::make_unique<phase11reference::CorotatedReference>(model);jaws.strictTarget=2e-10;}
        if(settings.hybrid){
            elastic.enableRotationReuse();
            if(settings.packedMaterial)elastic.enablePackedMaterial();
        }
        if(settings.hybrid)jaws.setContactLift([this](const std::vector<V>& load,std::vector<V>& position){
            Eigen::VectorXd rhs(3*load.size());
            for(std::size_t i=0;i<load.size();++i)rhs.segment<3>(3*i)=eigenVector(load[i]);
            const auto displacement=elastic.precondition(rhs);
            for(std::size_t i=0;i<position.size();++i)position[i]+=tissueVector(displacement[i]);
        },[this](int node){return elastic.contactColumns(node);});
        for(size_t i=0;i<rest.size();++i)inverseMass[i]=1./model.masses[i];
        for(int i:model.fixed)inverseMass[i]=0;
        jaws.setTopology(rest,triangles);
        // A cold factorization in a loaded pull would stall the input loop.
        // The adaptive integration ladder and immutable material admit reuse
        // of each exact reference mobility across resets and contact changes.
        for(int subdivisions:{1,2,4,8,16}){
            if(settings.hybrid)elastic.prepareMetric(Dt/subdivisions);
            else elastic.mobility(Dt/subdivisions);
        }
        if(settings.hybrid){
            for(int level:{1,2,3,4,5,6,7,8,10,12,16,20,22,24,25,26,27,28,29,30,31})elastic.prepareMetric((level/32.)*Dt);
            elastic.prepareNominalContactColumns(Dt);
        }
    }
    template<class Tools>void step(MO& body,Tools& tools,const phase10contact::JawFrames& previous,
              double h,double friction,const phase6collision::Collider& liver,bool committedDualLoad=false,bool releaseResolution=false,bool closingJaw=false,bool gentleApproach=false){
        auto startTime=Clock::now();
        const auto& start=body.x.getValue();const auto& velocity=body.v.getValue();
        const int n=int(start.size());
        for(int i=0;i<n;++i){old[i]=start[i];oldX[i]=eigenVector(start[i]);oldV[i]=eigenVector(velocity[i]);external[i].setZero();}
        elastic.begin(h,oldX,oldV,x);
        if(reference)reference->begin(h,oldX,oldV);
        auto gatheredAt=Clock::now();predictMs=std::chrono::duration<double,std::milli>(gatheredAt-startTime).count();
        for(int i=0;i<n;++i)predicted[i]=tissueVector(x[i]);
        const double* dense=settings.hybrid?nullptr:elastic.mobility(h);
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
        seededContacts=0;seedFraction=0.;jaws.predictorFractions={};
        const bool predictTraction=settings.hybrid && committedDualLoad;
        const bool releasedContact=releaseResolution && jawConstraints>0;
        const int predictorPasses=(predictTraction || releasedContact)?2:MaterialIterations;
        for(int pass=0;pass<predictorPasses;++pass){
            auto materialStart=Clock::now();
            std::vector<V> unconstrained;
            if(predictTraction&&pass==0)unconstrained=predicted;
            elastic.project(x,external);
            before=x;
            for(int i=0;i<n;++i)predicted[i]=tissueVector(x[i]);
            auto dualStart=Clock::now();materialMs+=std::chrono::duration<double,std::milli>(dualStart-materialStart).count();
            // The next material correction changes the contact equations.
            // Reserve the strict solve for the final, publishable geometry.
            const bool finalPass=pass==predictorPasses-1;
            const int budget=finalPass?ContactIterations:(changingGap?ClosingContactIterations:IntermediateContactIterations);
            const bool allowAcceleration=finalPass || changingGap || jawConstraints<110;
            if(!unconstrained.empty())seededContacts=jaws.predictTraction(unconstrained,predicted,seedFraction);
            jaws.beginSolveBatch(predicted);
            for(int sweep=0;sweep<budget;++sweep){
                jaws.solve(predicted,inverseMass,allowAcceleration);
                ++sweepsUsed;
                const double predictorTarget=finalPass?FinalContactTarget:IntermediateContactTarget;
                if(settings.hybrid ? jaws.belowTolerance(predicted,predictorTarget,false)
                                   : jaws.residual(predicted)<predictorTarget)break;
            }
            jaws.endSolveBatch(predicted);
            for(int i=0;i<n;++i){x[i]=eigenVector(predicted[i]);external[i]+=x[i]-before[i];}
            dualMs+=std::chrono::duration<double,std::milli>(Clock::now()-dualStart).count();
        }
        coupledProposals=coupledAccepted=0;
        correctionPasses=lineSearchBacktracks=0;correctionConverged=false;referenceLinearFailures=0;referenceRegularization=referenceLinearResidual=0;
        balanceBeforeM=balanceAfterM=balanceForceN=frictionErrorM=correctionMs=0;
        independentReferenceForceRmsN=independentReferenceForceMaximumN=0;
        if(settings.hybrid || settings.reference) {
            auto correctionStart=Clock::now();
            Positions impulse(n),trial(n);
            Positions residualStep,trialStep;
            auto gatherImpulse=[&] {
                const auto nodal=jaws.nodalPositionImpulses();
                for(int i=0;i<n;++i)impulse[i]=eigenVector(nodal[i]);
            };
            gatherImpulse();
            auto independentResidual=[&](const Positions& state,const Positions& load) {
                Eigen::VectorXd negative=-reference->residualOnly(state);
                for(int i=0;i<n;++i)if(inverseMass[i]>0)negative.segment<3>(3*i)+=load[i];
                return negative;
            };
            auto measure=[&](const Positions& state,const Positions& load,Positions* direction=nullptr) {
                if(!reference)return elastic.balance(state,load,direction);
                const Eigen::VectorXd negative=independentResidual(state,load);
                const Positions shift=elastic.precondition(negative);
                ElasticBlock::Balance value;double squared=0;int free=0;
                for(int i=0;i<n;++i)if(inverseMass[i]>0){const double f=negative.segment<3>(3*i).norm()/(h*h);squared+=f*f;++free;value.forceMaximumN=std::max(value.forceMaximumN,f);value.maximumCorrectionM=std::max(value.maximumCorrectionM,shift[i].norm());}
                value.forceRmsN=std::sqrt(squared/std::max(1,free));return value;
            };
            auto balance=measure(x,impulse,settings.hybrid?&residualStep:nullptr);
            balanceBeforeM=balance.maximumCorrectionM;
            const bool singlePath=settings.hybrid && !committedDualLoad;
            // A fully open contacting tool can still push or slide the wall.
            // During the *trial* FEM line search, solve contact only to the
            // accuracy warranted by the current material residual. Every trial
            // is scored with the original coupled merit and the final substep
            // still runs the full contact finish and all physical acceptance gates.
            const bool openJawSearch=allowOpenJawForcing && singlePath && jawConstraints>0 &&
                tools[0].closed<.5 && tools[1].closed<.5 &&
                tools[0].angle>=40.-1e-12 && tools[1].angle>=40.-1e-12 && !changingGap;
            const double contactTarget=settings.reference?2e-10:(singlePath?settings.singleContactTolerance:settings.contactTolerance);
            const int maximum=settings.reference?settings.referenceIterations:
                std::min(settings.correctionIterations,(committedDualLoad && !changingGap)?1:(releasedContact?2:(releaseResolution?1:(singlePath?3:2))));
            const double target=settings.reference?settings.referenceResidualTolerance:(singlePath?settings.singlePositionTolerance:settings.positionResidualTolerance);
            const bool useCondensed=(closingJaw || gentleApproach || releaseResolution) && settings.hybrid && jawConstraints>0;
            if(reference || useCondensed)for(int iteration=0;iteration<maximum;++iteration) {
                const auto initialErrors=jaws.coupledResiduals(predicted);
                frictionErrorM=initialErrors[1];
                if(balance.maximumCorrectionM<=target && frictionErrorM<=contactTarget && initialErrors[0]<=contactTarget)break;
                if(settings.hybrid)++coupledProposals;
                const auto local=jaws.coupledEquations(predicted,true,useCondensed);
                phase11reference::CoupledCorrection delta;bool solved=false;
                if(useCondensed){
                    solved=jaws.condensedCorrection(local,residualStep,delta.positions,delta.impulses);
                }else{
                    std::vector<phase11reference::CoupledContact> contacts;
                    contacts.reserve(local.size());
                    for(const auto& c:local)contacts.push_back({c.ids,c.bary,c.impulse,c.residual,c.positionDerivative,c.impulseDerivative});
                    for(double regularization:{0.,1e-12,1e-10,1e-8,1e-6}) {
                        try {
                            delta=reference->solveCoupledCorrection(x,contacts,regularization);
                            referenceRegularization=std::max(referenceRegularization,regularization);
                            referenceLinearResidual=std::max(referenceLinearResidual,delta.unregularizedLinearRelativeResidual);
                            if(delta.unregularizedLinearRelativeResidual<=1e-3){solved=true;break;}
                        }catch(const std::exception&){++referenceLinearFailures;}
                    }
                }
                if(!solved)break;
                const Positions origin=x;const auto originContact=jaws.iterationState();const auto originBalance=balance;
                const double oldMerit=std::max(balance.maximumCorrectionM/target,std::max(frictionErrorM,initialErrors[0])/contactTarget);
                double fraction=1;bool improved=false;
                for(int attempt=0;attempt<12;++attempt) {
                    jaws.restoreIteration(originContact);
                    Positions loads(local.size());
                    for(size_t i=0;i<loads.size();++i)loads[i]=local[i].impulse+fraction*delta.impulses[i];
                    for(int i=0;i<n;++i){trial[i]=origin[i]+fraction*delta.positions[i];predicted[i]=tissueVector(trial[i]);}
                    jaws.setCoupledImpulses(predicted,loads);gatherImpulse();
                    const auto trialBalance=measure(trial,impulse,useCondensed?&trialStep:nullptr);
                    const auto trialErrors=jaws.coupledResiduals(predicted);
                    const double contactError=std::max(trialErrors[0],trialErrors[1]);
                    const double trialMerit=std::max(trialBalance.maximumCorrectionM/target,contactError/contactTarget);
                    if(std::isfinite(trialMerit) && (trialMerit<=1 || trialMerit<oldMerit*(1-1e-4*fraction))){if(useCondensed)residualStep.swap(trialStep);x=trial;balance=trialBalance;improved=true;break;}
                    fraction*=.5;++lineSearchBacktracks;
                }
                if(!improved){x=origin;jaws.restoreIteration(originContact);balance=originBalance;for(int i=0;i<n;++i)predicted[i]=tissueVector(x[i]);gatherImpulse();break;}
                if(settings.hybrid)++coupledAccepted;
                ++correctionPasses;
            }
            if(!reference)for(int iteration=correctionPasses;iteration<maximum;++iteration) {
                const auto initialErrors=jaws.coupledResiduals(predicted);
                frictionErrorM=initialErrors[1];
                if(balance.maximumCorrectionM<=target && frictionErrorM<=contactTarget && initialErrors[0]<=contactTarget)break;
                const Positions origin=x;const auto originContact=jaws.iterationState();
                const auto originBalance=balance;
                const double oldContact=std::max(frictionErrorM,initialErrors[0]);
                const double oldMerit=std::max(balance.maximumCorrectionM/target,oldContact/contactTarget);
                // Each correction starts with exactly H_rest^-1 r. The existing
                // coupled merit test may accept it, halve it, or reject it.
                const double intermediateTarget=std::clamp(.12*balance.maximumCorrectionM,contactTarget,
                                                           std::max(contactTarget,IntermediateContactTarget));
                const bool relaxedBilateral=committedDualLoad && !changingGap;
                const double innerTarget=(openJawSearch||relaxedBilateral)?intermediateTarget:
                    (singlePath||iteration+1==maximum?contactTarget:intermediateTarget);
                const int trialSweeps=(openJawSearch||relaxedBilateral)?ClosingContactIterations:ContactIterations;
                double fraction=1.;bool improved=false;
                for(int attempt=0;attempt<8;++attempt) {
                    // Sustained opposing grippers load the wall nonlinearly.
                    // Try the damped rest-tangent direction first. A rejection
                    // still tries the original unit direction and all smaller
                    // radii. Every acceptance uses the unchanged coupled merit.
                    const double trustRadius=.25*phase10contact::Settings{}.activationDistance;
                    if(committedDualLoad && !changingGap && originBalance.maximumCorrectionM>trustRadius){
                        if(attempt==0)fraction=.5;
                        else if(attempt==1)fraction=1.;
                        else if(attempt==2)fraction=.25;
                    }
                    jaws.restoreIteration(originContact);
                    for(int i=0;i<n;++i){trial[i]=origin[i]+fraction*residualStep[i];predicted[i]=tissueVector(trial[i]);}
                    jaws.beginSolveBatch(predicted);
                    for(int sweep=0;sweep<trialSweeps;++sweep) {
                        jaws.solve(predicted,inverseMass,true);++sweepsUsed;
                        if(jaws.belowTolerance(predicted,innerTarget,true))break;
                    }
                    jaws.endSolveBatch(predicted);
                    for(int i=0;i<n;++i)trial[i]=eigenVector(predicted[i]);
                    gatherImpulse();
                    const auto trialBalance=measure(trial,impulse,&trialStep);
                    const auto trialErrors=jaws.coupledResiduals(predicted);
                    const double trialContact=std::max(trialErrors[0],trialErrors[1]);
                    const double trialMerit=std::max(trialBalance.maximumCorrectionM/target,trialContact/contactTarget);
                    if(std::isfinite(trialMerit) && (trialMerit<=1 || trialMerit<oldMerit*(1-1e-4*fraction))) {
                        residualStep.swap(trialStep);
                        x=trial;balance=trialBalance;improved=true;break;
                    }
                    fraction*=.5;++lineSearchBacktracks;
                }
                if(!improved) {
                    x=origin;jaws.restoreIteration(originContact);balance=originBalance;
                    for(int i=0;i<n;++i)predicted[i]=tissueVector(x[i]);
                    gatherImpulse();break;
                }
                ++correctionPasses;
            }
            // Rejected outer trials may leave an earlier inexact iterate as
            // the current state. Always finish with the original contact goal
            // and recompute the material residual after the full nodal lift.
            if(settings.hybrid && !jaws.belowTolerance(predicted,contactTarget,true)){
                jaws.beginSolveBatch(predicted);
                for(int sweep=0;sweep<ContactIterations;++sweep){
                    jaws.solve(predicted,inverseMass,true);
                    ++sweepsUsed;
                    if(jaws.belowTolerance(predicted,contactTarget,true))break;
                }
                jaws.endSolveBatch(predicted);
                for(int i=0;i<n;++i)x[i]=eigenVector(predicted[i]);
                gatherImpulse();
                balance=measure(x,impulse);
            }
            jaws.finish(predicted);
            if(settings.hybrid){
                const auto finalNodal=jaws.nodalPositionImpulses();bool changed=false;
                for(int i=0;i<n;++i){
                    const Vec3 finalImpulse=eigenVector(finalNodal[i]);
                    changed|=(impulse[i].array()!=finalImpulse.array()).any();
                    impulse[i]=finalImpulse;
                }
                if(changed)balance=measure(x,impulse);
            }else{gatherImpulse();balance=measure(x,impulse);}
            balanceAfterM=balance.maximumCorrectionM;balanceForceN=balance.forceRmsN;
            frictionErrorM=jaws.frictionResidual(predicted);
            if(settings.hybrid){
                const auto normal=jaws.groupResiduals(predicted);
                jawResidual=normal[0];hepaticResidual=normal[1];residual=std::max(jawResidual,hepaticResidual);
            }else residual=jaws.residual(predicted);
            correctionConverged=balanceAfterM<=target && frictionErrorM<=contactTarget && residual<=contactTarget;
            if(reference){independentReferenceForceRmsN=balance.forceRmsN;independentReferenceForceMaximumN=balance.forceMaximumN;}
            correctionMs=std::chrono::duration<double,std::milli>(Clock::now()-correctionStart).count();
            ++advanceSubsteps;if(!correctionConverged)++advanceUnconverged;
            advanceMaximumBalanceM=std::max(advanceMaximumBalanceM,balanceAfterM);
            advanceMaximumForceRmsN=std::max(advanceMaximumForceRmsN,balanceForceN);
            advanceMaximumContactM=std::max(advanceMaximumContactM,std::max(frictionErrorM,residual));
        }
        if(!settings.hybrid){
            residual=jaws.residual(predicted);
            jawResidual=jaws.residual(predicted,0);hepaticResidual=jaws.residual(predicted,1);
        }
        if(!settings.hybrid)jaws.finish(predicted);
        jaws.publish(tools,h);
        if(settings.hybrid)jaws.rememberLoads(predicted);
        auto out=start,vel=velocity;
        for(int i=0;i<n;++i){out[i]=predicted[i];vel[i]=(out[i]-old[i])/h;}
        body.x.setValue(out);body.v.setValue(vel);body.xfree.setValue(out);body.vfree.setValue(vel);
        sampled=true;
    }
};
}
