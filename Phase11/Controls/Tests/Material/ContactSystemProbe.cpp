#include "../../Physics/XPBDDualNewton.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// Reproduce a frozen development contact block without a renderer or time loop.
int main(int argc,char** argv){
    if(argc<2||argc>3)return 2;
    nlohmann::json sample;std::ifstream in(argv[1]);in>>sample;
    const auto& rows=sample.at("D");const int dim=int(rows.size());
    Eigen::MatrixXd d(dim,dim);Eigen::VectorXd free(dim),z(dim),f;
    for(int i=0;i<dim;++i){
        for(int j=0;j<dim;++j)d(i,j)=rows[i][j].get<double>();
        free[i]=sample.at("free")[i].get<double>();z[i]=sample.at("z")[i].get<double>();
    }
    const double mu=sample.at("mu");
    const auto ids=sample.at("selected_contact_indices").get<std::vector<int>>();
    std::vector<int> active=ids;
    if(dim/3!=sample.at("candidate_count").get<int>()){
        active.resize(dim/3);for(int i=0;i<dim/3;++i)active[i]=i;
    }
    const auto start=std::chrono::steady_clock::now();
    for(int round=0;round<6;++round){
        phase10dual::evaluate(d,free,z,mu,f,nullptr);
        std::cout<<"round "<<round<<" active "<<active.size()<<" maximum natural residual (um) "<<f.cwiseAbs().maxCoeff()*1e6<<"\n";
        if(f.cwiseAbs().maxCoeff()<5.e-7)break;
        const int n=int(active.size())*3;
        Eigen::VectorXd current(n),u(n),next;
        const Eigen::VectorXd fullU=free+d*z;
        Eigen::MatrixXd small(n,n);
        for(int a=0;a<n/3;++a){
            current.segment<3>(3*a)=z.segment<3>(3*active[a]);u.segment<3>(3*a)=fullU.segment<3>(3*active[a]);
            for(int b=0;b<n/3;++b)small.block<3,3>(3*a,3*b)=d.block<3,3>(3*active[a],3*active[b]);
        }
        bool changed;
        if(argc==3&&std::string(argv[2])=="patch"){
            std::vector<int> labels(active.size(),-1);
            const bool selectedOnly=dim/3!=sample.at("candidate_count").get<int>();
            for(int i=0;i<n/3;++i){
                int id=selectedOnly?ids[active[i]]:active[i];
                labels[i]=sample.at("contacts")[id].at("tool").get<int>();
            }
            for(int i=0;i<n/3;++i)if(labels[i]<0){
                double score=-1.;int group=0;
                for(int j=0;j<n/3;++j)if(labels[j]>=0){
                    const double strength=small.block<3,3>(3*i,3*j).squaredNorm()/
                        std::max(1e-30,small.block<3,3>(3*j,3*j).norm());
                    if(strength>score){score=strength;group=labels[j];}
                }
                labels[i]=group;
            }
            changed=phase10dual::solvePatches(small,u-small*current,current,mu,labels,next);
        }else if(argc==3){
            changed=phase10dual::projectedSweeps(small,u-small*current,current,mu,next,96,1e-7,std::stod(argv[2]));
        }else{
            changed=phase10dual::solve(small,u-small*current,current,mu,next,1e-7);
        }
        if(changed){
            for(int a=0;a<n/3;++a)z.segment<3>(3*active[a])=next.segment<3>(3*a);
        }
        phase10dual::evaluate(d,free,z,mu,f,nullptr);
        for(int i=0;i<dim/3;++i)if(f.segment<3>(3*i).cwiseAbs().maxCoeff()>5e-7&&std::find(active.begin(),active.end(),i)==active.end())active.push_back(i);
    }
    phase10dual::evaluate(d,free,z,mu,f,nullptr);
    std::cout<<"elapsed_ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()
             <<" final_residual_um "<<f.cwiseAbs().maxCoeff()*1e6<<"\n";return 0;
}
