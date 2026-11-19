/******************************************************************************
*                 SOFA, Simulation Open-Framework Architecture                *
*                    (c) 2006 INRIA, USTL, UJF, CNRS, MGH                     *
*                                                                             *
* This program is free software; you can redistribute it and/or modify it     *
* under the terms of the GNU Lesser General Public License as published by    *
* the Free Software Foundation; either version 2.1 of the License, or (at     *
* your option) any later version.                                             *
*                                                                             *
* This program is distributed in the hope that it will be useful, but WITHOUT *
* ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or       *
* FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License *
* for more details.                                                           *
*                                                                             *
* You should have received a copy of the GNU Lesser General Public License    *
* along with this program. If not, see <http://www.gnu.org/licenses/>.        *
*******************************************************************************
* Authors: The SOFA Team and external contributors (see Authors.txt)          *
*                                                                             *
* Contact information: contact@sofa-framework.org                             *
******************************************************************************/
#pragma once

#include <sofa/component/constraint/lagrangian/solver/NNCGConstraintSolver.h>
#include <sofa/component/constraint/lagrangian/solver/GenericConstraintSolver.h>
#include <sofa/helper/ScopedAdvancedTimer.h>

namespace sofa::component::constraint::lagrangian::solver
{
// The Phase9 friction law uses three rows per contact. Keep SOFA's sequential
// Gauss-Seidel block order and its original per-row floating-point order. Each
// row accumulator fits in a register; no heap allocation occurs inside a sweep.
// Other constraint types and solver configurations use the SDK implementation.
class Phase9ContactSolver final : public NNCGConstraintSolver
{
public:
    SOFA_CLASS(Phase9ContactSolver, NNCGConstraintSolver);
protected:
    void doSolve(GenericConstraintProblem* p, SReal timeout = 0) override
    {
        const int n = p->getDimension();
        if (!n || n % 3 || !p->allVerified || p->sor != 1 || timeout != 0)
            return NNCGConstraintSolver::doSolve(p, timeout);
        for (int j=0;j<n;j+=3)
            if (!p->constraintsResolutions[j] || p->constraintsResolutions[j]->getNbLines()!=3)
                return NNCGConstraintSolver::doSolve(p, timeout);

        SCOPED_TIMER("NonsmoothNonlinearConjugateGradient");
        auto* force=p->getF(); auto* free=p->getDfree(); auto** w=p->getW();
        auto* d=p->_d.ptr();
        auto& lam=p->m_lam; auto& prev=p->m_deltaF; auto& delta=p->m_deltaF_new; auto& direction=p->m_p;
        for (auto* v : {&lam,&prev,&delta,&direction}) { v->clear(); v->resize(n); }
        for (int j=0;j<n;j+=3) p->constraintsResolutions[j]->init(j,w,force);
        SReal error=0;
        auto sweep=[&](bool measure) {
            bool verified=true;
            for(int j=0;j<n;j+=3) {
                const SReal old[3]={force[j],force[j+1],force[j+2]};
                const SReal* x=w[j]; const SReal* y=w[j+1]; const SReal* z=w[j+2];
                SReal a=free[j], b=free[j+1], c=free[j+2];
                for(int k=0;k<n;++k) {
                    const SReal f=force[k];
                    a+=x[k]*f; b+=y[k]*f; c+=z[k]*f;
                }
                d[j]=a; d[j+1]=b; d[j+2]=c;
                auto* resolution=p->constraintsResolutions[j];
                resolution->resolution(j,w,d,force,free);
                if (measure) {
                    SReal e=0;
                    for(int l=0;l<3;++l) {
                        SReal square=0;
                        for(int m=0;m<3;++m) {
                            const SReal term=w[j+l][j+m]*(force[j+m]-old[m]);
                            square+=term*term;
                        }
                        const SReal line=std::sqrt(square);
                        if(line>p->tolerance) verified=false;
                        e+=line;
                    }
                    const SReal local=resolution->getTolerance();
                    if(local!=0) { if(e>local) verified=false; e*=p->tolerance/local; }
                    error+=e;
                }
            }
            return verified;
        };
        std::copy_n(force,n,lam.ptr());
        sweep(false);
        for(int j=0;j<n;++j) { prev[j]=-(force[j]-lam[j]); direction[j]=-prev[j]; }
        int iterations=0;
        bool converged=false;
        for(int i=1;i<d_maxIt.getValue();++i) {
            ++iterations;
            std::copy_n(force,n,lam.ptr());
            error=0;
            if(sweep(true)) { converged=true; break; }
            for(int j=0;j<n;++j) delta[j]=-(force[j]-lam[j]);
            const SReal beta=delta.dot(delta)/prev.dot(prev);
            prev.eq(delta,1);
            if(beta>1) { direction.clear(); direction.resize(n); }
            else for(int j=0;j<n;++j) {
                force[j]+=beta*direction[j];
                direction[j]=beta*direction[j]-prev[j];
            }
            if(delta.norm()<p->tolerance) break;
        }
        p->result_output(this,force,error,iterations,converged);
    }
};
}
