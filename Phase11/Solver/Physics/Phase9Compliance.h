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
#include <emmintrin.h>
#include <sofa/component/linearsolver/direct/SparseLDLSolver.h>
#include <sofa/simulation/task/MainTaskSchedulerFactory.h>
#include <sofa/simulation/task/ParallelForEach.h>

// SOFA's sparse LDL factors and constraint Jacobian. Four independent
// right-hand sides share each sparse coefficient load. SSE2 lanes operate on
// different constraints, never on successive terms of the same dot product.
using Phase9LDLBase = sofa::component::linearsolver::direct::SparseLDLSolver<
    sofa::linearalgebra::CompressedRowSparseMatrix<sofa::type::Mat<3,3,double>>,
    sofa::linearalgebra::FullVector<double>>;
class Phase9Compliance final : public Phase9LDLBase {
public:
    SOFA_CLASS(Phase9Compliance, Phase9LDLBase);
    bool addJMInvJtLocal(Matrix* matrix, ResMatrixType* result, const JMatrixType* jacobian, SReal factor) override {
        if (!this->isComponentStateValid() || !jacobian->rowSize()) return true;
        auto* data=static_cast<InvertData*>(this->getMatrixInvertData(matrix));
        auto* pool=sofa::simulation::MainTaskSchedulerFactory::createInRegistry();
        if (!data || data->n<=0 || !pool || !d_parallelInverseProduct.getValue())
            return Phase9LDLBase::addJMInvJtLocal(matrix,result,jacobian,factor);
        std::vector<sofa::SignedIndex> rows;
        for(auto it=jacobian->begin();it!=jacobian->end();++it)rows.push_back(it->first);
        if(rows.size()<8) return Phase9LDLBase::addJMInvJtLocal(matrix,result,jacobian,factor);
        const size_t n=data->n, groups=(rows.size()+3)/4;
        transformed.assign(groups*n,ColumnGroup{});
        scaled.resize(groups*n);
        size_t local=0;
        for(auto row=jacobian->begin();row!=jacobian->end();++row,++local)
            for(const auto& [col,v]:row->second)
                transformed[(local/4)*n+data->invperm[col]].value[local%4]=v;

        sofa::simulation::parallelForEach(*pool,size_t{0},groups,[&](size_t group){
            auto* x=transformed.data()+group*n;
            auto* dx=scaled.data()+group*n;
            for(size_t i=0;i<n;++i){
                auto a=_mm_load_pd(x[i].value), b=_mm_load_pd(x[i].value+2);
                for(int p=data->LT_colptr[i];p<data->LT_colptr[i+1];++p){
                    const auto coeff=_mm_set1_pd(data->LT_values[p]);
                    const auto* prev=x[data->LT_rowind[p]].value;
                    a=_mm_sub_pd(a,_mm_mul_pd(coeff,_mm_load_pd(prev)));
                    b=_mm_sub_pd(b,_mm_mul_pd(coeff,_mm_load_pd(prev+2)));
                }
                _mm_store_pd(x[i].value,a);
                _mm_store_pd(x[i].value+2,b);
                const auto inv=_mm_set1_pd(data->invD[i]);
                _mm_store_pd(dx[i].value,_mm_mul_pd(a,inv));
                _mm_store_pd(dx[i].value+2,_mm_mul_pd(b,inv));
            }
        });
        tiles.clear();
        for(size_t i=0;i<groups;++i)
            for(size_t j=0;j<=i;++j) tiles.push_back({i,j,{}});
        sofa::simulation::parallelForEach(*pool,size_t{0},tiles.size(),[&](size_t index){
            auto& tile=tiles[index];
            const auto* x=transformed.data()+tile.i*n;
            const auto* dx=scaled.data()+tile.j*n;
            for(size_t j=0;j<4 && tile.j*4+j<rows.size();++j){
                auto a=_mm_setzero_pd(), b=_mm_setzero_pd();
                for(size_t k=0;k<n;++k){
                    const auto value=_mm_set1_pd(dx[k].value[j]);
                    a=_mm_add_pd(a,_mm_mul_pd(value,_mm_load_pd(x[k].value)));
                    b=_mm_add_pd(b,_mm_mul_pd(value,_mm_load_pd(x[k].value+2)));
                }
                const auto f=_mm_set1_pd(factor);
                _mm_store_pd(tile.product[j].value,_mm_mul_pd(f,a));
                _mm_store_pd(tile.product[j].value+2,_mm_mul_pd(f,b));
            }
        });
        for(const auto& tile:tiles)
            for(size_t j=0;j<4 && tile.j*4+j<rows.size();++j)
                for(size_t i=0;i<4 && tile.i*4+i<rows.size();++i){
                    if(tile.i==tile.j && i<j) continue;
                    auto row=rows[tile.j*4+j], col=rows[tile.i*4+i];
                    const auto value=tile.product[j].value[i];
                    result->add(row,col,value);
                    if(row!=col)result->add(col,row,value);
                }
        return true;
    }
private:
    struct alignas(16) ColumnGroup { double value[4]{}; };
    struct Tile { size_t i,j; ColumnGroup product[4]; };
    std::vector<ColumnGroup> transformed,scaled;
    std::vector<Tile> tiles;
};
