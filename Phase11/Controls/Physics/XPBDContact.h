#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <chrono>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include <Eigen/QR>
#include "XPBDLocalCoulomb.h"
#if __has_include("XPBDDualNewton.h")
#include "XPBDDualNewton.h"
#define PHASE10_CONTACT_HAS_DUAL_NEWTON 1
#else
#define PHASE10_CONTACT_HAS_DUAL_NEWTON 0
#endif

// V and JawPose are the production SOFA Vec3d coordinate and prescribed jaw
// frame, defined before this header. Lengths are metres, masses kilograms.
namespace phase10contact {
using Face=std::array<int,3>;
using JawFrames=std::array<std::array<JawPose,2>,2>;
inline double dot(const V&a,const V&b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline V cross(const V&a,const V&b){return V(a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]);}
inline double norm(const V&a){return std::sqrt(dot(a,a));}
inline V normalized(const V&a){const double n=norm(a);return n>1e-15?a/n:V(0,0,0);}
inline V local(const JawPose&p,const V&v){const V d=v-p.center;return V(dot(d,p.axis),dot(d,p.side),dot(d,p.normal));}
inline V direction(const JawPose&p,const V&v){return p.axis*v[0]+p.side*v[1]+p.normal*v[2];}
inline V world(const JawPose&p,const V&v){return p.center+direction(p,v);}
inline V halfExtents(){return V(JawL*.5,JawW*.5,JawT*.5);}
inline V clampBox(const V&p){const V h=halfExtents();return V(std::clamp(p[0],-h[0],h[0]),std::clamp(p[1],-h[1],h[1]),std::clamp(p[2],-h[2],h[2]));}
inline V materialPoint(const std::vector<V>&x,const Face&ids,const V&b){return x[ids[0]]*b[0]+x[ids[1]]*b[1]+x[ids[2]]*b[2];}
inline std::vector<int> handPatchLabels(const std::vector<int>&owners,const std::vector<bool>&loaded,
        const std::vector<std::array<double,3>>&points,const std::vector<std::array<double,9>>&blocks){
    const std::size_t count=owners.size();
    if(loaded.size()!=count||points.size()!=count||blocks.size()!=count*count)throw std::invalid_argument("Invalid contact patch labelling input");
    bool anyLoaded=false;for(std::size_t i=0;i<count;++i)anyLoaded|=owners[i]>=0&&loaded[i];
    std::vector<double> diagonalNorm(count);for(std::size_t i=0;i<count;++i){double square=0;for(double value:blocks[i*count+i])square+=value*value;diagonalNorm[i]=std::sqrt(square);}
    std::vector<int> labels=owners;
    for(std::size_t i=0;i<count;++i)if(owners[i]<0){
        std::array<double,2>score{-1,-1},distance{std::numeric_limits<double>::infinity(),std::numeric_limits<double>::infinity()};
        for(std::size_t j=0;j<count;++j)if(owners[j]>=0&&owners[j]<2&&(loaded[j]||!anyLoaded)){
            const int hand=owners[j];double square=0;for(double value:blocks[i*count+j])square+=value*value;
            const double denominator=diagonalNorm[i]*diagonalNorm[j],coupling=denominator>0?square/denominator:0;
            score[hand]=std::max(score[hand],coupling);double separation=0;for(int a=0;a<3;++a){const double d=points[i][a]-points[j][a];separation+=d*d;}distance[hand]=std::min(distance[hand],separation);
        }
        const double tolerance=64*std::numeric_limits<double>::epsilon()*std::max({1.,std::abs(score[0]),std::abs(score[1])});
        if(score[0]>score[1]+tolerance)labels[i]=0;else if(score[1]>score[0]+tolerance)labels[i]=1;else labels[i]=distance[1]<distance[0]?1:0;
    }
    return labels;
}

// Local non-associated Coulomb law, in the (normal,tangent,tangent) frame.
// A is the SPD effective mobility plus XPBD compliance/h^2 on its diagonal;
// g is the free gap after removing this contact's previous vector multiplier.
// Sliding retains the normal equality, rather than dilating the contact by an
// associated three-dimensional cone projection.
inline std::array<double,3> solveCoulomb(const std::array<double,9>&a,const std::array<double,3>&g,double mu){
    return phase10dual::localCoulomb(a,g,mu);
}

struct Settings {
    double contactOffset=.00045;
    double activationDistance=.00080;
    // A valid substep reaches this narrow band from the same exterior side.
    // This rejects the far face of a jaw and the opposite thin-wall layer.
    double maximumBackfaceDepth=.00035;
    double normalCompliance=0.; // m/N, per gathered unilateral constraint
    double tangentCompliance=0.;
    double facingTolerance=.025;
    double forceReportingThreshold=1e-9;
    bool freezeSupportingPlanes=true;
    double maximumSupportingFeatureTravel=.0008;
    bool useDualNewton=true;
    bool pruneRedundantCentroids=true;
    bool usePatchNewton=true;
};

struct Diagnostic {
    V point{0,0,0},normal{0,0,0};
    double normalImpulse=0,tangent1=0,tangent2=0,dt=0;
    int row=0;
};
struct ResidualDiagnostic {
    double residual=0,gap=0,lambda=0,normalMobility=0,frictionUtilization=0;
    int tool=-1,jaw=-1,face=-1;
    Face nodes{};
    V bary{0,0,0},point{0,0,0},normal{0,0,0},entryNormal{0,0,0};
};
struct FacePatch {
    int tool=0,jaw=0,triangle=0;
    V normal{0,0,0};
    std::vector<std::size_t> vertices;
};
struct ToolSample {
    double force=0,penetration=0,slip=0;
    int contactCount=0;
    std::array<int,2> inner{},innerPositiveNormalContacts{},innerSaturatedContacts{};
    std::array<double,2> innerNormalForce{},innerConstraintNormalForce{},innerConstraintTangentForce{},innerFrictionMax{};
    V contactResultantOnTool{0,0,0};
    std::array<V,2> jawContactResultantsOnTool{V(0,0,0),V(0,0,0)};
    std::array<V,2> innerPressureCenter{V(0,0,0),V(0,0,0)};
    std::array<std::array<V,12>,2> jawVertexForces{};
    std::vector<V> contactPoints;
    std::array<std::vector<Diagnostic>,2> innerDiagnostics;
    ToolSample(){for(auto&j:jawVertexForces)j.fill(V(0,0,0));}
};

class Solver {
    struct ClipVertex {V p,b;};
    struct Polygon {std::array<ClipVertex,16> v;int count=0;};
    struct Contact {
        Face ids;V bary,normal,initialNormalLocal,boxLocal,supportBoxLocal,advected;
        V rigidPoint{0,0,0},rigidNormal{0,0,0};
        V tangentLambda{0,0,0};
        double lambda=0,effectiveMass=0;
        std::array<double,9> metric{};
        int tool=0,jaw=0,face=0,group=0;
        std::size_t gainOffset=0,ordinal=0;
    };
    struct Key {
        std::array<int,8> v{};
        bool operator==(const Key&o)const{return v==o.v;}
    };
    struct KeyHash {std::size_t operator()(const Key&k)const{std::size_t h=1469598103934665603ull;for(int v:k.v)h=(h^std::size_t(std::uint32_t(v)))*1099511628211ull;return h;}};
    std::vector<Face> faces_;
    std::vector<Contact> contacts_;
    std::vector<double> gains_;
    std::unordered_map<Key,std::size_t,KeyHash> keys_;
    std::vector<FacePatch> patches_;
    JawFrames oldFrames_{},frames_{};
    const std::vector<V>*oldX_=nullptr;
    const std::vector<V>*predictedX_=nullptr;
    const std::vector<double>*inverseMass_=nullptr;
    const double*mobility_=nullptr;
    std::size_t nodeCount_=0;
    double h_=0,mu_=0;
    bool dense_=false,spatial_=false;
    unsigned solveCalls_=0;
    unsigned accelerationPeriod_=4,nextAccelerationSolve_=4;
    int accelerationFailures_=0,lastAccelerationActiveCount_=-1;
    bool batchActive_=false;
    std::vector<int> workingNodes_;
    std::vector<V> batchPositions_,batchMultipliers_;
    mutable std::vector<std::array<double,9>> delassusCache_;
    mutable std::vector<std::uint64_t> delassusStamp_;
    std::uint64_t delassusGeneration_=1;

