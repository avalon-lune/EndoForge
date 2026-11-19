#pragma once
#include <array>
#include <cmath>
#include <limits>
#include <vector>
#include <nlohmann/json.hpp>

namespace phase11audit {
using Resultants = std::array<std::array<double,3>,2>;
struct Sample {
    int substep;
    double h;
    Resultants force;
    bool valid;
};
struct FrameForce {
    std::vector<Sample> samples;
    int trial=0,policy=-1,requestedParts=0;
    bool committed=false;
    double start=0,duration=0;
    Resultants impulse{};

    template<class Tools>
    void append(int substep,double h,const Tools& tools,bool positional){
        Sample row{substep,h,{},std::isfinite(h)&&h>0&&substep==int(samples.size())+1};
        for(int k=0;k<2;++k){
            const auto& tool=tools[k];
            // FEM contacts() refreshes signed jaw forces at every substep, and
            // its public "valid" flag is set only upon whole-frame acceptance.
            // The positional solvers already publish a per-substep source flag.
            if(positional)row.valid&=tool.contactForceSampleValid&&tool.contactForceSampleDuration==h;
            for(int axis=0;axis<3;++axis){
                const double f=tool.contactResultantOnTool[axis];
                row.force[k][axis]=f;
                row.valid&=std::isfinite(f)&&std::isfinite(tool.jawContactResultantsOnTool[0][axis])&&
                           std::isfinite(tool.jawContactResultantsOnTool[1][axis]);
                impulse[k][axis]+=h*f;
            }
        }
        duration+=h;samples.push_back(row);
    }

    nlohmann::json data(double frameDt,bool detail=true) const{
        using json=nlohmann::json;
        bool valid=committed&&requestedParts>0&&samples.size()==std::size_t(requestedParts)&&
                   std::isfinite(start)&&std::isfinite(duration)&&
                   std::abs(duration-frameDt)<=32*std::numeric_limits<double>::epsilon()*frameDt;
        json raw=json::array();
        for(const auto& row:samples){
            valid&=row.valid;
            if(detail)raw.push_back({{"substep",row.substep},{"duration_s",row.h},{"source_valid",row.valid},
                           {"contact_resultants_on_tools_n",row.force}});
        }
        Resultants average{};
        if(valid)for(int k=0;k<2;++k)for(int axis=0;axis<3;++axis){
            // The mean of a single sample is exactly the source value.
            average[k][axis]=samples.size()==1?samples.front().force[k][axis]:impulse[k][axis]/duration;
            valid&=std::isfinite(average[k][axis])&&std::isfinite(impulse[k][axis]);
        }
        return {{"schema","endoforge.phase11.accepted-frame-force.v1"},{"frame_accepted",committed},
                {"valid",valid},{"accepted_substeps",samples.size()},{"accepted_duration_s",duration},
                {"frame_start_s",committed?json(start):json(nullptr)},
                {"frame_end_s",committed?json(start+frameDt):json(nullptr)},
                {"accepted_trial",committed?json(trial):json(nullptr)},{"accepted_policy",committed?json(policy):json(nullptr)},
                {"requested_parts",committed?json(requestedParts):json(nullptr)},
                {"contact_impulses_on_tools_n_s",valid?json(impulse):json(nullptr)},
                {"mean_contact_resultants_on_tools_n",valid?json(average):json(nullptr)},
                {"accepted_substep_samples",raw}};
    }
};
}
