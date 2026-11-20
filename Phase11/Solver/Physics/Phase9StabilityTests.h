#pragma once

// A diagnostic restart from an observed state. Contact mappings are rebuilt,
// so this is explicitly distinct from an exact action replay from rest.
int testPhase9StabilityCheckpoint(Phase4Session& session,
                                  const std::filesystem::path& output,
                                  const json& options) {
    auto& tissue = session.tissue;
    if (!tissue.config.phase9Outputs())
        throw std::invalid_argument("A Phase9 checkpoint requires Phase9 assets");
    std::ifstream input(options.at("phase9_checkpoint").get<std::string>());
    if (!input) throw std::runtime_error("Cannot open Phase9 checkpoint");
    json document;
    input >> document;
    const auto& state = document.contains("native_state") ? document.at("native_state") : document;
    if (state.at("asset_fingerprint") != tissue.config.anatomy->fingerprint)
        throw std::invalid_argument("Checkpoint mesh fingerprint differs");
    if (!state.at("healthy").get<bool>())
        throw std::invalid_argument("Checkpoint must be an accepted healthy state");
    const auto vector = [](const json& value) {
        return V(value.at(0).get<double>(), value.at(1).get<double>(), value.at(2).get<double>());
    };
    std::vector<V> positions, velocities;
    for (const auto& value : state.at("vertices")) positions.push_back(vector(value));
    for (const auto& value : state.at("velocities_m_s")) velocities.push_back(vector(value));
    if (positions.size() != tissue.rest.size() || velocities.size() != positions.size())
        throw std::invalid_argument("Checkpoint node count differs");
    for (int k = 0; k < 2; ++k) {
        auto& tool = tissue.tools[k];
        const auto& saved = state.at("tools").at(k);
        tool.tip = vector(saved.at("tip_m"));
        tool.commanded = vector(state.at("commanded_tips_m").at(k));
        tool.roll = saved.at("roll_deg").get<double>();
        tool.commandedRoll = state.at("commanded_rolls_deg").at(k).get<double>();
        tool.angle = saved.at("jaw_angle_deg").get<double>();
        tool.holdAngle = saved.at("commanded_latch_angle_deg").get<double>();
        tool.establishedAngle = saved.at("initial_contact_jaw_angle_deg").get<double>();
        tool.closed = options.at("closed").at(k).get<double>();
        tool.grasping = saved.at("grasping").get<bool>();
        tool.latched = tool.grasping;
        tool.gripState = saved.at("grip_state").get<std::string>();
        tool.needsOpen = tool.gripState == "slipping";
        tool.force = saved.at("force_n").get<double>();
        for (int jaw = 0; jaw < 2; ++jaw) {
            tool.inner[jaw] = saved.at("inner_contacts").at(jaw).get<int>();
            tool.innerNormalForce[jaw] = saved.at("inner_normal_force_n").at(jaw).get<double>();
        }
        // Newer public fields allow a better diagnostic restart. The original
        // per-jaw, per-vertex loads, anchors, and private predictor history
        // cannot be recovered from the presentation log.
        if(options.value("restore_public_contact",false)){
            tool.contactCount=saved.at("contact_count").get<int>();
            tool.contactForceSampleValid=saved.at("contact_force_sample_valid").get<bool>();
            tool.needsOpen=saved.at("open_acknowledgement_required").get<bool>();
            tool.overloadRelease=saved.at("overload_release_active").get<bool>();
            tool.slip=saved.at("slip_distance_m").get<double>();
            if(tool.contactForceSampleValid){
                tool.contactForceSampleDuration=saved.at("contact_force_sample_duration_s").get<double>();
                tool.contactResultantOnTool=vector(saved.at("contact_resultant_on_tool_n"));
                for(int jaw=0;jaw<2;++jaw)
                    tool.jawContactResultantsOnTool[jaw]=vector(saved.at("jaw_contact_resultants_on_tool_n").at(jaw));
            }
        }
    }
    auto previousRoot = tissue.root;
    tissue.root.reset();
    tissue.create(positions, velocities);
    sofa::simulation::node::unload(previousRoot);
    tissue.time = state.at("time").get<double>();
    tissue.root->setTime(tissue.time);
    tissue.frame = state.at("frame").get<uint64_t>();
    tissue.preferredSubsteps = state.at("adaptive_solver").at("preferred_next_substeps").get<int>();
    tissue.substepRecoveryFrames = state.at("adaptive_solver").at("coarsening_cooldown_remaining").get<int>();
    tissue.activeTool = state.at("active_tool").get<int>();
    tissue.minVolume = state.at("min_tet_volume_ratio").get<double>();
    tissue.minArea = state.at("min_triangle_area_ratio").get<double>();
    session.stepIndex = state.at("session").at("step_index").get<uint64_t>();
    for (int k = 0; k < 2; ++k) if (tissue.tools[k].grasping) tissue.captureAnchor(k);
    if(options.contains("target_offsets_m"))for(int k=0;k<2;k++)tissue.tools[k].commanded=tissue.limitTip(k,tissue.tools[k].tip+vector(options.at("target_offsets_m").at(k)));
    const auto checkpointAudit=[&](){
        bool positionsFinite=true,velocitiesFinite=true;
        for(const auto&v:tissue.dofs->x.getValue())positionsFinite&=std::isfinite(length(v));
        for(const auto&v:tissue.dofs->v.getValue())velocitiesFinite&=std::isfinite(length(v));
        return json{{"node_count",tissue.dofs->x.getValue().size()},{"velocity_count",tissue.dofs->v.getValue().size()},{"positions_finite",positionsFinite},{"velocities_finite",velocitiesFinite}};
    };

    std::filesystem::create_directories(output.parent_path());
    std::ofstream trace(output.string() + ".steps.jsonl", std::ios::binary);
    const int count = options.value("steps", 90);
    if (count < 1 || count > 27000) throw std::invalid_argument("Checkpoint steps out of range");
    json report = {{"schema", "endoforge.phase9-checkpoint-probe.v1"},
                   {"diagnostic_only", true}, {"options", options},
                   {"scope", "Observed x/v and public tool fields restored; SOFA contact graph rebuilt. Closed flags are supplied from sampled telemetry. This is not exact historical action replay."},
                   {"config", tissue.config.data()}, {"steps", json::array()}};
    for (int step = 0; step < count && tissue.healthy; ++step) {
        if (options.contains("release_at") && step == options.at("release_at").get<int>())
            for (auto& tool : tissue.tools) tool.closed = 0;
        if (options.contains("withdraw_at") && step >= options.at("withdraw_at").get<int>())
            for (auto& tool : tissue.tools) tool.commanded = tool.tip + unit(tool.pivot - tool.tip) * .0002;
        tissue.profileSubstepAttempts=options.value("profile_substeps",false);
        tissue.allowOpenContactContinuation=options.value("open_contact_continuation",true);
        if(tissue.xpbdSolver)tissue.xpbdSolver->allowOpenJawForcing=options.value("open_jaw_forcing",true);
        tissue.profiledSubsteps=nullptr;
        session.step();
        auto sample = tissue.state();
        sample["checkpoint_audit"]=checkpointAudit();
        sample.erase("vertices"); sample.erase("triangles"); sample.erase("jaw_poses");
        sample["probe_step"] = step;
        trace << sample.dump() << '\n';
        report["steps"].push_back({{"step", step}, {"healthy", tissue.healthy},
            {"time_s", tissue.time}, {"minimum_volume", tissue.minVolume},
            {"minimum_area", tissue.minArea}, {"step_ms", tissue.stepMs},
            {"substeps", tissue.lastSubsteps}, {"rejected", tissue.rejectedStepQuality}});
    }
    trace.close();
    report["healthy"] = tissue.healthy;
    report["safety_stops"] = tissue.safetyStops;
    report["final_state"] = tissue.state();
    if(tissue.profileSubstepAttempts)report["final_state"]["diagnostic_attempts"]=tissue.profiledSubsteps;
    report["final_state"]["checkpoint_audit"]=checkpointAudit();
    Phase4Session::writeJson(output, report);
    return tissue.healthy ? 0 : 2;
}
