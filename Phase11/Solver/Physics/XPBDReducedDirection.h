#pragma once
#include <Eigen/Dense>
#include <vector>

namespace phase10dual {
// Eliminate the rows of the Coulomb projection derivative whose solution is
// algebraic. In particular, sliding fixes the radial tangent increment from
// the normal increment; only the change of slip direction is an unknown.
class ReducedDirection {
    struct Column { int index; Eigen::Vector3d trial,test; double scale; };
    std::vector<Column> basis;
    Eigen::VectorXd offset,rhs;
    Eigen::MatrixXd matrix;
public:
    ReducedDirection(const Eigen::MatrixXd& d,const Eigen::MatrixXd& jac,const Eigen::VectorXd& z,
                     const Eigen::VectorXd& u,const Eigen::VectorXd& f,double mu):
        offset(Eigen::VectorXd::Zero(z.size())){
        for(int i=0;i<z.size();i+=3){
            const double mn=std::max(1e-12,d(i,i)),mt=std::max(1e-12,.5*(d(i+1,i+1)+d(i+2,i+2)));
            const bool normalActive=z[i]*mn>u[i];
            const Eigen::Vector2d tangent=z.segment<2>(i+1)-u.segment<2>(i+1)/mt;
            const double len=tangent.norm(),radius=mu*std::max(0.,z[i]);
            const bool stick=len<radius;
            Eigen::Vector2d radial=Eigen::Vector2d::Zero();
            if(len>1e-26)radial=tangent/len;
            const double slope=z[i]>0?mu:0.;
            Eigen::Vector3d normal=Eigen::Vector3d::UnitX();
            if(!stick)normal.tail<2>()=slope*radial;
            if(normalActive)basis.push_back({i,normal,Eigen::Vector3d::UnitX(),1./mn});
            else offset[i]=-z[i];
            if(stick){
                basis.push_back({i,Eigen::Vector3d::UnitY(),Eigen::Vector3d::UnitY(),1./mt});
                basis.push_back({i,Eigen::Vector3d::UnitZ(),Eigen::Vector3d::UnitZ(),1./mt});
            }else if(radius>0&&len>1e-26){
                offset.segment<2>(i+1)=radial*(slope*offset[i]-radial.dot(f.segment<2>(i+1))/mt);
                Eigen::Vector3d turn(0.,-radial.y(),radial.x());
                basis.push_back({i,turn,turn,1./mt});
            }else{
                offset.segment<2>(i+1)=slope*offset[i]*radial-f.segment<2>(i+1)/mt;
            }
        }
        const int size=int(basis.size());rhs.resize(size);matrix.resize(size,size);
        Eigen::VectorXd fullRhs=-f-jac*offset;
        Eigen::MatrixXd responses(z.size(),size);
        for(int a=0;a<size;++a){
            const auto& v=basis[a];responses.col(a).noalias()=jac.middleCols<3>(v.index)*(v.scale*v.trial);
        }
        for(int a=0;a<size;++a){
            const auto& v=basis[a];rhs[a]=v.test.dot(fullRhs.segment<3>(v.index));
            matrix.row(a).noalias()=v.test.transpose()*responses.middleRows<3>(v.index);
        }
    }
    Eigen::VectorXd solve(double regularization)const{
        Eigen::VectorXd direction=offset;if(basis.empty())return direction;
        Eigen::MatrixXd shifted=matrix;
        shifted.diagonal().array()+=regularization;
        Eigen::VectorXd coordinates=shifted.partialPivLu().solve(rhs);
        for(int a=0;a<int(basis.size());++a){
            const auto& v=basis[a];direction.segment<3>(v.index)+=v.trial*(v.scale*coordinates[a]);
        }
        return direction;
    }
};
}
