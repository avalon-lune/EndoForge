#include "PackedMaterial.h"
#include <immintrin.h>
#include <limits>

namespace phase10::packed {
namespace {
// Each component holds the corresponding double from four consecutive elements.
struct Four {
    __m256d v;
    Four() = default;
    explicit Four(double x):v(_mm256_set1_pd(x)){}
    explicit Four(__m256d x):v(x){}
};
inline Four operator+(Four a,Four b){return Four(_mm256_add_pd(a.v,b.v));}
inline Four operator-(Four a,Four b){return Four(_mm256_sub_pd(a.v,b.v));}
inline Four operator*(Four a,Four b){return Four(_mm256_mul_pd(a.v,b.v));}
inline Four operator/(Four a,Four b){return Four(_mm256_div_pd(a.v,b.v));}
inline Four load(const double* a){return Four(_mm256_loadu_pd(a));}
inline void store(double* a,Four v){_mm256_storeu_pd(a,v.v);}
inline Four choose(__m256d mask,Four yes,Four no){return Four(_mm256_blendv_pd(no.v,yes.v,mask));}

struct Matrix4 { Four a[3][3]; };

Four gather(const Displacement* u,const int ids[4],int axis){
    return Four(_mm256_set_pd(u[ids[3]][axis],u[ids[2]][axis],u[ids[1]][axis],u[ids[0]][axis]));
}
Matrix4 gradient(const TetBlock& block,const Displacement* u){
    Matrix4 f;
    for(int row=0;row<3;++row){
        Four corner=gather(u,block.ids[0],row);
        for(int col=0;col<3;++col)f.a[row][col]=Four(row==col?1.:0.);
        for(int i=1;i<4;++i){
            Four d=gather(u,block.ids[i],row)-corner;
            for(int col=0;col<3;++col)f.a[row][col]=f.a[row][col]+d*load(block.gradient[i][col]);
        }
    }
    return f;
}
Matrix4 cofactor(const Matrix4& f){
    Matrix4 c;
    for(int col=0;col<3;++col)for(int row=0;row<3;++row){
        const int r1=(row+1)%3,r2=(row+2)%3,c1=(col+1)%3,c2=(col+2)%3;
        c.a[row][col]=f.a[r1][c1]*f.a[r2][c2]-f.a[r2][c1]*f.a[r1][c2];
    }
    return c;
}
unsigned polar(Matrix4& r){
    const Four one(1.),half(.5),maximum(std::numeric_limits<double>::max()),limit(1e-17);
    __m256d active=_mm256_cmp_pd(one.v,one.v,_CMP_EQ_OQ);
    unsigned failures=0;
    for(int k=0;k<8;++k){
        const auto c=cofactor(r);
        const Four det=r.a[0][0]*c.a[0][0]+(r.a[1][0]*c.a[1][0]+r.a[2][0]*c.a[2][0]);
        // Send near-threshold decisions to the original Eigen arithmetic.
        const __m256d valid=_mm256_and_pd(_mm256_cmp_pd(det.v,Four(1.001e-9).v,_CMP_GT_OQ),
                                          _mm256_cmp_pd(det.v,maximum.v,_CMP_LE_OQ));
        failures|=_mm256_movemask_pd(_mm256_andnot_pd(valid,active));
        active=_mm256_and_pd(active,valid);
        if(!_mm256_movemask_pd(active))break;
        const Four divisor=choose(active,det,one);
        Four change(0.);
        for(int col=0;col<3;++col)for(int row=0;row<3;++row){
            const Four current=r.a[row][col];
            const Four next=half*(current+c.a[row][col]/divisor);
            const Four diff=next-current;
            change=change+diff*diff;
            r.a[row][col]=choose(active,next,current);
        }
        const __m256d nearLimit=_mm256_and_pd(_mm256_cmp_pd(change.v,Four(.999999e-17).v,_CMP_GE_OQ),
                                              _mm256_cmp_pd(change.v,Four(1.000001e-17).v,_CMP_LE_OQ));
        failures|=_mm256_movemask_pd(_mm256_and_pd(nearLimit,active));
        active=_mm256_andnot_pd(_mm256_or_pd(nearLimit,_mm256_cmp_pd(change.v,limit.v,_CMP_LT_OQ)),active);
        if(!_mm256_movemask_pd(active))break;
    }
    return failures;
}
Matrix4 corotatedStrain(const Matrix4& f,const Matrix4& r){
    Matrix4 local,s;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)
        local.a[i][j]=r.a[0][i]*f.a[0][j]+(r.a[1][i]*f.a[1][j]+r.a[2][i]*f.a[2][j]);
    for(int i=0;i<3;++i)for(int j=i;j<3;++j)
        s.a[j][i]=s.a[i][j]=Four(.5)*(local.a[i][j]+local.a[j][i])-Four(i==j?1.:0.);
    return s;
}
}

