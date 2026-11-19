#pragma once
#include "FrameForceAudit.h"

namespace phase11audit {
inline bool recordingEnabled = true;

struct TeacherFrameForce : FrameForce {
    using JawResultants = std::array<Resultants, 2>;
    std::vector<JawResultants> jawSamples;

    template<class Tools>
    void append(int substep, double h, const Tools& tools, bool positional) {
        FrameForce::append(substep, h, tools, positional);
        auto& sample = samples.back();
        JawResultants jaws{};
        for (int hand = 0; hand < 2; ++hand) {
            for (int axis = 0; axis < 3; ++axis) {
                for (int jaw = 0; jaw < 2; ++jaw)
                    jaws[hand][jaw][axis] = tools[hand].jawContactResultantsOnTool[jaw][axis];
                const double sum = jaws[hand][0][axis] + jaws[hand][1][axis];
                sample.valid &= std::abs(sample.force[hand][axis] - sum) <= 1e-9;
            }
        }
        jawSamples.push_back(jaws);
    }

    nlohmann::json data(double frameDt, bool detail) const {
        auto result = FrameForce::data(frameDt, detail);
        if (detail) {
            auto& raw = result.at("accepted_substep_samples");
            for (std::size_t i = 0; i < jawSamples.size(); ++i)
                raw.at(i)["signed_contact_resultants_on_jaws_n"] = jawSamples[i];
            result["force_convention"] = "world Cartesian contact reaction on each instrument, two jaws per instrument";
        } else {
            result.erase("accepted_substep_samples");
        }
        return result;
    }
};
}