    static Polygon clip(const Polygon&in,int axis,double sign,double limit){
        Polygon out;if(!in.count)return out;
        auto previous=in.v[in.count-1];double a=limit-sign*previous.p[axis];
        for(int i=0;i<in.count;++i){
            const auto current=in.v[i];const double b=limit-sign*current.p[axis];
            if((a>=0)!=(b>=0)){
                const double t=a/(a-b);
                out.v[out.count++]={previous.p+(current.p-previous.p)*t,previous.b+(current.b-previous.b)*t};
            }
            if(b>=0)out.v[out.count++]=current;
            previous=current;a=b;
        }
        return out;
    }
    static Key key(const Face&ids,const V&b,int tool,int jaw){
        std::array<std::pair<int,double>,3> s;
        for(int i=0;i<3;++i)s[i]={b[i]<1e-8?-1:ids[i],b[i]<1e-8?0:b[i]};
        std::sort(s.begin(),s.end(),[](const auto&a,const auto&c){return a.first<c.first;});
        Key result;result.v[0]=tool;result.v[1]=jaw;
        for(int i=0;i<3;++i){result.v[2+i]=s[i].first;result.v[5+i]=int(std::llround(s[i].second*1e7));}
        return result;
    }
    int add(const Face&ids,int face,const V&b,int tool,int jaw,const V&surfaceNormal,const V&hintNormal){
        const auto&p=frames_[tool][jaw];
        const V tissue=materialPoint(*predictedX_,ids,b),q=local(p,tissue);
        V box=clampBox(q),normalLocal=normalized(q-box);
        if(norm(normalLocal)<.5){
            normalLocal=hintNormal;
            // Inside the solid, retain the exterior entry face rather than
            // choosing a normal through the other side of the closed wall.
            int a=0;for(int i=1;i<3;++i)if(std::abs(normalLocal[i])>std::abs(normalLocal[a]))a=i;
            box=q;box[a]=std::copysign(halfExtents()[a],normalLocal[a]);
        }
        const V n=direction(p,normalLocal);
        if(dot(n,surfaceNormal)>=-settings.facingTolerance)return -1;
        if(dot(q-box,normalLocal)>settings.activationDistance+1e-10)return -1;
        const V oldPoint=materialPoint(*oldX_,ids,b),oldLocal=local(oldFrames_[tool][jaw],oldPoint);
        if(dot(oldLocal-box,normalLocal)<-settings.maximumBackfaceDepth)return -1;
        const auto materialKey=key(ids,b,tool,jaw);const auto found=keys_.find(materialKey);
        if(found!=keys_.end())return int(found->second);
        Contact c;c.ids=ids;c.bary=b;c.tool=tool;c.jaw=jaw;c.face=face;
        c.normal=n;c.initialNormalLocal=normalLocal;c.boxLocal=c.supportBoxLocal=box;
        // A fresh velocity-level material reference each substep. It follows
        // the prescribed rigid jaw exactly and cannot become a welded anchor.
        c.advected=world(p,oldLocal);
        const std::size_t index=contacts_.size();cache(c);
        if(contacts_.size()==index)return -1;
        keys_.emplace(materialKey,index);return int(index);
    }
    void cache(Contact c){
        const Face&ids=c.ids;const V&b=c.bary;
        if(spatial_){
            c.gainOffset=gains_.size();const std::size_t dofs=3*nodeCount_;
            gains_.resize(gains_.size()+3*dofs);
            for(int component=0;component<3;++component)for(std::size_t k=0;k<dofs;++k){
                double g=0;for(int i=0;i<3;++i)g+=mobility_[k+dofs*(3*std::size_t(ids[i])+component)]*b[i];
                gains_[c.gainOffset+dofs*component+k]=g;
            }
            for(int row=0;row<3;++row)for(int col=0;col<3;++col)for(int i=0;i<3;++i)
                c.metric[3*row+col]+=b[i]*gains_[c.gainOffset+dofs*col+3*std::size_t(ids[i])+row];
            c.effectiveMass=(c.metric[0]+c.metric[4]+c.metric[8])/3;
        }else if(dense_){
            c.gainOffset=gains_.size();gains_.resize(gains_.size()+nodeCount_);
            for(std::size_t k=0;k<nodeCount_;++k){
                double g=0;for(int i=0;i<3;++i)g+=mobility_[k+nodeCount_*std::size_t(ids[i])]*b[i];
                gains_[c.gainOffset+k]=g;
            }
            for(int i=0;i<3;++i)c.effectiveMass+=b[i]*gains_[c.gainOffset+std::size_t(ids[i])];
        }else for(int i=0;i<3;++i)c.effectiveMass+=(*inverseMass_)[ids[i]]*b[i]*b[i];
        if(!spatial_)c.metric={c.effectiveMass,0,0,0,c.effectiveMass,0,0,0,c.effectiveMass};
        if(c.effectiveMass>=0&&std::isfinite(c.effectiveMass)){
            c.ordinal=contacts_.size();contacts_.push_back(c);
        }
        else if(dense_)gains_.resize(c.gainOffset);
    }
    // Exact closest segment pair; the barycentric coordinate on the tissue
    // edge is retained. These catch edge crossings between coarse mesh nodes.
    static std::pair<double,double> segments(const V&p,const V&q,const V&a,const V&b){
        const V u=q-p,v=b-a,w=p-a;const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),uw=dot(u,w),vw=dot(v,w);
        double s=0,t=0;
        if(uu<1e-24){t=vv>1e-24?std::clamp(vw/vv,0.,1.):0;return {s,t};}
        if(vv<1e-24){s=std::clamp(-uw/uu,0.,1.);return {s,t};}
        const double den=uu*vv-uv*uv;
        if(den>1e-24)s=std::clamp((uv*vw-vv*uw)/den,0.,1.);
        t=(uv*s+vw)/vv;
        if(t<0){t=0;s=std::clamp(-uw/uu,0.,1.);}
        else if(t>1){t=1;s=std::clamp((uv-uw)/uu,0.,1.);}
        return {s,t};
    }
    static V closestBarycentric(const V&p,const V&a,const V&b,const V&c){
        const V ab=b-a,ac=c-a,ap=p-a;const double d1=dot(ab,ap),d2=dot(ac,ap);
        if(d1<=0&&d2<=0)return V(1,0,0);
        const V bp=p-b;const double d3=dot(ab,bp),d4=dot(ac,bp);
        if(d3>=0&&d4<=d3)return V(0,1,0);
        const double vc=d1*d4-d3*d2;
        if(vc<=0&&d1>=0&&d3<=0){const double t=d1/(d1-d3);return V(1-t,t,0);}
        const V cp=p-c;const double d5=dot(ab,cp),d6=dot(ac,cp);
        if(d6>=0&&d5<=d6)return V(0,0,1);
        const double vb=d5*d2-d1*d6;
        if(vb<=0&&d2>=0&&d6<=0){const double t=d2/(d2-d6);return V(1-t,0,t);}
        const double va=d3*d6-d5*d4;
        if(va<=0&&(d4-d3)>=0&&(d5-d6)>=0){const double t=(d4-d3)/((d4-d3)+(d5-d6));return V(0,1-t,t);}
        const double inverse=1/(va+vb+vc);const double u=vb*inverse,v=vc*inverse;return V(1-u-v,u,v);
    }
    void gatherFace(const Face&ids,int face,int tool,int jaw,const V&surfaceNormal,const std::array<V,3>&q){
        const V half=halfExtents();
        double relativeTravel=0;
        for(int i=0;i<3;++i)relativeTravel=std::max(relativeTravel,norm(q[i]-local(oldFrames_[tool][jaw],(*oldX_)[ids[i]])));
        const double entryDepth=settings.maximumBackfaceDepth+relativeTravel;
        for(int axis=0;axis<3;++axis)for(double sign:{-1.,1.}){
            V hint(0,0,0);hint[axis]=sign;
            if(dot(direction(frames_[tool][jaw],hint),surfaceNormal)>=-settings.facingTolerance)continue;
            Polygon polygon;polygon.count=3;for(int i=0;i<3;++i){V b(0,0,0);b[i]=1;polygon.v[i]={q[i],b};}
            for(int a=0;a<3&&polygon.count;++a)if(a!=axis){polygon=clip(polygon,a,1,half[a]);polygon=clip(polygon,a,-1,half[a]);}
            polygon=clip(polygon,axis,sign,half[axis]+settings.activationDistance);
            polygon=clip(polygon,axis,-sign,-half[axis]+entryDepth);
            if(!polygon.count)continue;
            V centroid(0,0,0);std::vector<int> retained;retained.reserve(polygon.count);
            for(int i=0;i<polygon.count;++i){retained.push_back(add(ids,face,polygon.v[i].b,tool,jaw,surfaceNormal,hint));centroid+=polygon.v[i].b;}
            if(polygon.count>2){
                centroid/=double(polygon.count);
                const bool redundant=centroidRedundant(ids,centroid,retained,hint,axis,sign,tool,jaw);
                if(redundant){
                    FacePatch patch;patch.tool=tool;patch.jaw=jaw;patch.triangle=face;patch.normal=direction(frames_[tool][jaw],hint);
                    for(int index:retained)patch.vertices.push_back(std::size_t(index));patches_.push_back(std::move(patch));
                }
                if(redundant&&settings.pruneRedundantCentroids)++faceCentroidsPruned;
                else add(ids,face,centroid,tool,jaw,surfaceNormal,hint);
            }
        }
        // The twelve edges of the actual rectangular jaw, rather than a sparse
        // point cloud or a larger proxy collider. Rounded offset edges use their
        // true Euclidean normal, so corner gaps do not become square shells.
        for(int axis=0;axis<3;++axis){
            const int a=(axis+1)%3,b=(axis+2)%3;
            for(double sa:{-1.,1.})for(double sb:{-1.,1.}){
                V p(0,0,0);p[axis]=-half[axis];p[a]=sa*half[a];p[b]=sb*half[b];V r=p;r[axis]=half[axis];
                for(int edge=0;edge<3;++edge){
                    const int next=(edge+1)%3;const auto st=segments(q[edge],q[next],p,r);
                    const V point=q[edge]+(q[next]-q[edge])*st.first,box=p+(r-p)*st.second,d=point-box;
                    if(dot(d,d)>settings.activationDistance*settings.activationDistance||dot(d,d)<1e-22)continue;
                    // Only closest points in the box edge's exterior normal
                    // cone are valid; a back-facing edge cannot create a grip.
                    if(norm(clampBox(point)-box)>1e-8)continue;
                    V weights(0,0,0);weights[edge]=1-st.first;weights[next]=st.first;
                    add(ids,face,weights,tool,jaw,surfaceNormal,normalized(d));
                }
            }
        }
        for(double sx:{-1.,1.})for(double sy:{-1.,1.})for(double sz:{-1.,1.}){
            const V vertex(sx*half[0],sy*half[1],sz*half[2]);
            const V weights=closestBarycentric(vertex,q[0],q[1],q[2]);
            const V point=q[0]*weights[0]+q[1]*weights[1]+q[2]*weights[2],d=point-vertex;
            if(dot(d,d)>settings.activationDistance*settings.activationDistance||dot(d,d)<1e-22)continue;
            if(norm(clampBox(point)-vertex)>1e-8)continue;
            add(ids,face,weights,tool,jaw,surfaceNormal,normalized(d));
        }
    }
    bool centroidRedundant(const Face&ids,const V&b,const std::vector<int>&retained,const V&hint,int axis,double sign,int tool,int jaw)const{
        if(settings.normalCompliance!=0||settings.tangentCompliance!=0||!settings.freezeSupportingPlanes)return false;
        const double tolerance=128*std::numeric_limits<double>::epsilon();V sum(0,0,0),advection(0,0,0);
        for(int index:retained){
            if(index<0)return false;const auto&c=contacts_[std::size_t(index)];
            if(c.group!=0||c.tool!=tool||c.jaw!=jaw||c.supportBoxLocal[axis]!=sign*halfExtents()[axis])return false;
            for(int a=0;a<3;++a)if(std::abs(c.initialNormalLocal[a]-hint[a])>tolerance)return false;
            for(int k=0;k<3;++k){int match=-1;for(int a=0;a<3;++a)if(ids[a]==c.ids[k])match=a;
                if(match<0){if(std::abs(c.bary[k])>tolerance)return false;}else sum[match]+=c.bary[k]/double(retained.size());}
            advection+=c.advected/double(retained.size());
        }
        for(int a=0;a<3;++a)if(std::abs(sum[a]-b[a])>tolerance)return false;
        const V expected=world(frames_[tool][jaw],local(oldFrames_[tool][jaw],materialPoint(*oldX_,ids,b)));
        return norm(advection-expected)<=tolerance*(1+norm(expected));
    }
    double geometry(Contact&c,const std::vector<V>&x)const{
        if(c.group==1){c.normal=c.rigidNormal;return dot(materialPoint(x,c.ids,c.bary)-c.rigidPoint,c.normal)-settings.contactOffset;}
        const auto&p=frames_[c.tool][c.jaw];const V q=local(p,materialPoint(x,c.ids,c.bary));
        V box=clampBox(q),d=q-box;const double distance=norm(d);
        if(settings.freezeSupportingPlanes&&(norm(box-c.supportBoxLocal)<=settings.maximumSupportingFeatureTravel||distance<=settings.contactOffset)){
            c.normal=direction(p,c.initialNormalLocal);c.boxLocal=c.supportBoxLocal;
            return dot(q-c.supportBoxLocal,c.initialNormalLocal)-settings.contactOffset;
        }
        if(distance>1e-12){c.normal=direction(p,d/distance);c.boxLocal=box;return distance-settings.contactOffset;}
        // A penetrating point keeps its detected entry-side gradient. Normal
        // reversal at the medial axis would push it through the jaw.
        c.normal=direction(p,c.initialNormalLocal);c.boxLocal=q;
        const V half=halfExtents();
        double depth=std::numeric_limits<double>::max();int nearest=-1;
        for(int a=0;a<3;++a)if(std::abs(c.initialNormalLocal[a])>1e-10){
            const double dface=half[a]-q[a]*std::copysign(1.,c.initialNormalLocal[a]);
            if(dface<depth){depth=dface;nearest=a;}
        }
        if(nearest>=0){
            c.boxLocal[nearest]=std::copysign(half[nearest],c.initialNormalLocal[nearest]);
            V axisNormal(0,0,0);axisNormal[nearest]=std::copysign(1.,c.initialNormalLocal[nearest]);
            c.normal=direction(p,axisNormal);
            return dot(q-c.boxLocal,axisNormal)-settings.contactOffset;
        }
        return -settings.contactOffset;
    }
    static V metric(const Contact&c,const V&v){return V(c.metric[0]*v[0]+c.metric[1]*v[1]+c.metric[2]*v[2],c.metric[3]*v[0]+c.metric[4]*v[1]+c.metric[5]*v[2],c.metric[6]*v[0]+c.metric[7]*v[1]+c.metric[8]*v[2]);}
    std::array<double,9> mobilityBlock(const Contact&row,const Contact&column)const{
        const std::size_t low=std::min(row.ordinal,column.ordinal),high=std::max(row.ordinal,column.ordinal),index=high*(high+1)/2+low;
        const std::size_t needed=contacts_.size()*(contacts_.size()+1)/2;
        if(delassusCache_.size()<needed){delassusCache_.resize(needed);delassusStamp_.resize(needed,0);}
        if(delassusStamp_[index]!=delassusGeneration_){
            delassusCache_[index]=computeMobilityBlock(contacts_[low],contacts_[high]);delassusStamp_[index]=delassusGeneration_;++delassusPairsComputed;
        }
        const auto&block=delassusCache_[index];if(row.ordinal<=column.ordinal)return block;
        return {block[0],block[3],block[6],block[1],block[4],block[7],block[2],block[5],block[8]};
    }
    std::array<double,9> computeMobilityBlock(const Contact&row,const Contact&column)const{
        std::array<double,9> block{};
        if(spatial_){
            const std::size_t dofs=3*nodeCount_;
            for(int a=0;a<3;++a)for(int b=0;b<3;++b)for(int i=0;i<3;++i)
                block[3*a+b]+=row.bary[i]*gains_[column.gainOffset+dofs*b+3*std::size_t(row.ids[i])+a];
        }else{
            double value=0;
            if(dense_)for(int i=0;i<3;++i)value+=row.bary[i]*gains_[column.gainOffset+std::size_t(row.ids[i])];
            else for(int i=0;i<3;++i)for(int j=0;j<3;++j)if(row.ids[i]==column.ids[j])value+=row.bary[i]*column.bary[j]*(*inverseMass_)[row.ids[i]];
            block[0]=block[4]=block[8]=value;
        }
        return block;
    }
    static V multiply(const std::array<double,9>&a,const V&v){return V(a[0]*v[0]+a[1]*v[1]+a[2]*v[2],a[3]*v[0]+a[4]*v[1]+a[5]*v[2],a[6]*v[0]+a[7]*v[1]+a[8]*v[2]);}
    void tangentFrame(const Contact&c,V&t1,V&t2)const{
        if(c.group==1){const V axis=std::abs(c.normal[0])<.8?V(1,0,0):V(0,1,0);t1=normalized(axis-c.normal*dot(axis,c.normal));}
        else{
            t1=normalized(frames_[c.tool][c.jaw].axis-c.normal*dot(frames_[c.tool][c.jaw].axis,c.normal));
            if(norm(t1)<.5)t1=normalized(cross(c.normal,frames_[c.tool][c.jaw].side));
        }
        t2=cross(c.normal,t1);
    }
    double fixedPointResidual(const std::vector<V>&x)const{
        double result=0;const double an=settings.normalCompliance/(h_*h_),at=settings.tangentCompliance/(h_*h_);
        for(const auto&source:contacts_){
            auto c=source;const double gap=geometry(c,x);V t1,t2;tangentFrame(c,t1,t2);
            if(c.effectiveMass<=1e-20){result=std::max(result,std::max(0.,-gap));continue;}
            const V old=source.normal*source.lambda+source.tangentLambda,removed=metric(c,old),relative=materialPoint(x,c.ids,c.bary)-c.advected-removed;
            const V mn=metric(c,c.normal),m1=metric(c,t1),m2=metric(c,t2);
            const std::array<double,9>a{dot(c.normal,mn)+an,dot(c.normal,m1),dot(c.normal,m2),dot(t1,mn),dot(t1,m1)+at,dot(t1,m2),dot(t2,mn),dot(t2,m1),dot(t2,m2)+at};
            const auto solution=solveCoulomb(a,{gap-dot(c.normal,removed),dot(relative,t1),dot(relative,t2)},mu_);
            const V change=c.normal*solution[0]+t1*solution[1]+t2*solution[2]-old;
            result=std::max(result,norm(metric(c,change)));
        }
        return result;
    }
    bool accelerate(std::vector<V>&x,const std::vector<double>&inverseMass){
        struct Active {std::size_t index;V normal,t1,t2,old,slide;double gap=0,importance=0;int offset=0,count=3;};
        std::vector<Active> active;
        for(std::size_t i=0;i<contacts_.size();++i){
            const auto&source=contacts_[i];auto c=source;const double gap=geometry(c,x);
            if(c.effectiveMass<=1e-20)continue;
            if(source.lambda<=h_*h_*1e-10&&gap>=-1e-8)continue;
            Active a;a.index=i;a.normal=c.normal;tangentFrame(c,a.t1,a.t2);a.gap=gap;a.old=source.normal*source.lambda+source.tangentLambda;
            const V relative=materialPoint(x,c.ids,c.bary)-c.advected,slip=relative-c.normal*dot(relative,c.normal);
            if(mu_==0){a.count=1;a.slide=V(0,0,0);}
            else if(source.lambda>0&&norm(source.tangentLambda)>mu_*source.lambda*(1-1e-5)&&norm(slip)>1e-10){a.count=1;a.slide=normalized(slip)*-mu_;}
            a.importance=std::max(0.,-gap)+norm(metric(c,a.old));active.push_back(a);
        }
        if(active.size()<2)return false;
        // This bounds only acceleration work. Every manifold constraint still
        // participates in the smoother and the final unmodified residual gate.
        if(active.size()>96){std::stable_sort(active.begin(),active.end(),[](const Active&a,const Active&b){return a.importance>b.importance;});active.resize(96);}
        int unknowns=0;for(auto&a:active){a.offset=unknowns;unknowns+=a.count;}
        const std::size_t count=active.size();std::vector<std::array<double,9>> blocks(count*count);
        for(std::size_t i=0;i<count;++i)for(std::size_t j=0;j<count;++j)blocks[i*count+j]=mobilityBlock(contacts_[active[i].index],contacts_[active[j].index]);
        const double an=settings.normalCompliance/(h_*h_),at=settings.tangentCompliance/(h_*h_);
        std::vector<V> proposed(count);bool prepared=false;
#if PHASE10_CONTACT_HAS_DUAL_NEWTON
        if(settings.useDualNewton){
            const int dofs=int(3*count);Eigen::MatrixXd localD=Eigen::MatrixXd::Zero(dofs,dofs);
            Eigen::VectorXd free=Eigen::VectorXd::Zero(dofs),initial=Eigen::VectorXd::Zero(dofs),answer;
            for(std::size_t i=0;i<count;++i){
                const auto&a=active[i];const auto&c=contacts_[a.index];const V relative=materialPoint(x,c.ids,c.bary)-c.advected;
                const std::array<V,3>rows{a.normal,a.t1,a.t2};
                for(int r=0;r<3;++r){
                    const int row=int(3*i)+r;initial[row]=dot(a.old,rows[r]);free[row]=r==0?a.gap:dot(relative,rows[r]);
                    for(std::size_t j=0;j<count;++j){const auto&b=active[j];const std::array<V,3>columns{b.normal,b.t1,b.t2};for(int col=0;col<3;++col)localD(row,int(3*j)+col)=dot(rows[r],multiply(blocks[i*count+j],columns[col]));}
                }
            }
            free.noalias()-=localD*initial;
            for(int i=0;i<dofs;++i)localD(i,i)+=i%3==0?an:at;
            ++dualNewtonAttempts;
            std::vector<int>owners(count,-1);std::vector<bool>loaded(count,false);std::vector<std::array<double,3>>points(count);std::array<bool,2>actualTools{};
            for(std::size_t i=0;i<count;++i){const auto&c=contacts_[active[i].index];const V point=materialPoint(x,c.ids,c.bary);points[i]={point[0],point[1],point[2]};
                if(c.group==0){owners[i]=c.tool;loaded[i]=c.lambda>h_*h_*1e-8;if(loaded[i])actualTools[c.tool]=true;}}
            if(settings.usePatchNewton&&count>=24&&actualTools[0]&&actualTools[1]){
                const auto labels=handPatchLabels(owners,loaded,points,blocks);lastPatchContactCounts={0,0};for(int label:labels)++lastPatchContactCounts[label];
                const auto started=std::chrono::steady_clock::now();++patchNewtonAttempts;
                prepared=phase10dual::solvePatches(localD,free,initial,mu_,labels,answer)&&answer.size()==dofs&&answer.allFinite();
                patchNewtonMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();if(prepared)++patchNewtonCandidates;
            }
            if(!prepared){const auto started=std::chrono::steady_clock::now();prepared=phase10dual::solve(localD,free,initial,mu_,answer)&&answer.size()==dofs&&answer.allFinite();globalNewtonMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();}
            if(prepared){++dualNewtonCandidates;for(std::size_t i=0;i<count;++i){const auto&a=active[i];const double n=std::max(0.,answer[int(3*i)]);V tangent=a.t1*answer[int(3*i)+1]+a.t2*answer[int(3*i)+2];const double mag=norm(tangent),bound=mu_*n;if(mag>bound)tangent*=bound/mag;proposed[i]=a.normal*n+tangent;}}
        }
#endif
        if(!prepared){
            Eigen::MatrixXd system=Eigen::MatrixXd::Zero(unknowns,unknowns);Eigen::VectorXd rhs=Eigen::VectorXd::Zero(unknowns);
            for(std::size_t i=0;i<count;++i){
                const auto&a=active[i];const auto&c=contacts_[a.index];const V relative=materialPoint(x,c.ids,c.bary)-c.advected;
                const std::array<V,3> rows{a.normal,a.t1,a.t2};
                V removed(0,0,0);for(std::size_t j=0;j<count;++j)removed+=multiply(blocks[i*count+j],active[j].old);
                for(int r=0;r<a.count;++r){
                    rhs[a.offset+r]=dot(rows[r],removed)-(r==0?a.gap:dot(rows[r],relative));
                    for(std::size_t j=0;j<count;++j){const auto&b=active[j];const std::array<V,3>columns{b.normal+(b.count==1?b.slide:V(0,0,0)),b.t1,b.t2};for(int col=0;col<b.count;++col)system(a.offset+r,b.offset+col)=dot(rows[r],multiply(blocks[i*count+j],columns[col]));}
                    system(a.offset+r,a.offset+r)+=r==0?an:at;
                }
            }
            Eigen::CompleteOrthogonalDecomposition<Eigen::MatrixXd> decomposition(system);decomposition.setThreshold(1e-11);
            const Eigen::VectorXd answer=decomposition.solve(rhs);if(!answer.allFinite())return false;
            for(std::size_t i=0;i<count;++i){const auto&a=active[i];const double n=std::max(0.,answer[a.offset]);V tangent=a.count==1?a.slide*n:a.t1*answer[a.offset+1]+a.t2*answer[a.offset+2];const double mag=norm(tangent),bound=mu_*n;if(mag>bound)tangent*=bound/mag;proposed[i]=a.normal*n+tangent;}
        }
        const double before=fixedPointResidual(x);if(!(before>1e-8))return false;
        const auto saved=contacts_;std::vector<V> trial;
        ++accelerationAttempts;
        for(double fraction=1.;fraction>=1./128;fraction*=.5){
            trial=x;
            for(std::size_t i=0;i<count;++i){
                const auto&a=active[i];auto&c=contacts_[a.index];V value=a.old+(proposed[i]-a.old)*fraction;
                c.normal=a.normal;c.lambda=std::max(0.,dot(value,a.normal));c.tangentLambda=value-a.normal*dot(value,a.normal);
                const double mag=norm(c.tangentLambda),bound=mu_*c.lambda;if(mag>bound)c.tangentLambda*=bound/mag;
                value=c.normal*c.lambda+c.tangentLambda;const V change=value-a.old;if(dot(change,change)>0)apply(c,trial,inverseMass,change);
            }
            const double after=fixedPointResidual(trial);
            if(std::isfinite(after)&&after<before*(1-1e-4*fraction)){x.swap(trial);++accelerationAccepted;return true;}
            contacts_=saved;
        }
        return false;
    }
    void apply(const Contact&c,std::vector<V>&x,const std::vector<double>&inverseMass,const V&delta){
        if(spatial_){
            const std::size_t dofs=3*nodeCount_;const double*g=gains_.data()+c.gainOffset;
            const auto update=[&](std::size_t i){for(int a=0;a<3;++a)x[i][a]+=g[3*i+a]*delta[0]+g[dofs+3*i+a]*delta[1]+g[2*dofs+3*i+a]*delta[2];};
            if(batchActive_)for(int i:workingNodes_)update(std::size_t(i));else for(std::size_t i=0;i<nodeCount_;++i)update(i);
        }else if(dense_){const double*g=gains_.data()+c.gainOffset;if(batchActive_)for(int i:workingNodes_)x[i]+=delta*g[i];else for(std::size_t i=0;i<nodeCount_;++i)x[i]+=delta*g[i];}
        else for(int i=0;i<3;++i)x[c.ids[i]]+=delta*(inverseMass[c.ids[i]]*c.bary[i]);
    }
    static void distributeJawReaction(ToolSample&s,int jaw,const V&localPoint,const V&reaction){
        // Map onto the SAME two-segment, twelve-vertex triangle mesh used by
        // Membrane::jawPoints. Barycentric reactions preserve force and moment.
        std::array<V,12> vertices;const V half=halfExtents();
        for(int ring=0;ring<3;++ring){const double a=(ring-1)*half[0];vertices[ring*4]=V(a,-half[1],-half[2]);vertices[ring*4+1]=V(a,half[1],-half[2]);vertices[ring*4+2]=V(a,half[1],half[2]);vertices[ring*4+3]=V(a,-half[1],half[2]);}
        std::array<Face,20> triangles;int count=0;
        triangles[count++]={0,2,1};triangles[count++]={0,3,2};triangles[count++]={8,9,10};triangles[count++]={8,10,11};
        for(int r=0;r<2;++r)for(int side=0;side<4;++side){const int a=r*4+side,b=r*4+(side+1)%4,c=b+4,d=a+4;triangles[count++]={a,b,c};triangles[count++]={a,c,d};}
        double nearest=std::numeric_limits<double>::max();Face chosen{0,0,0};V chosenB(1,0,0);
        for(const auto&f:triangles){const V b=closestBarycentric(localPoint,vertices[f[0]],vertices[f[1]],vertices[f[2]]);const V q=vertices[f[0]]*b[0]+vertices[f[1]]*b[1]+vertices[f[2]]*b[2];const double d=dot(q-localPoint,q-localPoint);if(d<nearest){nearest=d;chosen=f;chosenB=b;}}
        for(int i=0;i<3;++i)s.jawVertexForces[jaw][chosen[i]]+=reaction*chosenB[i];
    }
    void measureTruePenetration(const std::vector<V>&x){
        const V half=halfExtents();
        for(int tool=0;tool<2;++tool)for(int jaw=0;jaw<2;++jaw)for(const auto&ids:faces_){
            Polygon triangle;triangle.count=3;for(int i=0;i<3;++i)triangle.v[i]={local(frames_[tool][jaw],x[ids[i]]),V(0,0,0)};
            bool outside=false;for(int a=0;a<3;++a){
                const double lo=std::min({triangle.v[0].p[a],triangle.v[1].p[a],triangle.v[2].p[a]}),hi=std::max({triangle.v[0].p[a],triangle.v[1].p[a],triangle.v[2].p[a]});
                if(lo>half[a]||hi<-half[a]){outside=true;break;}
            }
            if(outside)continue;
            const auto intersects=[&](double depth){auto polygon=triangle;for(int a=0;a<3&&polygon.count;++a){polygon=clip(polygon,a,1,half[a]-depth);polygon=clip(polygon,a,-1,half[a]-depth);}return polygon.count>0;};
            if(!intersects(0))continue;
            // The largest eroded box that intersects this true triangle gives
            // its maximum signed solid penetration, including face interiors.
            double lo=0,hi=std::min({half[0],half[1],half[2]});
            for(int i=0;i<12;++i){const double mid=(lo+hi)*.5;if(intersects(mid))lo=mid;else hi=mid;}
            samples[tool].penetration=std::max(samples[tool].penetration,hi);
            maximumSignedDistancePenetration=std::max(maximumSignedDistancePenetration,hi);
        }
    }
public:
    Settings settings;
    std::array<ToolSample,2> samples;
    double maximumNormalViolation=0,maximumComplementarityError=0,maximumSignedDistancePenetration=0;
    std::size_t candidateCount=0;
    int accelerationAttempts=0,accelerationAccepted=0,dualNewtonAttempts=0,dualNewtonCandidates=0,faceCentroidsPruned=0;
    int patchNewtonAttempts=0,patchNewtonCandidates=0;
    double patchNewtonMs=0,globalNewtonMs=0;
    std::array<std::size_t,2>lastPatchContactCounts{};
    mutable std::size_t delassusPairsComputed=0;
    explicit Solver(const Settings&s=Settings{}):settings(s){}
    void setTopology(const std::vector<V>&rest,const std::vector<Face>&triangles){
        nodeCount_=rest.size();faces_=triangles;contacts_.clear();gains_.clear();keys_.clear();
        for(const auto&f:faces_)for(int i:f)if(i<0||std::size_t(i)>=nodeCount_)throw std::invalid_argument("Phase10 contact topology index out of range");
        contacts_.reserve(1024);keys_.reserve(2048);
    }
    void begin(const std::vector<V>&oldX,const std::vector<V>&predictedX,const std::vector<double>&inverseMass,
               const JawFrames&oldFrames,const JawFrames&frames,double h,double friction,const double*columnMajorMobility=nullptr,bool fullSpatialMobility=false){
        if(oldX.size()!=nodeCount_||predictedX.size()!=nodeCount_||inverseMass.size()!=nodeCount_||!(h>0)||!std::isfinite(h)||friction<0||!std::isfinite(friction))throw std::invalid_argument("Invalid Phase10 contact substep");
        oldX_=&oldX;predictedX_=&predictedX;inverseMass_=&inverseMass;oldFrames_=oldFrames;frames_=frames;h_=h;mu_=friction;
        mobility_=columnMajorMobility;dense_=mobility_!=nullptr;spatial_=dense_&&fullSpatialMobility;contacts_.clear();gains_.clear();keys_.clear();patches_.clear();candidateCount=0;faceCentroidsPruned=0;
        maximumNormalViolation=maximumComplementarityError=0;solveCalls_=0;accelerationAttempts=accelerationAccepted=dualNewtonAttempts=dualNewtonCandidates=0;
        patchNewtonAttempts=patchNewtonCandidates=0;patchNewtonMs=globalNewtonMs=0;lastPatchContactCounts={0,0};delassusPairsComputed=0;
        accelerationPeriod_=nextAccelerationSolve_=4;accelerationFailures_=0;lastAccelerationActiveCount_=-1;batchActive_=false;
        if(++delassusGeneration_==0){std::fill(delassusStamp_.begin(),delassusStamp_.end(),0);delassusGeneration_=1;}
        const V half=halfExtents();
        for(int tool=0;tool<2;++tool)for(int jaw=0;jaw<2;++jaw){
            const auto&p=frames_[tool][jaw];
            for(int face=0;face<int(faces_.size());++face){
                const Face&f=faces_[face];std::array<V,3> q;for(int i=0;i<3;++i)q[i]=local(p,predictedX[f[i]]);
                bool outside=false;
                for(int a=0;a<3;++a){const double lo=std::min({q[0][a],q[1][a],q[2][a]}),hi=std::max({q[0][a],q[1][a],q[2][a]});if(lo>half[a]+settings.activationDistance||hi<-half[a]-settings.activationDistance){outside=true;break;}}
                if(outside)continue;
                const V normal=normalized(cross(predictedX[f[1]]-predictedX[f[0]],predictedX[f[2]]-predictedX[f[0]]));
                if(norm(normal)<.5)continue;
                ++candidateCount;gatherFace(f,face,tool,jaw,normal,q);
            }
        }
    }
    void solve(std::vector<V>&x,const std::vector<double>&inverseMass,bool allowAcceleration=true){
        const double normalAlpha=settings.normalCompliance/(h_*h_),tangentAlpha=settings.tangentCompliance/(h_*h_);
        for(auto&c:contacts_){
            const V oldNormal=c.normal;const double gap=geometry(c,x),oldLambda=c.lambda;
            if(c.effectiveMass<=1e-20){c.lambda=0;c.tangentLambda=V(0,0,0);continue;}
            const V oldTangent=c.tangentLambda;
            const V previousVector=oldNormal*oldLambda+oldTangent;
            const V removed=metric(c,previousVector);
            const double freeGap=gap-dot(c.normal,removed);
            if(freeGap>=0){
                c.lambda=0;c.tangentLambda=V(0,0,0);
                if(dot(previousVector,previousVector)>0)apply(c,x,inverseMass,-previousVector);
                continue;
            }
            const V relative=materialPoint(x,c.ids,c.bary)-c.advected-removed;
            V t1,t2;tangentFrame(c,t1,t2);
            const V mn=metric(c,c.normal),mt1=metric(c,t1),mt2=metric(c,t2);
            const std::array<double,9> effective{
                dot(c.normal,mn)+normalAlpha,dot(c.normal,mt1),dot(c.normal,mt2),
                dot(t1,mn),dot(t1,mt1)+tangentAlpha,dot(t1,mt2),
                dot(t2,mn),dot(t2,mt1),dot(t2,mt2)+tangentAlpha};
            const auto projected=solveCoulomb(effective,{freeGap,dot(relative,t1),dot(relative,t2)},mu_);
            c.lambda=projected[0];c.tangentLambda=t1*projected[1]+t2*projected[2];
            const V change=c.normal*c.lambda+c.tangentLambda-previousVector;
            if(dot(change,change)>0)apply(c,x,inverseMass,change);
        }
        ++solveCalls_;
        int activeCount=0;for(const auto&c:contacts_)if(c.lambda>h_*h_*1e-8)++activeCount;
        if(lastAccelerationActiveCount_>=0&&std::abs(activeCount-lastAccelerationActiveCount_)>=std::max(2,lastAccelerationActiveCount_/4)){
            accelerationPeriod_=4;accelerationFailures_=0;nextAccelerationSolve_=std::min(nextAccelerationSolve_,solveCalls_+4);
        }
        if(allowAcceleration&&solveCalls_>=nextAccelerationSolve_&&contacts_.size()>1&&residual(x)>1e-6){
            const bool improved=accelerate(x,inverseMass);lastAccelerationActiveCount_=activeCount;
            if(improved){accelerationFailures_=0;accelerationPeriod_=4;}
            else if(++accelerationFailures_>=2){accelerationFailures_=0;accelerationPeriod_=std::min(32u,2*accelerationPeriod_);}
            nextAccelerationSolve_=solveCalls_+accelerationPeriod_;
        }
    }
    void finish(const std::vector<V>&x){
        samples={ToolSample{},ToolSample{}};maximumNormalViolation=maximumComplementarityError=maximumSignedDistancePenetration=0;
        const double inverseH2=1/(h_*h_);
        int row=0;
        for(auto&c:contacts_){
            const double gap=geometry(c,x);maximumNormalViolation=std::max(maximumNormalViolation,std::max(0.,-gap));
            const double alpha=settings.normalCompliance*inverseH2,complianceGap=gap+alpha*c.lambda;
            const double natural=std::abs(std::min(complianceGap,(dot(c.normal,metric(c,c.normal))+alpha)*c.lambda));
            maximumComplementarityError=std::max(maximumComplementarityError,natural);
            if(c.group==1){row+=3;continue;}
            auto&s=samples[c.tool];const int j=c.jaw;
            const V point=materialPoint(x,c.ids,c.bary),reaction=-(c.normal*c.lambda+c.tangentLambda)*inverseH2;
            const double force=norm(reaction),normalForce=c.lambda*inverseH2,tangentForce=norm(c.tangentLambda)*inverseH2;
            if(force<=settings.forceReportingThreshold){row+=3;continue;}
            ++s.contactCount;s.force+=force;s.jawContactResultantsOnTool[j]+=reaction;
            const V contactPoint=world(frames_[c.tool][j],c.boxLocal);
            distributeJawReaction(s,j,c.boxLocal,reaction);
            const V localPoint=local(frames_[c.tool][j],point),half=halfExtents();
            const double depth=std::max(0.,std::min({half[0]-std::abs(localPoint[0]),half[1]-std::abs(localPoint[1]),half[2]-std::abs(localPoint[2])}));
            s.penetration=std::max(s.penetration,depth);maximumSignedDistancePenetration=std::max(maximumSignedDistancePenetration,depth);
            const V relative=point-c.advected;s.slip=std::max(s.slip,norm(relative-c.normal*dot(relative,c.normal)));
            const V inward=frames_[c.tool][j].normal*(j?-1.:1.);
            const double projection=dot(c.normal,inward);
            if(projection>.15&&dot(contactPoint-frames_[c.tool][j].center,inward)>JawT*.1){
                ++s.inner[j];s.contactPoints.push_back(point);
                s.innerNormalForce[j]+=normalForce*projection;s.innerPressureCenter[j]+=contactPoint*(normalForce*projection);
                s.innerConstraintNormalForce[j]+=normalForce;s.innerConstraintTangentForce[j]+=tangentForce;
                ++s.innerPositiveNormalContacts[j];
                const double utilization=mu_*normalForce>1e-16?tangentForce/(mu_*normalForce):0;
                s.innerFrictionMax[j]=std::max(s.innerFrictionMax[j],utilization);if(utilization>=1-1e-6)++s.innerSaturatedContacts[j];
                V t1=frames_[c.tool][j].axis-c.normal*dot(frames_[c.tool][j].axis,c.normal);t1=normalized(t1);
                if(norm(t1)<.5)t1=normalized(cross(c.normal,frames_[c.tool][j].side));
                const V t2=cross(c.normal,t1);
                s.innerDiagnostics[j].push_back({contactPoint,-c.normal,c.lambda/h_,dot(c.tangentLambda,t1)/h_,dot(c.tangentLambda,t2)/h_,h_,row});
            }
            row+=3;
        }
        measureTruePenetration(x);
        for(auto&s:samples){s.contactResultantOnTool=s.jawContactResultantsOnTool[0]+s.jawContactResultantsOnTool[1];for(int j=0;j<2;++j)if(s.innerNormalForce[j]>0)s.innerPressureCenter[j]/=s.innerNormalForce[j];}
    }
    template<class Tools>void publish(Tools&tools,double sampleDuration)const{
        for(int k=0;k<2;++k){auto&t=tools[k];const auto&s=samples[k];
            t.force=s.force;t.penetration=s.penetration;t.contactCount=s.contactCount;t.contactPoints=s.contactPoints;
            t.contactResultantOnTool=s.contactResultantOnTool;t.jawContactResultantsOnTool=s.jawContactResultantsOnTool;t.jawVertexForces=s.jawVertexForces;
            t.contactForceSampleDuration=sampleDuration;t.contactForceSampleValid=true;
            for(int j=0;j<2;++j){t.inner[j]=s.inner[j];t.innerNormalForce[j]=s.innerNormalForce[j];t.innerPressureCenter[j]=s.innerPressureCenter[j];
                t.innerConstraintNormalForce[j]=s.innerConstraintNormalForce[j];t.innerConstraintTangentForce[j]=s.innerConstraintTangentForce[j];t.innerFrictionMax[j]=s.innerFrictionMax[j];
                t.innerPositiveNormalContacts[j]=s.innerPositiveNormalContacts[j];t.innerSaturatedContacts[j]=s.innerSaturatedContacts[j];t.innerDiagnostics[j].clear();
                for(const auto&d:s.innerDiagnostics[j])t.innerDiagnostics[j].push_back({d.point,d.normal,d.normalImpulse,d.tangent1,d.tangent2,d.dt,d.row});
            }
        }
    }
    void addRigidSurface(int node,const V&point,const V&outward){
        if(node<0||std::size_t(node)>=nodeCount_||!oldX_)throw std::invalid_argument("Invalid Phase10 rigid contact node");
        const V n=normalized(outward);if(norm(n)<.5)throw std::invalid_argument("Invalid Phase10 rigid contact normal");
        Contact c;c.ids={node,node,node};c.bary=V(1,0,0);c.group=1;c.tool=c.jaw=c.face=-1;
        c.normal=c.rigidNormal=n;c.rigidPoint=point;c.advected=(*oldX_)[node];cache(c);
    }
    void beginSolveBatch(const std::vector<V>&x){
        if(batchActive_||x.size()!=nodeCount_)throw std::logic_error("Invalid Phase10 contact batch start");
        batchPositions_=x;batchMultipliers_.resize(contacts_.size());workingNodes_.clear();std::vector<bool>seen(nodeCount_,false);
        for(std::size_t i=0;i<contacts_.size();++i){const auto&c=contacts_[i];batchMultipliers_[i]=c.normal*c.lambda+c.tangentLambda;for(int j=0;j<3;++j)if(c.bary[j]!=0&&!seen[c.ids[j]]){seen[c.ids[j]]=true;workingNodes_.push_back(c.ids[j]);}}
        std::sort(workingNodes_.begin(),workingNodes_.end());batchActive_=true;
    }
    void endSolveBatch(std::vector<V>&x){
        if(!batchActive_)throw std::logic_error("Invalid Phase10 contact batch end");
        batchActive_=false;x=batchPositions_;
        for(std::size_t i=0;i<contacts_.size();++i){const auto&c=contacts_[i];const V change=c.normal*c.lambda+c.tangentLambda-batchMultipliers_[i];if(dot(change,change)>0)apply(c,x,*inverseMass_,change);}
    }
    std::size_t workingNodeCount()const{return workingNodes_.size();}
    const std::vector<FacePatch>& patches()const{return patches_;}
    std::size_t size(int group=-1)const{if(group<0)return contacts_.size();return std::count_if(contacts_.begin(),contacts_.end(),[&](const Contact&c){return c.group==group;});}
    double residual(const std::vector<V>&x,int group=-1)const{
        double result=0;const double alpha=settings.normalCompliance/(h_*h_);
        for(const auto&source:contacts_){if(group>=0&&source.group!=group)continue;auto c=source;const double gap=geometry(c,x)+alpha*c.lambda;const double natural=std::abs(std::min(gap,(dot(c.normal,metric(c,c.normal))+alpha)*c.lambda));result=std::max(result,natural);}
        return result;
    }
    ResidualDiagnostic worstResidual(const std::vector<V>&x)const{
        ResidualDiagnostic result;const double alpha=settings.normalCompliance/(h_*h_);
        for(const auto&source:contacts_){
            if(source.group==1)continue;
            auto c=source;const double gap=geometry(c,x),mass=dot(c.normal,metric(c,c.normal));
            const double error=std::abs(std::min(gap+alpha*c.lambda,(mass+alpha)*c.lambda));
            if(error>result.residual){
                result.residual=error;result.gap=gap;result.lambda=c.lambda;result.normalMobility=mass;
                result.frictionUtilization=mu_*c.lambda>0?norm(c.tangentLambda)/(mu_*c.lambda):0;
                result.tool=c.tool;result.jaw=c.jaw;result.face=c.face;result.nodes=c.ids;result.bary=c.bary;
                result.point=materialPoint(x,c.ids,c.bary);result.normal=c.normal;result.entryNormal=direction(frames_[c.tool][c.jaw],c.initialNormalLocal);
            }
        }
        return result;
    }
    bool usesDenseMobility()const{return dense_;}
};
}