unsigned history(TetBlock& block,const Displacement* u,bool reuseRotation){
    const Matrix4 f=gradient(block,u);
    Matrix4 rotation=f;
    unsigned failures=0;
    if(reuseRotation){
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)rotation.a[i][j]=load(block.rotation[i][j]);
    }else{
        failures=polar(rotation);
    }
    const Matrix4 strain=corotatedStrain(f,rotation);
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)store(block.previousStrain[i][j],strain.a[i][j]);
    return failures;
}
unsigned force(TetBlock& block,const Displacement* u,const Parameters& p,ForceBlock& output){
    const Matrix4 f=gradient(block,u);
    Matrix4 rotation=f;
    unsigned failures=polar(rotation);
    Matrix4 strain=corotatedStrain(f,rotation);
    const Four damping(p.dampingOverH),twiceMu(p.twiceMu),lame(p.lame);
    for(int i=0;i<3;++i)for(int j=0;j<3;++j){
        store(block.rotation[i][j],rotation.a[i][j]);
        strain.a[i][j]=strain.a[i][j]+damping*(strain.a[i][j]-load(block.previousStrain[i][j]));
    }
    const Four pressure=lame*(strain.a[0][0]+(strain.a[1][1]+strain.a[2][2]));
    for(int i=0;i<3;++i)for(int j=0;j<3;++j){
        strain.a[i][j]=twiceMu*strain.a[i][j];
        if(i==j)strain.a[i][j]=strain.a[i][j]+pressure;
    }
    const Four determinant=f.a[0][0]*(f.a[1][1]*f.a[2][2]-f.a[1][2]*f.a[2][1])
                          -f.a[0][1]*(f.a[1][0]*f.a[2][2]-f.a[1][2]*f.a[2][0])
                          +f.a[0][2]*(f.a[1][0]*f.a[2][1]-f.a[1][1]*f.a[2][0]);
    const __m256d compressed=_mm256_cmp_pd(determinant.v,Four(.38).v,_CMP_LT_OQ);
    Matrix4 stress;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)
        stress.a[i][j]=rotation.a[i][0]*strain.a[0][j]+
                      (rotation.a[i][1]*strain.a[1][j]+rotation.a[i][2]*strain.a[2][j]);
    if(_mm256_movemask_pd(compressed)){
        const Matrix4 cof=cofactor(f);
        const Four strength=Four(p.barrier)*(determinant-Four(.38));
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)
            stress.a[i][j]=choose(compressed,stress.a[i][j]+strength*cof.a[i][j],stress.a[i][j]);
    }
    const Four scale=Four(p.minusHSquared)*load(block.volume);
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)stress.a[i][j]=scale*stress.a[i][j];
    for(int node=0;node<4;++node)for(int i=0;i<3;++i){
        const Four impulse=stress.a[i][0]*load(block.gradient[node][0])+
                          (stress.a[i][1]*load(block.gradient[node][1])+stress.a[i][2]*load(block.gradient[node][2]));
        store(output.impulses[node][i],impulse);
    }
    return failures;
}
}
