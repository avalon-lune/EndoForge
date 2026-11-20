#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <chrono>
#include <functional>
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
    Face nodes{-1,-1,-1};V bary{0,0,0},boxLocal{0,0,0};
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
    struct PastLoad { int tool,jaw; Face ids; V bary,point,normal,force; };
    struct TractionSnapshot {std::vector<PastLoad> loads;std::vector<V> positions;};
    TractionSnapshot committedTraction_,provisionalTraction_;
    std::vector<std::vector<std::size_t>> tractionContactsByNode_;
    std::vector<std::size_t> adjacentContacts_;
    int stagedSubsteps_=0;
    bool tractionAttempt_=false;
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
    // HYBRID evaluates M^{-1} J^T only on the nodal support of the contact
    // problem during its sweeps. The net change of J^T lambda is then lifted
    // exactly once to the entire tissue using the same rest-metric factor.
    std::function<void(const std::vector<V>&,std::vector<V>&)> lift_;
    std::function<const double*(int)> selectedColumns_;
    mutable std::vector<const double*> nodeColumns_;
    std::vector<int> supportIndex_;
    bool compactReady_=false;
    mutable std::vector<std::array<double,9>> supportBlocks_;
    mutable std::vector<unsigned char> columnReady_;
    struct FrameMetric {V normal,t1,t2;std::array<double,9> local;};
    std::vector<FrameMetric> frozenFrames_;
    std::vector<V> jawLocalNodes_;
    std::vector<unsigned char> jawOutcodes_;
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
    std::array<double,9> nodalBlock(int node,const Contact& column)const{
        std::array<double,9> block{};
        const std::size_t dofs=3*nodeCount_;
        for(int j=0;j<3;++j)if(column.bary[j]!=0){
            const double w=column.bary[j];
            const int id=column.ids[j];
            const double* columns;
            if(selectedColumns_){
                auto& cached=nodeColumns_[id];
                if(!cached)cached=selectedColumns_(id);
                columns=cached;
            }else{
                columns=mobility_+dofs*(3*std::size_t(id));
            }
            for(int axis=0;axis<3;++axis){
                const double* entries=columns+dofs*axis+3*std::size_t(node);
                for(int a=0;a<3;++a)block[3*a+axis]+=w*entries[a];
            }
        }
        return block;
    }
    void cache(Contact c){
        const Face&ids=c.ids;const V&b=c.bary;
        if(lift_ && spatial_){
            for(int i=0;i<3;++i)if(b[i]!=0){
                const auto block=nodalBlock(ids[i],c);
                for(int k=0;k<9;++k)c.metric[k]+=b[i]*block[k];
            }
            c.effectiveMass=(c.metric[0]+c.metric[4]+c.metric[8])/3.;
        }else if(spatial_){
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
            compactReady_=false;
            if(lift_)frozenFrames_.push_back(buildFrame(c));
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
        return geometryAtPoint(c,materialPoint(x,c.ids,c.bary));
    }
    double geometryAtPoint(Contact&c,const V&point)const{
        if(c.group==1){c.normal=c.rigidNormal;return dot(point-c.rigidPoint,c.normal)-settings.contactOffset;}
        const auto&p=frames_[c.tool][c.jaw];const V q=local(p,point);
        if(lift_ && settings.freezeSupportingPlanes){
            // Projection onto the box is nonexpansive. Every point in this
            // ball satisfies the original test for a frozen supporting plane.
            const V fromSupport=q-c.supportBoxLocal;
            const double radius=settings.maximumSupportingFeatureTravel;
            if(radius>=0. && dot(fromSupport,fromSupport)<radius*radius*(1.-1e-12)){
                c.normal=frozenFrames_[c.ordinal].normal;c.boxLocal=c.supportBoxLocal;
                return dot(fromSupport,c.initialNormalLocal)-settings.contactOffset;
            }
        }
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
        if(lift_ && spatial_){
            ensureSupportColumn(column);
            for(int i=0;i<3;++i)if(row.bary[i]!=0){
                const auto& g=supportBlocks_[column.ordinal*workingNodes_.size()+supportIndex_[row.ids[i]]];
                for(int k=0;k<9;++k)block[k]+=row.bary[i]*g[k];
            }
        }else if(spatial_){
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
    FrameMetric buildFrame(const Contact& c)const{
        FrameMetric frame;frame.normal=c.normal;tangentFrame(c,frame.t1,frame.t2);
        const V a=metric(c,c.normal),b=metric(c,frame.t1),d=metric(c,frame.t2);
        frame.local={dot(c.normal,a),dot(c.normal,b),dot(c.normal,d),
                     dot(frame.t1,a),dot(frame.t1,b),dot(frame.t1,d),
                     dot(frame.t2,a),dot(frame.t2,b),dot(frame.t2,d)};
        return frame;
    }
    const FrameMetric& contactFrame(const Contact& c,FrameMetric& dynamic)const{
        if(lift_){
            const auto& f=frozenFrames_[c.ordinal];
            if(c.normal[0]==f.normal[0] && c.normal[1]==f.normal[1] && c.normal[2]==f.normal[2])return f;
        }
        dynamic=buildFrame(c);return dynamic;
    }
    void ensureSupportColumn(const Contact& c)const{
        if(columnReady_[c.ordinal])return;
        const std::size_t offset=c.ordinal*workingNodes_.size();
        for(std::size_t i=0;i<workingNodes_.size();++i)supportBlocks_[offset+i]=nodalBlock(workingNodes_[i],c);
        columnReady_[c.ordinal]=1;
    }
    double fixedPointResidual(const std::vector<V>&x,double rejectAt=std::numeric_limits<double>::infinity())const{
        double result=0;const double an=settings.normalCompliance/(h_*h_),at=settings.tangentCompliance/(h_*h_);
        for(const auto&source:contacts_){
            auto c=source;const double gap=geometry(c,x);
            if(c.effectiveMass<=1e-20){result=std::max(result,std::max(0.,-gap));continue;}
            const V old=source.normal*source.lambda+source.tangentLambda;
            if(gap>=0. && old[0]==0. && old[1]==0. && old[2]==0.) continue;
            const V removed=metric(c,old),relative=materialPoint(x,c.ids,c.bary)-c.advected-removed;
            FrameMetric dynamic;const auto& frame=contactFrame(c,dynamic);
            auto a=frame.local;a[0]+=an;a[4]+=at;a[8]+=at;
            const auto solution=solveCoulomb(a,{gap-dot(c.normal,removed),dot(relative,frame.t1),dot(relative,frame.t2)},mu_);
            const V change=c.normal*solution[0]+frame.t1*solution[1]+frame.t2*solution[2]-old;
            result=std::max(result,norm(metric(c,change)));
            if(result>=rejectAt)return result;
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
            if(settings.usePatchNewton&&strictTarget==0&&count>=24&&actualTools[0]&&actualTools[1]){
                const auto labels=handPatchLabels(owners,loaded,points,blocks);lastPatchContactCounts={0,0};for(int label:labels)++lastPatchContactCounts[label];
                const auto started=std::chrono::steady_clock::now();++patchNewtonAttempts;
                prepared=phase10dual::solvePatches(localD,free,initial,mu_,labels,answer)&&answer.size()==dofs&&answer.allFinite();
                patchNewtonMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();if(prepared)++patchNewtonCandidates;
            }
            if(!prepared){const auto started=std::chrono::steady_clock::now();prepared=phase10dual::solve(localD,free,initial,mu_,answer,strictTarget>0?strictTarget:5e-7,strictTarget>0?32:12)&&answer.size()==dofs&&answer.allFinite();globalNewtonMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();}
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
        const double before=fixedPointResidual(x);if(!(before>(strictTarget>0?strictTarget:1e-8)))return false;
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
            const double after=fixedPointResidual(trial,before*(1-1e-4*fraction));
            if(std::isfinite(after)&&after<before*(1-1e-4*fraction)){x.swap(trial);++accelerationAccepted;return true;}
            contacts_=saved;
        }
        return false;
    }
    void apply(const Contact&c,std::vector<V>&x,const std::vector<double>&inverseMass,const V&delta){
        if(lift_ && spatial_){
            if(!batchActive_)throw std::logic_error("Compact mobility requires an active batch");
            ensureSupportColumn(c);
            const auto offset=c.ordinal*workingNodes_.size();
            for(std::size_t i=0;i<workingNodes_.size();++i)
                x[workingNodes_[i]]+=multiply(supportBlocks_[offset+i],delta);
        }else if(spatial_){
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
    template<class Visitor>
    void visitPotentialFaces(const std::vector<V>& x,const JawPose& jaw,double margin,Visitor visit){
        const V half=halfExtents();jawLocalNodes_.resize(x.size());jawOutcodes_.resize(x.size());
        for(std::size_t i=0;i<x.size();++i){
            const V q=local(jaw,x[i]);jawLocalNodes_[i]=q;
            unsigned code=0;
            for(int a=0;a<3;++a){
                if(q[a]>half[a]+margin)code|=1u<<(2*a);
                if(q[a]<-half[a]-margin)code|=1u<<(2*a+1);
            }
            jawOutcodes_[i]=static_cast<unsigned char>(code);
        }
        for(std::size_t i=0;i<faces_.size();++i){
            const auto& f=faces_[i];
            // All three vertices must lie strictly outside the same box face.
            if(jawOutcodes_[f[0]]&jawOutcodes_[f[1]]&jawOutcodes_[f[2]])continue;
            visit(int(i),f,std::array<V,3>{jawLocalNodes_[f[0]],jawLocalNodes_[f[1]],jawLocalNodes_[f[2]]});
        }
    }
    void measureTruePenetration(const std::vector<V>&x){
        const V half=halfExtents();
        for(int tool=0;tool<2;++tool)for(int jaw=0;jaw<2;++jaw){
          visitPotentialFaces(x,frames_[tool][jaw],0.,[&](int,const Face&,const std::array<V,3>& q){
            Polygon triangle;triangle.count=3;for(int i=0;i<3;++i)triangle.v[i]={q[i],V(0,0,0)};
            const auto intersects=[&](double depth){auto polygon=triangle;for(int a=0;a<3&&polygon.count;++a){polygon=clip(polygon,a,1,half[a]-depth);polygon=clip(polygon,a,-1,half[a]-depth);}return polygon.count>0;};
            if(!intersects(0))return;
            // The largest eroded box that intersects this true triangle gives
            // its maximum signed solid penetration, including face interiors.
            double lo=0,hi=std::min({half[0],half[1],half[2]});
            for(int i=0;i<12;++i){const double mid=(lo+hi)*.5;if(intersects(mid))lo=mid;else hi=mid;}
            samples[tool].penetration=std::max(samples[tool].penetration,hi);
            maximumSignedDistancePenetration=std::max(maximumSignedDistancePenetration,hi);
          });
        }
    }
public:
    struct IterationState { std::vector<Contact> contacts; };
    IterationState iterationState() const {
        if(batchActive_)throw std::logic_error("Cannot snapshot an active contact batch");
        return {contacts_};
    }
    void restoreIteration(const IterationState& state) {
        if(batchActive_||state.contacts.size()!=contacts_.size())throw std::logic_error("Invalid contact iteration restore");
        contacts_=state.contacts;
    }
    struct CoupledData {
        std::array<int,3> ids;
        Eigen::Vector3d bary,impulse,residual;
        Eigen::Matrix3d positionDerivative,impulseDerivative;
    };
    std::vector<CoupledData> coupledEquations(const std::vector<V>& positions,bool derivatives,bool eliminateInactive=false)const {
        std::vector<CoupledData> result;result.reserve(contacts_.size());
        auto ev=[](const V& v){return Eigen::Vector3d(v[0],v[1],v[2]);};
        for(const auto& stored:contacts_) {
            auto c=stored;const double gap=geometry(c,positions);
            V t1,t2;tangentFrame(c,t1,t2);
            Eigen::Matrix3d basis,w;
            basis.col(0)=ev(c.normal);basis.col(1)=ev(t1);basis.col(2)=ev(t2);
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)w(i,j)=c.metric[3*i+j];
            if(c.effectiveMass<=1e-20)throw std::runtime_error("Zero-mobility coupled reference contact");
            const Eigen::Vector3d q=ev(stored.normal*stored.lambda+stored.tangentLambda);
            Eigen::Matrix3d a=basis.transpose()*w*basis;
            a(0,0)+=settings.normalCompliance/(h_*h_);a(1,1)+=settings.tangentCompliance/(h_*h_);a(2,2)+=settings.tangentCompliance/(h_*h_);
            const Eigen::Vector3d relative=ev(materialPoint(positions,c.ids,c.bary)-c.advected);
            Eigen::Vector3d free=basis.transpose()*(relative-w*q);
            free[0]=gap-basis.col(0).dot(w*q);
            std::array<double,9> metricLocal{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)metricLocal[3*i+j]=a(i,j);
            auto returned=[&](const Eigen::Vector3d& value){const auto solved=solveCoulomb(metricLocal,{value[0],value[1],value[2]},mu_);return Eigen::Vector3d(solved[0],solved[1],solved[2]);};
            CoupledData row;row.ids=c.ids;row.bary=ev(c.bary);row.impulse=q;
            row.residual=w*(q-basis*returned(free));
            row.positionDerivative.setZero();row.impulseDerivative.setZero();
            if(eliminateInactive && q.isZero(0.) && free[0]>1e-11){
                // Prove that every sample used by the existing central difference
                // has zero Coulomb return. This also covers transitions between
                // a box edge and the initially frozen supporting plane.
                const V point=materialPoint(positions,c.ids,c.bary);
                bool separated=true;
                for(int axis=0;axis<3 && separated;++axis){
                    V plus=point,minus=point;plus[axis]+=1e-10;minus[axis]-=1e-10;
                    auto p=stored,m=stored;
                    separated=geometryAtPoint(p,plus)>=0. && geometryAtPoint(m,minus)>=0.;
                }
                if(separated){
                    row.impulseDerivative=w;
                    result.push_back(std::move(row));
                    continue;
                }
            }
            if(derivatives) {
                // The local return derivative supplies the impulse block.
                // The position block also differentiates the changing support
                // normal and frame at box edges, using the actual geometry law.
                Eigen::Matrix3d d;constexpr double epsilon=1e-11;
                for(int j=0;j<3;++j){auto plus=free,minus=free;plus[j]+=epsilon;minus[j]-=epsilon;d.col(j)=(returned(plus)-returned(minus))/(2*epsilon);}
                const Eigen::Matrix3d world=basis*d*basis.transpose();
                row.impulseDerivative=w*(Eigen::Matrix3d::Identity()+world*w);
                auto atPoint=[&](const V& point) {
                    auto shifted=stored;const double shiftedGap=geometryAtPoint(shifted,point);
                    V tangent1,tangent2;tangentFrame(shifted,tangent1,tangent2);
                    Eigen::Matrix3d frame;frame.col(0)=ev(shifted.normal);frame.col(1)=ev(tangent1);frame.col(2)=ev(tangent2);
                    Eigen::Matrix3d localMetric=frame.transpose()*w*frame;
                    localMetric(0,0)+=settings.normalCompliance/(h_*h_);localMetric(1,1)+=settings.tangentCompliance/(h_*h_);localMetric(2,2)+=settings.tangentCompliance/(h_*h_);
                    std::array<double,9> coefficients{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)coefficients[3*i+j]=localMetric(i,j);
                    Eigen::Vector3d offset=frame.transpose()*(ev(point-shifted.advected)-w*q);offset[0]=shiftedGap-frame.col(0).dot(w*q);
                    const auto solution=solveCoulomb(coefficients,{offset[0],offset[1],offset[2]},mu_);
                    return Eigen::Vector3d(w*(q-frame*Eigen::Vector3d(solution[0],solution[1],solution[2])));
                };
                const V point=materialPoint(positions,c.ids,c.bary);constexpr double pointEpsilon=1e-10;
                for(int j=0;j<3;++j){V plus=point,minus=point;plus[j]+=pointEpsilon;minus[j]-=pointEpsilon;row.positionDerivative.col(j)=(atPoint(plus)-atPoint(minus))/(2*pointEpsilon);}
            }
            result.push_back(std::move(row));
        }
        return result;
    }
    // Eliminate tissue displacement using the cached rest-metric mobility:
    // (Cq + Cx J H^-1 Jt) dq = -c - Cx J H^-1 r.
    // Inactive rows with c=Cx=0 admit dq=0 exactly and need no dense block.
    bool condensedCorrection(const std::vector<CoupledData>& equations,
                             const std::vector<Eigen::Vector3d>& materialShift,
                             std::vector<Eigen::Vector3d>& positions,
                             std::vector<Eigen::Vector3d>& impulses)const {
        if(!lift_ || !compactReady_ || equations.size()!=contacts_.size())return false;
        std::vector<int> active;
        for(int i=0;i<int(equations.size());++i)
            if(!equations[i].positionDerivative.isZero(0.) || !equations[i].residual.isZero(0.))
                active.push_back(i);
        positions=materialShift;
        impulses.assign(contacts_.size(),Eigen::Vector3d::Zero());
        if(active.empty())return true;
        const int dimensions=3*int(active.size());
        Eigen::MatrixXd matrix(dimensions,dimensions);
        Eigen::VectorXd rhs(dimensions);
        using RowMatrix=Eigen::Matrix<double,3,3,Eigen::RowMajor>;
        for(int i=0;i<int(active.size());++i){
            const auto& row=equations[active[i]];
            Eigen::Vector3d shift=Eigen::Vector3d::Zero();
            for(int k=0;k<3;++k)shift+=row.bary[k]*materialShift[row.ids[k]];
            rhs.segment<3>(3*i)=-row.residual-row.positionDerivative*shift;
            for(int j=0;j<int(active.size());++j){
                const auto block=mobilityBlock(contacts_[active[i]],contacts_[active[j]]);
                matrix.block<3,3>(3*i,3*j).noalias()=row.positionDerivative*Eigen::Map<const RowMatrix>(block.data());
            }
            matrix.block<3,3>(3*i,3*i)+=row.impulseDerivative;
        }
        Eigen::VectorXd dq;
        bool solved=false;
        const double scale=std::max(rhs.norm(),1e-30);
        for(double regularization:{0.,1e-12,1e-10,1e-8,1e-6}){
            Eigen::MatrixXd shifted=matrix;
            shifted.diagonal().array()+=regularization;
            dq=shifted.partialPivLu().solve(rhs);
            if(dq.allFinite() && (matrix*dq-rhs).norm()<=1e-5*scale){solved=true;break;}
        }
        if(!solved)return false;
        std::vector<V> nodal(nodeCount_,V(0,0,0)), lifted(nodeCount_,V(0,0,0));
        for(int i=0;i<int(active.size());++i){
            const auto& row=equations[active[i]];
            const Eigen::Vector3d v=dq.segment<3>(3*i);
            impulses[active[i]]=v;
            const V load(v[0],v[1],v[2]);
            for(int k=0;k<3;++k)nodal[row.ids[k]]+=row.bary[k]*load;
        }
        lift_(nodal,lifted);
        for(std::size_t i=0;i<nodeCount_;++i)
            positions[i]+=Eigen::Vector3d(lifted[i][0],lifted[i][1],lifted[i][2]);
        return true;
    }
    void setCoupledImpulses(const std::vector<V>& positions,const std::vector<Eigen::Vector3d>& values) {
        if(batchActive_||values.size()!=contacts_.size())throw std::logic_error("Invalid coupled reference load");
        for(size_t i=0;i<values.size();++i){auto& c=contacts_[i];geometry(c,positions);const auto& v=values[i];const V q(v[0],v[1],v[2]);c.lambda=dot(q,c.normal);c.tangentLambda=q-c.normal*c.lambda;}
    }
    Settings settings;
    // Precision reference only; zero exactly preserves the released policy.
    double strictTarget=0;
    std::array<ToolSample,2> samples;
    double maximumNormalViolation=0,maximumComplementarityError=0,maximumSignedDistancePenetration=0;
    std::size_t candidateCount=0;
    int accelerationAttempts=0,accelerationAccepted=0,dualNewtonAttempts=0,dualNewtonCandidates=0,faceCentroidsPruned=0;
    int patchNewtonAttempts=0,patchNewtonCandidates=0;
    double patchNewtonMs=0,globalNewtonMs=0;
    std::array<std::size_t,2>lastPatchContactCounts{};
    mutable std::size_t delassusPairsComputed=0;
    explicit Solver(const Settings&s=Settings{}):settings(s){}
    void setContactLift(std::function<void(const std::vector<V>&,std::vector<V>&)> lift,
                        std::function<const double*(int)> columns={}){
        lift_=std::move(lift);
        selectedColumns_=std::move(columns);
    }
    void setTopology(const std::vector<V>&rest,const std::vector<Face>&triangles){
        clearTractionHistory();
        nodeCount_=rest.size();faces_=triangles;contacts_.clear();gains_.clear();keys_.clear();
        for(const auto&f:faces_)for(int i:f)if(i<0||std::size_t(i)>=nodeCount_)throw std::invalid_argument("Phase10 contact topology index out of range");
        contacts_.reserve(1024);keys_.reserve(2048);
    }
    void begin(const std::vector<V>&oldX,const std::vector<V>&predictedX,const std::vector<double>&inverseMass,
               const JawFrames&oldFrames,const JawFrames&frames,double h,double friction,const double*columnMajorMobility=nullptr,bool fullSpatialMobility=false){
        if(oldX.size()!=nodeCount_||predictedX.size()!=nodeCount_||inverseMass.size()!=nodeCount_||!(h>0)||!std::isfinite(h)||friction<0||!std::isfinite(friction))throw std::invalid_argument("Invalid Phase10 contact substep");
        oldX_=&oldX;predictedX_=&predictedX;inverseMass_=&inverseMass;oldFrames_=oldFrames;frames_=frames;h_=h;mu_=friction;
        mobility_=columnMajorMobility;dense_=mobility_!=nullptr||bool(selectedColumns_);spatial_=dense_&&fullSpatialMobility;contacts_.clear();gains_.clear();keys_.clear();patches_.clear();candidateCount=0;faceCentroidsPruned=0;
        if(selectedColumns_)nodeColumns_.assign(nodeCount_,nullptr);
        compactReady_=false;frozenFrames_.clear();
        maximumNormalViolation=maximumComplementarityError=0;solveCalls_=0;accelerationAttempts=accelerationAccepted=dualNewtonAttempts=dualNewtonCandidates=0;
        patchNewtonAttempts=patchNewtonCandidates=0;patchNewtonMs=globalNewtonMs=0;lastPatchContactCounts={0,0};delassusPairsComputed=0;
        accelerationPeriod_=nextAccelerationSolve_=4;accelerationFailures_=0;lastAccelerationActiveCount_=-1;batchActive_=false;
        if(++delassusGeneration_==0){std::fill(delassusStamp_.begin(),delassusStamp_.end(),0);delassusGeneration_=1;}
        for(int tool=0;tool<2;++tool)for(int jaw=0;jaw<2;++jaw){
            const auto&p=frames_[tool][jaw];
            visitPotentialFaces(predictedX,p,settings.activationDistance,[&](int face,const Face& f,const std::array<V,3>& q){
                const V normal=normalized(cross(predictedX[f[1]]-predictedX[f[0]],predictedX[f[2]]-predictedX[f[0]]));
                if(norm(normal)<.5)return;
                ++candidateCount;gatherFace(f,face,tool,jaw,normal,q);
            });
        }
    }
    void solve(std::vector<V>&x,const std::vector<double>&inverseMass,bool allowAcceleration=true){
        const double normalAlpha=settings.normalCompliance/(h_*h_),tangentAlpha=settings.tangentCompliance/(h_*h_);
        for(auto&c:contacts_){
            const V oldNormal=c.normal;const double gap=geometry(c,x),oldLambda=c.lambda;
            if(c.effectiveMass<=1e-20){c.lambda=0;c.tangentLambda=V(0,0,0);continue;}
            const V oldTangent=c.tangentLambda;
            if(gap>=0. && oldLambda==0. && oldTangent[0]==0. && oldTangent[1]==0. && oldTangent[2]==0.){
                c.lambda=0.;c.tangentLambda=V(0,0,0);continue;
            }
            const V previousVector=oldNormal*oldLambda+oldTangent;
            const V removed=metric(c,previousVector);
            const double freeGap=gap-dot(c.normal,removed);
            if(freeGap>=0){
                c.lambda=0;c.tangentLambda=V(0,0,0);
                if(dot(previousVector,previousVector)>0)apply(c,x,inverseMass,-previousVector);
                continue;
            }
            const V relative=materialPoint(x,c.ids,c.bary)-c.advected-removed;
            FrameMetric dynamic;const auto& frame=contactFrame(c,dynamic);
            auto effective=frame.local;effective[0]+=normalAlpha;effective[4]+=tangentAlpha;effective[8]+=tangentAlpha;
            const auto projected=solveCoulomb(effective,{freeGap,dot(relative,frame.t1),dot(relative,frame.t2)},mu_);
            c.lambda=projected[0];c.tangentLambda=frame.t1*projected[1]+frame.t2*projected[2];
            const V change=c.normal*c.lambda+c.tangentLambda-previousVector;
            if(dot(change,change)>0)apply(c,x,inverseMass,change);
        }
        ++solveCalls_;
        int activeCount=0;for(const auto&c:contacts_)if(c.lambda>h_*h_*1e-8)++activeCount;
        if(lastAccelerationActiveCount_>=0&&std::abs(activeCount-lastAccelerationActiveCount_)>=std::max(2,lastAccelerationActiveCount_/4)){
            accelerationPeriod_=4;accelerationFailures_=0;nextAccelerationSolve_=std::min(nextAccelerationSolve_,solveCalls_+4);
        }
        if(allowAcceleration&&solveCalls_>=nextAccelerationSolve_&&contacts_.size()>1&&
           (strictTarget>0?fixedPointResidual(x)>strictTarget:residual(x)>1e-6)){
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
                s.innerDiagnostics[j].push_back({contactPoint,-c.normal,c.lambda/h_,dot(c.tangentLambda,t1)/h_,dot(c.tangentLambda,t2)/h_,h_,row,c.ids,c.bary,c.boxLocal});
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
                for(const auto&d:s.innerDiagnostics[j])t.innerDiagnostics[j].push_back(d);
            }
        }
    }
    void addRigidSurface(int node,const V&point,const V&outward){
        if(node<0||std::size_t(node)>=nodeCount_||!oldX_)throw std::invalid_argument("Invalid Phase10 rigid contact node");
        const V n=normalized(outward);if(norm(n)<.5)throw std::invalid_argument("Invalid Phase10 rigid contact normal");
        Contact c;c.ids={node,node,node};c.bary=V(1,0,0);c.group=1;c.tool=c.jaw=c.face=-1;
        c.normal=c.rigidNormal=n;c.rigidPoint=point;c.advected=(*oldX_)[node];cache(c);
    }
    std::uint64_t tractionCommits=0,tractionDiscardedAttempts=0,tractionClears=0;
    int lastCommittedTractionSubsteps=0;
    std::size_t committedLoadCount()const{return committedTraction_.loads.size();}
    void clearTractionHistory(){
        committedTraction_={};provisionalTraction_={};stagedSubsteps_=0;tractionAttempt_=false;
        lastCommittedTractionSubsteps=0;++tractionClears;
    }
    void beginTractionAttempt(){
        if(tractionAttempt_)discardTractionAttempt();
        // Until the first trial substep stages an output, prediction reads the
        // committed buffer directly. The previous failed trial cannot supply it.
        tractionAttempt_=true;stagedSubsteps_=0;
    }
    void discardTractionAttempt(){
        if(tractionAttempt_)++tractionDiscardedAttempts;
        tractionAttempt_=false;stagedSubsteps_=0;
    }
    void commitTractionAttempt(){
        if(!tractionAttempt_ || !stagedSubsteps_)throw std::logic_error("No staged traction substep to commit");
        std::swap(committedTraction_,provisionalTraction_);lastCommittedTractionSubsteps=stagedSubsteps_;
        stagedSubsteps_=0;tractionAttempt_=false;++tractionCommits;
    }
    void rememberLoads(const std::vector<V>& positions){
        if(!tractionAttempt_)throw std::logic_error("Traction sampled outside a mechanical trial");
        provisionalTraction_.positions=positions;provisionalTraction_.loads.clear();
        for(const auto& c:contacts_)if(c.lambda>0.)provisionalTraction_.loads.push_back({
            c.tool,c.jaw,c.ids,c.bary,materialPoint(positions,c.ids,c.bary),c.normal,
            (c.normal*c.lambda+c.tangentLambda)/(h_*h_)});
        ++stagedSubsteps_;
    }
    int predictTraction(const std::vector<V>& unconstrained,std::vector<V>& positions,double& fraction){
        fraction=0.;
        predictorFractions={};
        if(!tractionAttempt_)throw std::logic_error("Traction prediction outside a mechanical trial");
        const auto& source=stagedSubsteps_?provisionalTraction_:committedTraction_;
        if(source.loads.empty()||source.positions.size()!=nodeCount_)return 0;
        for(std::size_t i=0;i<nodeCount_;++i)
            for(int k=0;k<3;++k)if(source.positions[i][k]!=(*oldX_)[i][k])return 0;
        std::vector<V> materialLocations,proposals(contacts_.size(),V(0,0,0));
        materialLocations.reserve(contacts_.size());
        tractionContactsByNode_.resize(nodeCount_);
        for(auto& ordinals:tractionContactsByNode_)ordinals.clear();
        for(auto& c:contacts_){
            geometry(c,positions);
            materialLocations.push_back(materialPoint(*oldX_,c.ids,c.bary));
            for(int corner=0;corner<3;++corner)if(c.bary[corner]>0.)
                tractionContactsByNode_[c.ids[corner]].push_back(c.ordinal);
        }
        for(const auto& old:source.loads){
            double nearest=settings.activationDistance*settings.activationDistance;
            std::size_t target=contacts_.size();
            adjacentContacts_.clear();
            int lists=0;
            for(int corner=0;corner<3;++corner)if(old.bary[corner]>0.){
                const auto& neighbors=tractionContactsByNode_[old.ids[corner]];
                if(!neighbors.empty()){
                    adjacentContacts_.insert(adjacentContacts_.end(),neighbors.begin(),neighbors.end());
                    ++lists;
                }
            }
            // The original search visits contact ordinals in ascending order. Equal
            // distances keep the first ordinal, even on a shared edge or vertex.
            if(lists>1)std::sort(adjacentContacts_.begin(),adjacentContacts_.end());
            const auto end=std::unique(adjacentContacts_.begin(),adjacentContacts_.end());
            for(auto index=adjacentContacts_.begin();index!=end;++index){
                const auto& c=contacts_[*index];
                if(c.tool!=old.tool || c.jaw!=old.jaw || dot(c.normal,old.normal)<.95)continue;
                const V distance=old.point-materialLocations[c.ordinal];
                const double squared=dot(distance,distance);
                if(squared>=nearest)continue;
                nearest=squared;target=c.ordinal;
            }
            if(target<contacts_.size())proposals[target]+=old.force*(h_*h_);
        }
        constexpr int groups=3;
        std::array<std::vector<V>,groups> loads,displacements;
        std::array<int,groups> active{};
        for(auto& load:loads)load.assign(nodeCount_,V(0,0,0));
        auto owner=[](const Contact& c){return c.group==1?2:c.tool;};
        for(const auto& c:contacts_){
            V& impulse=proposals[c.ordinal];
            const double normal=std::max(0.,dot(impulse,c.normal));
            V tangent=impulse-c.normal*dot(impulse,c.normal);
            const double magnitude=norm(tangent),bound=mu_*normal;
            if(magnitude>bound)tangent*=bound/magnitude;
            impulse=c.normal*normal+tangent;
            if(normal<=0.)continue;
            auto& load=loads[owner(c)];
            for(int k=0;k<3;++k)load[c.ids[k]]+=impulse*c.bary[k];
            ++active[owner(c)];
        }
        std::array<std::array<double,groups>,groups> gram{};
        std::array<double,groups> rhs{};
        for(int g=0;g<groups;++g){
            if(!active[g])continue;
            auto& shift=displacements[g];
            shift.assign(nodeCount_,V(0,0,0));
            lift_(loads[g],shift);
            for(std::size_t i=0;i<nodeCount_;++i)
                rhs[g]-=dot(positions[i]-unconstrained[i],shift[i]);
            for(int k=0;k<=g;++k)if(active[k]){
                for(std::size_t i=0;i<nodeCount_;++i)gram[g][k]+=dot(shift[i],displacements[k][i]);
                gram[k][g]=gram[g][k];
            }
        }
        double numerator=0.,denominator=0.;
        for(int g=0;g<groups;++g){
            numerator+=rhs[g];
            for(double value:gram[g])denominator+=value;
        }
        if(!(denominator>0.)||!std::isfinite(numerator))return 0;
        const double common=std::clamp(numerator/denominator,0.,1.);
        for(int g=0;g<groups;++g)if(active[g])predictorFractions[g]=common;
        // The shared fraction is a feasible starting point. Each coordinate
        // minimizes the same convex nodal displacement objective with the
        // other rigid bodies' reactions held at their current values.
        for(int sweep=0;sweep<12;++sweep){
            double maxChange=0.;
            for(int g=0;g<groups;++g)if(gram[g][g]>0.){
                double local=rhs[g];
                for(int k=0;k<groups;++k)if(k!=g)local-=gram[g][k]*predictorFractions[k];
                const double next=std::clamp(local/gram[g][g],0.,1.);
                maxChange=std::max(maxChange,std::abs(next-predictorFractions[g]));
                predictorFractions[g]=next;
            }
            if(maxChange<1e-9)break;
        }
        int count=0;
        for(int g=0;g<groups;++g)if(predictorFractions[g]>0.){
            count+=active[g];fraction+=predictorFractions[g]*active[g];
            for(std::size_t i=0;i<nodeCount_;++i)positions[i]+=displacements[g][i]*predictorFractions[g];
        }
        if(!count)return 0;
        fraction/=count;
        for(auto& c:contacts_){
            const V impulse=proposals[c.ordinal]*predictorFractions[owner(c)];
            c.lambda=std::max(0.,dot(impulse,c.normal));
            c.tangentLambda=impulse-c.normal*c.lambda;
        }
        return count;
    }
    std::array<double,3> predictorFractions{};
    void beginSolveBatch(const std::vector<V>&x){
        if(batchActive_||x.size()!=nodeCount_)throw std::logic_error("Invalid Phase10 contact batch start");
        batchPositions_=x;batchMultipliers_.resize(contacts_.size());
        for(std::size_t i=0;i<contacts_.size();++i){
            const auto& c=contacts_[i];
            batchMultipliers_[i]=c.normal*c.lambda+c.tangentLambda;
        }
        // Within a fixed gathered contact set only the impulses change between
        // these batches. The compact support columns use the same sorted nodes.
        if(!lift_ || !compactReady_){
            workingNodes_.clear();
            std::vector<bool> seen(nodeCount_,false);
            for(const auto& c:contacts_)for(int j=0;j<3;++j){
                const int node=c.ids[j];
                if(c.bary[j]!=0. && !seen[node]){
                    seen[node]=true;
                    workingNodes_.push_back(node);
                }
            }
            std::sort(workingNodes_.begin(),workingNodes_.end());
        }
        batchActive_=true;
        if(lift_ && !compactReady_){
            if(!spatial_)throw std::logic_error("Compact contact lift requires full spatial mobility");
            supportIndex_.resize(nodeCount_);
            for(std::size_t i=0;i<workingNodes_.size();++i)supportIndex_[workingNodes_[i]]=int(i);
            supportBlocks_.resize(workingNodes_.size()*contacts_.size());
            columnReady_.assign(contacts_.size(),0);
            compactReady_=true;
        }
    }
    void endSolveBatch(std::vector<V>&x){
        if(!batchActive_)throw std::logic_error("Invalid Phase10 contact batch end");
        batchActive_=false;x=batchPositions_;
        if(lift_){
            std::vector<V> load(nodeCount_,V(0,0,0));bool changed=false;
            for(std::size_t i=0;i<contacts_.size();++i){
                const auto& c=contacts_[i];const V dq=c.normal*c.lambda+c.tangentLambda-batchMultipliers_[i];
                if(dot(dq,dq)==0)continue;
                changed=true;
                for(int k=0;k<3;++k)load[c.ids[k]]+=c.bary[k]*dq;
            }
            if(changed)lift_(load,x);
            return;
        }
        for(std::size_t i=0;i<contacts_.size();++i){const auto&c=contacts_[i];const V change=c.normal*c.lambda+c.tangentLambda-batchMultipliers_[i];if(dot(change,change)>0)apply(c,x,*inverseMass_,change);}
    }
    std::size_t workingNodeCount()const{return workingNodes_.size();}
    std::vector<V> nodalPositionImpulses() const {
        std::vector<V> impulses(nodeCount_,V(0,0,0));
        for(const auto& contact:contacts_) {
            const V value=contact.normal*contact.lambda+contact.tangentLambda;
            for(int k=0;k<3;++k)impulses[contact.ids[k]]+=value*contact.bary[k];
        }
        return impulses;
    }
    std::array<double,2> coupledResiduals(const std::vector<V>& x)const{
        double normal=0.,friction=0.;
        const double alpha=settings.normalCompliance/(h_*h_);
        for(const auto& stored:contacts_){
            auto c=stored;
            const V point=materialPoint(x,c.ids,c.bary);
            const double gap=geometryAtPoint(c,point);
            const V previous=stored.normal*stored.lambda+stored.tangentLambda;
            if(gap>=0. && c.lambda==0. && previous[0]==0. && previous[1]==0. && previous[2]==0.)continue;
            const double natural=std::abs(std::min(gap+alpha*c.lambda,(dot(c.normal,metric(c,c.normal))+alpha)*c.lambda));
            normal=std::max(normal,natural);
            const V removed=metric(c,previous);
            const double freeGap=gap-dot(c.normal,removed);
            V change=-previous;
            if(freeGap<0. && c.effectiveMass>1e-20){
                const V relative=point-c.advected-removed;
                FrameMetric dynamic;const auto& frame=contactFrame(c,dynamic);
                const auto projected=solveCoulomb(frame.local,{freeGap,dot(relative,frame.t1),dot(relative,frame.t2)},mu_);
                change=c.normal*projected[0]+frame.t1*projected[1]+frame.t2*projected[2]-previous;
            }
            friction=std::max(friction,norm(metric(c,change)));
        }
        return {normal,friction};
    }
    double frictionResidual(const std::vector<V>& x)const {
        double maximum=0;
        for(const auto& stored:contacts_) {
            auto c=stored;
            const V previous=stored.normal*stored.lambda+stored.tangentLambda;
            const double gap=geometry(c,x);
            if(gap>=0. && previous[0]==0. && previous[1]==0. && previous[2]==0.)continue;
            const V removed=metric(c,previous);
            const double freeGap=gap-dot(c.normal,removed);
            V change=-previous;
            if(freeGap<0 && c.effectiveMass>1e-20) {
                const V relative=materialPoint(x,c.ids,c.bary)-c.advected-removed;
                FrameMetric dynamic;const auto& frame=contactFrame(c,dynamic);
                const auto projected=solveCoulomb(frame.local,{freeGap,dot(relative,frame.t1),dot(relative,frame.t2)},mu_);
                change=c.normal*projected[0]+frame.t1*projected[1]+frame.t2*projected[2]-previous;
            }
            maximum=std::max(maximum,norm(metric(c,change)));
        }
        return maximum;
    }
    bool belowTolerance(const std::vector<V>& state,double target,bool testFriction)const {
        const double alpha=settings.normalCompliance/(h_*h_);
        for(const auto& stored:contacts_){
            auto contact=stored;
            const V point=materialPoint(state,contact.ids,contact.bary);
            const double gap=geometryAtPoint(contact,point);
            const V previous=stored.normal*stored.lambda+stored.tangentLambda;
            if(gap>=0. && previous[0]==0. && previous[1]==0. && previous[2]==0.)continue;
            const double normalMetric=dot(contact.normal,metric(contact,contact.normal));
            const double normalError=std::abs(std::min(gap+alpha*contact.lambda,(normalMetric+alpha)*contact.lambda));
            if(!(normalError<target))return false;
            if(!testFriction)continue;
            const V removed=metric(contact,previous);
            const double freeGap=gap-dot(contact.normal,removed);
            V change=-previous;
            if(freeGap<0. && contact.effectiveMass>1e-20){
                const V relative=point-contact.advected-removed;
                FrameMetric dynamic;
                const auto& frame=contactFrame(contact,dynamic);
                const auto projected=solveCoulomb(frame.local,{freeGap,dot(relative,frame.t1),dot(relative,frame.t2)},mu_);
                change=contact.normal*projected[0]+frame.t1*projected[1]+frame.t2*projected[2]-previous;
            }
            if(!(norm(metric(contact,change))<target))return false;
        }
        return true;
    }
    const std::vector<FacePatch>& patches()const{return patches_;}
    std::size_t size(int group=-1)const{if(group<0)return contacts_.size();return std::count_if(contacts_.begin(),contacts_.end(),[&](const Contact&c){return c.group==group;});}
    std::array<double,2> groupResiduals(const std::vector<V>& x)const{
        std::array<double,2> result{};
        const double alpha=settings.normalCompliance/(h_*h_);
        for(const auto& source:contacts_){
            auto c=source;
            const double gap=geometry(c,x)+alpha*c.lambda;
            const double error=std::abs(std::min(gap,(dot(c.normal,metric(c,c.normal))+alpha)*c.lambda));
            result.at(c.group)=std::max(result.at(c.group),error);
        }
        return result;
    }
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
