#pragma once
#include "Phase6FEM.h"
#include <map>
#include <sofa/simulation/task/MainTaskSchedulerFactory.h>
#include <sofa/simulation/task/ParallelForEach.h>

// Exact reuse of each element's local J*K*J^T, not a frozen global tangent.
// Current corotational R is applied every call. Both local inputs are compared
// exactly, so any rest/material/topology update invalidates the cached product.
// The compression-only term below contributes separately to the implicit solve.
class Phase9FEM : public Phase6FEM {
public:
    SOFA_CLASS(Phase9FEM,Phase6FEM);
    struct Entry {StrainDisplacement strain;MaterialStiffness material;StiffnessMatrix local;bool valid=false;};
    std::vector<Entry> localCache;
    using NodePair=std::pair<unsigned,unsigned>;
    std::vector<std::array<unsigned,4>> patternElements;
    std::vector<std::array<size_t,16>> elementSlots;
    std::vector<NodePair> blockNodes;
    std::vector<Mat3> assembledBlocks;
    std::vector<StiffnessMatrix> rotatedElements;
    static constexpr double compressionOnset=.38, compressionBulkMultiplier=8.;
    double compressionModulusPa=0;
    struct CompressedElement {
        std::array<unsigned,4> nodes;
        std::array<V,4> gradient;
        double weight;
    };
    std::vector<CompressedElement> compressed;
    void invalidate(){localCache.clear();patternElements.clear();elementSlots.clear();blockNodes.clear();assembledBlocks.clear();compressed.clear();}
    // Compression energy per reference tet is V0*K/2 * max(0, onset-J)^2.
    // Add its force to SOFA's corotational response. For the implicit tangent
    // use the positive-semidefinite Gauss-Newton stiffness K*V0*gradJ*gradJ^T.
    // No nodal positions, velocities, masses or contact impulses are projected.
    void addForce(const sofa::core::MechanicalParams* params,DataVecDeriv& output,
                  const DataVecCoord& positions,const DataVecDeriv& velocity) override {
        Phase6FEM::addForce(params,output,positions,velocity);
        compressed.clear();
        if(compressionModulusPa<=0)return;
        const auto& x=positions.getValue();
        const auto& rest=this->mstate->read(sofa::core::vec_id::read_access::restPosition)->getValue();
        auto& force=*output.beginEdit();
        for(const auto& n:*_indexedElements){
            const V a=x[n[1]]-x[n[0]],b=x[n[2]]-x[n[0]],c=x[n[3]]-x[n[0]];
            const double reference=dot3(rest[n[1]]-rest[n[0]],cross3(rest[n[2]]-rest[n[0]],rest[n[3]]-rest[n[0]]));
            const double ratio=dot3(a,cross3(b,c))/reference;
            if(ratio>=compressionOnset)continue;
            CompressedElement element{};
            for(int i=0;i<4;++i)element.nodes[i]=n[i];
            element.gradient[1]=cross3(b,c)/reference;
            element.gradient[2]=cross3(c,a)/reference;
            element.gradient[3]=cross3(a,b)/reference;
            element.gradient[0]=-(element.gradient[1]+element.gradient[2]+element.gradient[3]);
            element.weight=compressionModulusPa*std::abs(reference)/6.;
            for(int i=0;i<4;++i)force[n[i]]+=element.gradient[i]*(element.weight*(compressionOnset-ratio));
            compressed.push_back(element);
        }
        output.endEdit();
    }
    void addDForce(const sofa::core::MechanicalParams* params,DataVecDeriv& output,
                   const DataVecDeriv& increment) override {
        Phase6FEM::addDForce(params,output,increment);
        if(compressed.empty())return;
        const auto& dx=increment.getValue();
        auto& df=*output.beginEdit();
        const double factor=sofa::core::mechanicalparams::kFactorIncludingRayleighDamping(params,this->rayleighStiffness.getValue());
        for(const auto& element:compressed){
            double dJ=0;
            for(int i=0;i<4;++i)dJ+=dot3(element.gradient[i],dx[element.nodes[i]]);
            for(int i=0;i<4;++i)df[element.nodes[i]]-=element.gradient[i]*(factor*element.weight*dJ);
        }
        output.endEdit();
    }
    template<class Emit> void compressionBlocks(Emit emit)const{
        for(const auto& element:compressed)for(int a=0;a<4;++a)for(int b=0;b<4;++b){
            Mat3 block;
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)
                block(i,j)=-element.weight*element.gradient[a][i]*element.gradient[b][j];
            emit(element.nodes[a]*3,element.nodes[b]*3,block);
        }
    }
    void addKToMatrix(sofa::linearalgebra::BaseMatrix* matrix,double factor,unsigned int& offset) override{
        Phase6FEM::addKToMatrix(matrix,factor,offset);
        compressionBlocks([&](unsigned row,unsigned column,const Mat3& block){
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)matrix->add(offset+row+i,offset+column+j,factor*block(i,j));
        });
    }
    void init()override{Phase6FEM::init();invalidate();}
    void reinit()override{Phase6FEM::reinit();invalidate();}
    void handleTopologyChange()override{Phase6FEM::handleTopologyChange();invalidate();}
    StiffnessMatrix elementMatrix(size_t id)override{
        if(localCache.size()!=_indexedElements->size())localCache.resize(_indexedElements->size());
        auto& cache=localCache[id];const auto& strain=strainDisplacements[id];const auto& material=materialsStiffnesses[id];
        bool equal=cache.valid;
        if(equal)for(int r=0;r<12&&equal;r++)for(int c=0;c<6;c++)if(cache.strain(r,c)!=strain(r,c)){equal=false;break;}
        if(equal)for(int r=0;r<6&&equal;r++)for(int c=0;c<6;c++)if(cache.material(r,c)!=material(r,c)){equal=false;break;}
        if(!equal){
            sofa::type::MatNoInit<6,12,double> transpose;transpose.transpose(strain);
            cache.local=strain*material*transpose;cache.strain=strain;cache.material=material;cache.valid=true;
        }
        if(method==SMALL)return cache.local;
        const auto& rotation=rotations[id];Mat3 rt;rt.transpose(rotation);StiffnessMatrix result;
        for(int a=0;a<4;a++)for(int b=0;b<4;b++){
            Mat3 block;cache.local.getsub(a*3,b*3,block);const Mat3 rotated=(rotation*block)*rt;
            for(int r=0;r<3;r++)for(int c=0;c<3;c++)result(a*3+r,b*3+c)=rotated(r,c);
        }
        return result;
    }
    void preparePattern(){
        const auto& elements=*_indexedElements;
        bool equal=patternElements.size()==elements.size();
        if(equal)for(size_t i=0;i<elements.size()&&equal;i++)for(int k=0;k<4;k++)if(patternElements[i][k]!=elements[i][k]){equal=false;break;}
        if(equal)return;
        patternElements.resize(elements.size());elementSlots.resize(elements.size());blockNodes.clear();
        std::map<NodePair,size_t> slots;
        for(size_t i=0;i<elements.size();i++){
            for(int k=0;k<4;k++)patternElements[i][k]=elements[i][k];
            for(int a=0;a<4;a++)for(int b=0;b<4;b++){
                const NodePair key{elements[i][a],elements[i][b]};
                const auto [it,inserted]=slots.emplace(key,slots.size());
                if(inserted)blockNodes.push_back(key);
                elementSlots[i][a*4+b]=it->second;
            }
        }
        assembledBlocks.resize(blockNodes.size());
    }
    void assembleBlocks(){
        preparePattern();for(auto& block:assembledBlocks)block.clear();
        // Accumulate each node-pair block in the original element order. All
        // couplings remain; only repeated sparse-container insertions vanish.
        const size_t count=_indexedElements->size();
        localCache.resize(count);
        rotatedElements.resize(count);
        // The graph already owns a shared SOFA scheduler. Only independent
        // element products run concurrently. Reduction into shared node pairs
        // is ordered exactly as in the original stiffness assembly.
        auto* scheduler=sofa::simulation::MainTaskSchedulerFactory::createInRegistry();
        if(scheduler && scheduler->getThreadCount()>1 && count>=256){
            sofa::simulation::parallelForEach(*scheduler,size_t{0},count,
                [this](size_t id){rotatedElements[id]=elementMatrix(id);});
        }else{
            for(size_t id=0;id<count;++id)rotatedElements[id]=elementMatrix(id);
        }
        for(size_t id=0;id<count;++id){
            const auto& stiffness=rotatedElements[id];
            for(int a=0;a<4;a++)for(int b=0;b<4;b++){
                Mat3 block;stiffness.getsub(a*3,b*3,block);
                assembledBlocks[elementSlots[id][a*4+b]]-=block;
            }
        }
    }
    void buildStiffnessMatrix(sofa::core::behavior::StiffnessMatrix* matrix)override{
        assembleBlocks();
        auto derivative=matrix->getForceDerivativeIn(this->mstate).withRespectToPositionsIn(this->mstate);
        for(size_t i=0;i<blockNodes.size();i++)derivative(blockNodes[i].first*3,blockNodes[i].second*3)+=assembledBlocks[i];
        compressionBlocks([&](unsigned row,unsigned column,const Mat3& block){derivative(row,column)+=block;});
    }
    std::pair<double,double> compareWithSofaReference()override{
        auto result=Phase6FEM::compareWithSofaReference();assembleBlocks();
        // Independent direct global accumulation of SOFA's reference matrices
        // also checks the new sparse assembly pattern, signs and summation.
        std::map<NodePair,Mat3> reference;
        for(size_t id=0;id<_indexedElements->size();id++){
            Transformation rotation;if(method==SMALL)rotation.identity();else rotation=rotations[id];
            StiffnessMatrix first,expected;computeStiffnessMatrix(first,expected,materialsStiffnesses[id],strainDisplacements[id],rotation);
            const auto& element=(*_indexedElements)[id];
            for(int a=0;a<4;a++)for(int b=0;b<4;b++){
                const NodePair key{element[a],element[b]};
                auto [it,inserted]=reference.try_emplace(key);if(inserted)it->second.clear();
                for(int r=0;r<3;r++)for(int c=0;c<3;c++)it->second(r,c)-=expected(a*3+r,b*3+c);
            }
        }
        if(reference.size()!=blockNodes.size())throw std::runtime_error("Phase9 sparse assembly pattern differs from SOFA reference");
        double error=0,scale=0;
        for(size_t i=0;i<blockNodes.size();i++){
            const auto& expected=reference.at(blockNodes[i]);
            for(int r=0;r<3;r++)for(int c=0;c<3;c++){
                error=std::max(error,std::abs(expected(r,c)-assembledBlocks[i](r,c)));
                scale=std::max(scale,std::abs(expected(r,c)));
            }
        }
        result.first=std::max(result.first,error);result.second=std::max(result.second,error/std::max(1.,scale));return result;
    }
};
