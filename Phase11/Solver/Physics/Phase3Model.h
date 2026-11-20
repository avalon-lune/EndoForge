#pragma once
#include <set>
#include <numeric>
#include <queue>
#include <sofa/simulation/MechanicalOperations.h>
#include <sofa/simulation/task/MainTaskSchedulerRegistry.h>
#include <sofa/simulation/task/TaskScheduler.h>
#include "AnatomyAsset.h"
#include "Phase5Intersection.h"
#include "Phase6FEM.h"
#include "Phase9FEM.h"
#include "Phase9ContactSolver.h"
#include "Phase9Compliance.h"
#include "Phase6ToolCollision.h"
#include "XPBDTissue.h"
#include "TravelClock.h"
#include "TeacherFrameForceAudit.h"

// A thin tetrahedral FEM training layer. Cuts duplicate both thickness layers
// along material mesh-edge fans; no tetrahedra, mass or elastic rest strain are
// discarded. This is bounded full-thickness cutting, not arbitrary organ cuts.
struct TissueConfig {
    static constexpr bool retainTravelClock=false;
    static constexpr double Phase6MinimumBilateralNormalN=.03,Phase6MinimumTotalInnerNormalN=.06,Phase6MaximumConstraintResidual=1e-5;
    std::shared_ptr<AnatomyAsset> anatomy;bool phase6Assembly=false,phase6RegulatedGrip=false,phase6ContactDiagnostics=false,phase9ProfileSerialFreeMotion=false;double phase6GapStrokeM=0;
    bool xpbd=false;
    phase11::SolverSettings hybridSettings;
    const char* solverName() const { return hybridSettings.reference?"REFERENCE":hybridSettings.hybrid?"HYBRID":xpbd?"XPBD":"FEM"; }
    json executionRuntime=nullptr;
    std::string name="flat"; double width=.12,length=.08,thickness=.0015,curvature=0,young=25000,poisson=.35,density=1000,rayleighMass=8,rayleighStiffness=.015,friction=.8;int fixedRows=1;
    bool phase9Outputs()const{return anatomy&&anatomy->phase9Outputs();}
    bool serialFreeMotion()const{return phase9ProfileSerialFreeMotion;}
    json phase9ProfileProvenance()const{return {{"mode","Phase9ProfileSerialFreeMotion"},{"diagnostic_only",true},{"acceptance_eligible",false},{"scope","Serial free motion exposes SOFA worker timers; timings and checks are diagnostic, not production performance or acceptance evidence."}};}
    static TissueConfig preset(const std::string& name){TissueConfig c;if(name!="flat"&&name!="curved")throw std::invalid_argument("Unknown specimen");c.name=name;c.curvature=name=="curved"?.012:0;return c;}
    json data()const{json j={{"name",name},{"width_m",width},{"length_m",length},{"thickness_m",thickness},{"curvature_m",curvature},{"young_modulus_pa",young},{"poisson_ratio",poisson},{"density_kg_m3",density},{"rayleigh_mass",rayleighMass},{"rayleigh_stiffness",rayleighStiffness},{"friction",friction},{"fixed_rows",fixedRows},{"mesh_nx",25},{"mesh_ny",17},{"gravity_m_s2",{0,0,0}},{"contact_offset_m",.00045},{"alarm_distance_m",.0015}};if(anatomy){j["asset_fingerprint"]=anatomy->fingerprint;j["model_id"]=anatomy->source.at("model_id");j["model_version"]=anatomy->source.at("version");j["physics_model_version"]="phase5-tetra-wall-bound-bed-pairwise-v2";j["attachment_stiffness_n_m"]=anatomy->attachmentStiffness;j["attachment_damping_n_s_m"]=anatomy->attachmentDamping;j["liver_alarm_policy"]="max(minimum,contact_offset+observed_tissue_speed*substep+guard)";j["liver_alarm_minimum_m"]=.0008;j["liver_alarm_guard_m"]=.00015;j["liver_alarm_policy_version"]=1;if(phase6Assembly)j["assembly_implementation"]="phase6-equivalent-block-rotation-v1";if(phase6RegulatedGrip){const phase6collision::Settings guard;j["tool_motion_guard"]={{"implementation",phase6collision::Implementation},{"clearance_margin_m",guard.clearance_m},{"maximum_intervals",guard.maximum_intervals},{"maximum_depth",guard.maximum_depth},{"minimum_fraction",guard.minimum_fraction},{"static_geometry_asset_fingerprint",anatomy->fingerprint}};j["force_scope"]="soft_tissue_contact_impulse_only; rigid_liver_motion_guard_has_no_reaction_force";j["tool_pivots_m"]={jvec(anatomy->pivots[0]),jvec(anatomy->pivots[1])};j["grasp_controller_implementation"]=phase6GapStrokeM==0?"phase6-bilateral-load-latch-v1":"phase6-finite-gap-latch-diagnostic-v1";j["grasp_post_contact_gap_stroke_m"]=phase6GapStrokeM;j["grasp_post_contact_closure_rate_deg_s"]=40.;j["grasp_gap_reference"]="physical central inner-face gap, excluding collision offset";j["grasp_contact_diagnostics"]=phase6ContactDiagnostics;
            j["grasp_acquisition_minimum_inner_normal_n"]=Phase6MinimumBilateralNormalN;j["grasp_acquisition_minimum_total_inner_normal_n"]=Phase6MinimumTotalInnerNormalN;
            j["constraint_solver_settings"]={{"algorithm","NNCGConstraintSolver"},{"contact_compliance_regularization",0.},{"maximum_iterations",phase9Outputs()?600:300},{"target_tolerance",1e-8},{"scale_tolerance",false},{"all_verified",true},{"sor",1.},{"maximum_accepted_residual",Phase6MaximumConstraintResidual}};
            j["adaptive_step_settings"]={{"substep_counts",{1,2,4,8,16}},{"maximum_node_travel_per_substep_m",thickness},{"coarsening_cooldown_frames",8},{"retry_state","rebuild_contact_graph_from_saved_positions_and_velocities"}};
        }}
        if(phase6Assembly)j["execution_settings"]={{"implementation",phase9Outputs()?"phase9-four-thread-parallel-v1":"phase7-dense-liver-cpu-v1"},{"collision_pipeline_depth",12},{"parallel_collision_detection_and_free_motion",!serialFreeMotion()},{"parallel_ode_solving",false},{"parallel_inverse_product",true},{"loop_requested_threads",phase9Outputs()?4:0},{"linear_solver_requested_threads",4},{"shared_scheduler_policy",phase9Outputs()?"Explicit four-thread shared pool for concurrent collision/free motion and inverse products":"SOFA first initializer selects shared pool; loop default retained"},{"observed_runtime",executionRuntime}};
        if(phase9ProfileSerialFreeMotion){j["diagnostic_provenance"]=phase9ProfileProvenance();if(phase6Assembly)j["execution_settings"]["diagnostic_provenance"]=phase9ProfileProvenance();}
        if(phase9Outputs()&&phase6Assembly){j["assembly_implementation"]="phase9-exact-cache-coalesced-blocks-v2";j["linear_solver_implementation"]="SparseLDLSolver";j["linear_solver_precision"]="double";
            j["recording_serialization"]="phase9-complete-jsonl-cached-rest-geometry-v1";
            j["state_publication"]={{"implementation","phase9-complete-replay-backpressure-v1"},{"live","latest_complete_state"},{"replay","Drain the previous frame before advancing the next recorded step; continue polling commands while waiting."}};
            j["stability_policy"]={{"implementation","phase9-transactional-motion-unload-v3"},{"motion_retry_fractions",{.5,.125,0.}},{"minimum_tet_volume_ratio",.08},{"minimum_triangle_area_ratio",.035},{"unload_opening_rate_deg_s",65.},{"physical_limit_retry_policy","Backtrack prescribed motion before refining a geometric or load-bound violation when numerical checks already pass"},{"scope","Retry from accepted positions and velocities; preserve all quality gates; open loaded jaws only if motion backtracking cannot accept a real step; require open acknowledgement before regrasp."}};
            j["stability_policy"]["implementation"]="phase9-directional-free-motion-v5";
            j["stability_policy"]["directional_load"]={{"shape_reserve_range",{.47,.78}},{"full_reserve_onset_limit_n",{.12,.19}},{"low_reserve_onset_limit_n",{.012,.03}},{"open_unlatched_low_reserve_n",{.008,.025}},{"open_unlatched_full_reserve_n",{.038,.065}},{"maximum_open_pressure_relief_m_per_step",.00030}};
            j["stability_policy"]["compression_response"]={{"onset_signed_volume_ratio",Phase9FEM::compressionOnset},{"bulk_modulus_multiplier",Phase9FEM::compressionBulkMultiplier},{"tangent","positive_semidefinite_gauss_newton"},{"tissue_calibrated",false}};
            j["stability_policy"]["scope"]="Limit each tool's inward virtual work. Try active-tool separation first under severe compression, and validate each trial from committed positions and velocities.";
            j["real_time_pacing"]={{"implementation","phase9-bounded-fixed-step-debt-v1"},{"fixed_dt_s",Dt},{"maximum_schedule_debt_s",.25},{"clock","steady_clock"},{"scope","Retain up to 250ms of schedule debt and execute actual fixed steps to repay it. Commands remain polled before each real solve. Rebase only beyond this bound; never extrapolate native time or fabricate steps."}};}
        if(xpbd){
            j["solver_mode"]=solverName();
            if(hybridSettings.hybrid || hybridSettings.reference)j["hybrid_settings"]={{"material_target","polar_corotated_kelvin_strain_difference"},{"correction_iterations",hybridSettings.correctionIterations},{"linear_iterations",hybridSettings.linearIterations},{"reference_iterations",hybridSettings.referenceIterations},{"minimum_substeps",hybridSettings.minimumSubsteps},{"position_residual_tolerance_m",hybridSettings.positionResidualTolerance},{"reference_residual_tolerance_m",hybridSettings.referenceResidualTolerance},{"contact_tolerance_m",hybridSettings.contactTolerance},{"reference_iteration","coupled_sparse_newton_independent_svd_material_local_coulomb_derivative"},{"reference_contact_tolerance_m",2e-10}};
            j["physics_model_version"]=hybridSettings.reference?"phase11-independent-reference-v1":hybridSettings.hybrid?"phase11-teacher-load-conditioned-hybrid-v1":"phase10-xpbd-corotated-gallbladder-v1";
            if(hybridSettings.hybrid)j["hybrid_settings"]["traction_history_scope"]="committed_main_step_and_separate_provisional_substeps";
            if(hybridSettings.hybrid){
                j["hybrid_settings"]["load_rule"]="previous_accepted_frame_valid_positive_inner_normal_on_each_of_four_jaw_leaflets";
                j["hybrid_settings"]["predictor_passes_base"]=phase10::MaterialIterations;
                j["hybrid_settings"]["predictor_passes_bilateral"]=2;
                j["physics_model_version"]="phase11-teacher-capturetravel-candidate-1";
                j["hybrid_settings"]["retain_contact_travel_clock"]=retainTravelClock;
                j["hybrid_settings"]["squeeze_sensitivity"]="Committed single-squeeze motion margin 1.5.";
                j["hybrid_settings"]["open_approach"]="Gentle open contact uses the original two equal intervals. On the first actually closing single-hand frame choose the shorter time fraction from loaded-face travel over the physical capture band, then retain that ratio for the continuous accepted squeeze.";
                j["hybrid_settings"]["clamp_transition"]="resolve active closing jaws with two intervals and a coupled position and contact impulse update; steady traction and free motion keep their measured path";
                j["hybrid_settings"]["nominal_mobility_preparation"]="nominal-step exact node mobility columns are computed at solver preparation; share normal and tangential residual evaluations at identical geometry";
                j["hybrid_settings"]["bilateral_provisional_contact"]="for sustained bilateral loading with unchanged gap, perform inexact contact projection only on provisional FEM line searches; full final accepted contact solve, original merit and gates";
                j["hybrid_settings"]["bilateral_material_budget"]="for previous true bilateral loading and an unchanged gap, allow one accepted material correction after two traction-warm XPBD predictor passes; same full contact finalization and quality gates";
                j["hybrid_settings"]["bilateral_trial_order"]="for steady bilateral contact with maximum predicted nodal FEM correction over one quarter of the contact activation distance, consider the half rest-metric increment first; otherwise start with the full correction; strictly test all candidate increments with the existing coupled merit and unchanged final solve.";
                j["hybrid_settings"]["contact_indexing"]="stable compact support per contact set and positive-barycentric shared-node lookup in original ordinal order";
                j["hybrid_settings"]["release_resolution"]="four intervals for accepted release, including lightly contacting recoil; two predictor passes and up to two coupled rest-metric corrections when a tool has candidate rows; steady loaded single and bilateral paths retained";
                j["hybrid_settings"]["open_contact_continuation"]="start from the next dyadic subdivision that resolves estimated relative travel to a half wall thickness; retry the requested motion up to 16 subdivisions with unchanged acceptance tests";
                j["hybrid_settings"]["fully_open_contact_search"]={{"eligible","both tools command open at maximum opening, gap stationary, jaw contacts, single path"},
                    {"trial_contact_target","0.12 times current material residual, clamped from the strict contact target to 8 micrometres"},
                    {"trial_sweep_budget",phase10::ClosingContactIterations},{"final_sweep_budget",phase10::ContactIterations},{"merit","original coupled residual"}};
                j["hybrid_settings"]["traction_predictor"]="transport_contact_forces_and_minimize_model_displacement_with_per_rigid_body_fractions_in_unit_box";
                j["hybrid_settings"]["single_or_no_bilateral_load"]={{"maximum_outer_corrections",std::min(3,hybridSettings.correctionIterations)},{"contact_target_m",hybridSettings.singleContactTolerance},{"position_target_m",hybridSettings.singlePositionTolerance},{"inner_forcing","strict_all_trials_with_final_recheck"}};
                j["hybrid_settings"]["both_tools_bilaterally_loaded"]={{"maximum_outer_corrections_during_gap_change",std::min(2,hybridSettings.correctionIterations)},{"maximum_outer_corrections_steady",1},{"contact_target_m",hybridSettings.contactTolerance},{"position_target_m",hybridSettings.positionResidualTolerance},{"inner_forcing","contact_target_to_8um_capped_at_0.12_times_material_residual_strict_finish"}};
                j["hybrid_settings"]["geometry_broadphase"]="exact_six_plane_nodal_outcodes";
                j["hybrid_settings"]["material_kernel_request"]=hybridSettings.packedMaterial?"auto":"scalar";
                j["hybrid_settings"]["material_kernel"]=(hybridSettings.packedMaterial&&phase10::ElasticBlock::packedMaterialAvailable())?"avx_four_tets_binary64":"scalar";
                j["hybrid_settings"]["polar_policy"]="per_element_8_iterations_change_squared_1e-17_scalar_svd_on_invalid_determinant";
                j["hybrid_settings"]["contact_support_evaluation"]="on_demand_with_exact_frozen_metric_reuse";
                j["hybrid_settings"]["contact_transfer"]="exact_selected_inverse_columns_per_substep_size_full_material_backsolve";
                j["hybrid_settings"]["material_cache"]="reuse_identical_position_rotation_and_unchanged_finished_impulse_balance";
            }
            j["assembly_implementation"]="block_elimination_of_compliant_position_constraints";
            j["linear_solver_implementation"]="prefactored_rest_tangent_material_metric";
            j["constraint_solver_settings"]={{"algorithm","projected_position_multipliers"},{"maximum_accepted_normal_complementarity_error_m",1e-5}};
            j["xpbd_settings"]={{"implementation","phase10-corotated-compliant-block-v1"},{"substeps",phase10::DefaultSubsteps},{"iterations",phase10::MaterialIterations},{"maximum_contact_sweeps",phase10::ContactIterations},{"position_precision","double"},{"multiplier_force_scale","lambda/h^2"},{"friction_cone","Coulomb"},{"bed_attachment","weighted_compliant_distance"},{"jaw_contact_offset_m",.00045},{"jaw_activation_distance_m",.0008},{"stopping_normal_residual_m",1e-6}};
            j["xpbd_settings"]["stopping_normal_residual_m"]=phase10::FinalContactTarget;
            j["xpbd_settings"]["intermediate_contact_sweeps"]=phase10::IntermediateContactIterations;
            j["xpbd_settings"]["moving_gap_intermediate_contact_sweeps"]=phase10::ClosingContactIterations;
            j["xpbd_settings"]["intermediate_contact_resolution_m"]=phase10::IntermediateContactTarget;
            j["execution_settings"]={{"implementation","native_xpbd_cpu_double"},{"shared_state_storage","SOFA MechanicalObject"}};
            #ifdef PHASE10_XPBD_CODE_DIGEST
            j["xpbd_settings"]["physics_source_sha256"]=PHASE10_XPBD_CODE_DIGEST;
            #endif
            j["xpbd_settings"]["normal_contact"]="joint_jaw_and_liver_unilateral";
            j["xpbd_settings"]["contact_linearization"]="substep_support_planes_with_finite_feature_guard";
            j["xpbd_settings"]["mobility"]="full_spatial_inverse_of_mass_and_material_metric";
            j["xpbd_settings"]["material_rotation"]="polar_corotation_with_directional_curvature_control";
            j["xpbd_settings"]["normal_contact_compliance_m_n"]=0.;
            j["xpbd_settings"]["tangent_contact_compliance_m_n"]=0.;
            j["adaptive_step_settings"]["retry_state"]="restore_committed_positions_and_velocities_clear_substep_multipliers";
            j["stability_policy"]["compression_response"]["tangent"]="rest_tangent_preconditioned_nonlinear_correction";
            if(hybridSettings.hybrid){
                j["hybrid_settings"]["correction_method"]="unit_rest_preconditioned_full_balance_with_coupled_merit_backtracking";
                j["hybrid_settings"]["initial_step_fraction"]=1.;
                j["hybrid_settings"]["backtracking_factor"]=.5;
                j["hybrid_settings"]["maximum_line_search_trials"]=8;
                j["xpbd_settings"]["iterations"]=phase10::MaterialIterations;
                j["xpbd_settings"]["iteration_scope"]="base_material_predictor_passes_with_bilateral_override_in_hybrid_settings";
                j["xpbd_settings"]["mobility"]="full_spatial_metric_restricted_to_contact_support_exact_sparse_lift";
            }
        }
        return j;}
    static TissueConfig fromAnatomy(const std::filesystem::path& path){TissueConfig c;c.name="gallbladder";c.anatomy=AnatomyAsset::load(path);c.thickness=c.anatomy->thickness;c.width=.032;c.length=.06;return c;}
    static TissueConfig parse(const json& j){
        if(!j.is_object()||!j.contains("name")||!j["name"].is_string())throw std::invalid_argument("Config requires specimen name");TissueConfig c=preset(j["name"].get<std::string>());
        auto defaults=c.data();for(auto&[key,value]:j.items())if(!defaults.contains(key))throw std::invalid_argument("Unknown config field: "+key);
        for(auto key:{"gravity_m_s2","contact_offset_m","alarm_distance_m"})if(j.contains(key)&&j[key]!=defaults[key])throw std::invalid_argument(std::string("Unsupported constant config field: ")+key);

        auto number=[&](const char* key,double& value,double lo,double hi){if(j.contains(key)){if(!j[key].is_number())throw std::invalid_argument(std::string("Config numeric field ")+key);value=j[key].get<double>();}if(!std::isfinite(value)||value<lo||value>hi)throw std::invalid_argument(std::string("Config out of range ")+key);};
        number("width_m",c.width,.08,.14);number("length_m",c.length,.06,.10);number("thickness_m",c.thickness,.001,.003);number("curvature_m",c.curvature,0,.015);number("young_modulus_pa",c.young,10000,60000);number("poisson_ratio",c.poisson,.2,.45);number("density_kg_m3",c.density,800,1200);number("rayleigh_mass",c.rayleighMass,1,20);number("rayleigh_stiffness",c.rayleighStiffness,.001,.05);number("friction",c.friction,.1,1.2);
        if(j.contains("fixed_rows")){if(!j["fixed_rows"].is_number_integer())throw std::invalid_argument("fixed_rows integer required");c.fixedRows=j["fixed_rows"].get<int>();}if(c.fixedRows<1||c.fixedRows>3)throw std::invalid_argument("fixed_rows must be 1..3");
        for(auto key:{"mesh_nx","mesh_ny"})if(j.contains(key)&&j[key]!=(std::string(key)=="mesh_nx"?25:17))throw std::invalid_argument("Mesh resolution fixed to 25x17 for this validated prototype");
        if(c.name=="flat"&&c.curvature!=0)throw std::invalid_argument("Flat specimen requires zero curvature");return c;
    }
};
class Membrane {
public:
    using Face=std::array<int,3>; using Edge=std::array<int,2>;
    struct DSU {std::vector<int> p;explicit DSU(int n):p(n){std::iota(p.begin(),p.end(),0);}int get(int x){return p[x]==x?x:p[x]=get(p[x]);}void join(int a,int b){p[get(a)]=get(b);}};
    struct Tool {
        V tip,commanded,pivot;double roll=90,commandedRoll=90,closed=0,angle=40,holdAngle=40,force=0,slip=0,penetration=0;
        // Phase9 telemetry only: these are signed world-space J^T lambda / h
        // reactions on the prescribed jaws, never a handle-actuation force.
        V contactResultantOnTool{0,0,0};std::array<V,2> jawContactResultantsOnTool{V(0,0,0),V(0,0,0)};
        std::array<std::array<V,12>,2> jawVertexForces{};
        double contactForceSampleDuration=0;bool contactForceSampleValid=false;
        double innerNormalForce[2]{},closureRate=0,actualAngleRate=0;
        V innerPressureCenter[2]{V(0,0,0),V(0,0,0)};
        double innerConstraintNormalForce[2]{},innerConstraintTangentForce[2]{},innerFrictionMax[2]{};
        int innerPositiveNormalContacts[2]{},innerSaturatedContacts[2]{};
        double establishedAngle=40;
        using InnerConstraint=phase10contact::Diagnostic;
        std::vector<InnerConstraint> innerDiagnostics[2];
        bool grasping=false,latched=false,needsOpen=false,strokeUsed=false,overloadRelease=false;int contactCount=0,inner[2]{},lost=0;
        MO* dofs[2]{};std::array<JawPose,2> poses;std::array<std::vector<Listener*>,2> listeners;
        int anchorFace=-1;V anchorWeights,anchorLocal;std::vector<V> contactPoints;std::set<Edge> strokeEdges;std::string gripState="open";
        phase6collision::Result motionGuard;
    };
    // Feedback closure load for an already established bilateral friction grip.
    // This is an engineering controller setting, not a calibrated tissue force.
    static constexpr int Nx=25,Ny=17;static constexpr double Thickness=.0015,TotalMass=.0144,H=Dt,GripClosureLoadN=.03;
    static constexpr double GripAngularRateDegS=40.;
    static double centralJawGap(double angle){const double theta=angle*Pi/180;return 2*(JawT*.5+.00010)+JawL*std::sin(theta)-JawT*std::cos(theta);}
    static double finiteGapTarget(double angle,double stroke){if(stroke<=0)return angle;const double radius=std::hypot(JawL,JawT),phase=std::atan2(JawT,JawL),gap=std::max(centralJawGap(0),centralJawGap(angle)-stroke);return std::clamp((phase+std::asin(std::clamp((gap-2*(JawT*.5+.00010))/radius,-1.,1.)))*180/Pi,0.,angle);}
    TissueConfig config;std::vector<V> normals;
    std::unique_ptr<phase10::TissueSolver> xpbdSolver;
    std::unique_ptr<phase6collision::Collider> liverMotionGuard;
    static phase6collision::Pose collisionPose(const Tool& t){return {{t.tip[0],t.tip[1],t.tip[2]},{t.pivot[0],t.pivot[1],t.pivot[2]},t.roll,t.angle};}
    std::vector<int> bedNodes;MO* bedDofs=nullptr;Phase5Intersection* anatomyIntersection=nullptr;Phase6FEM* fastElasticity=nullptr;
    sofa::simulation::NodeSPtr root;MO* dofs=nullptr;ConstraintSolver* solver=nullptr;
    std::vector<V> original,rest;std::vector<Face> sourceFaces,triangles;std::vector<std::array<int,4>> tets;std::vector<int> origins,fixed;int layerNodes=0;
    std::map<Edge,std::vector<int>> edgeFaces;std::set<Edge> cuts;std::vector<double> masses;
    std::array<Tool,2> tools;int activeTool=0,resetId=0,revision=0,cutCount=0,components=1,safetyStops=0;
    // Offline boundary-condition diagnostic only. Tissue/contact state remains
    // fully solved; the ordinary controller and server never set this flag.
    bool prescribedJawsDiagnostic=false;
    std::array<double,2> prescribedJawAngles{40.,40.};
    bool committedDualLoad=false,inputDualLoad=false;
    bool releaseRecoilArmed=false;
    std::array<double,2> acceptedSqueezeKnot{};
    std::array<bool,2> acceptedClosedCommand{};
    struct CaptureFirstFrame {
        int tool=-1;
        double firstFraction=0.,continuationFraction=0.;
        int face=-1;
        phase11travel::Estimate travel;
    } captureFirstFrame;
    phase11audit::TeacherFrameForce frameForceAudit;
    bool healthy=true,paused=false,phase6Input=false;uint64_t frame=0,lastCommandSequence=0,appliedCommandSequence=0;double time=0,stepMs=0,maxDisp=0,cutLength=0,lastRebuildMs=0,minArea=1,minVolume=1,integrationStep=Dt,maxAcceptedSubstepTravel=0,maxAcceptedConstraintResidual=0;bool lastStepAccepted=true;int adaptiveRetries=0,lastSubsteps=1,preferredSubsteps=1,substepRecoveryFrames=0;
    json rejectedStepQuality=nullptr,executionDiagnostics=nullptr;
    // Diagnostic checkpoint runs opt in. Live and reference runs allocate no trace.
    bool profileSubstepAttempts=false;
    bool allowOpenContactContinuation=true;
    json profiledSubsteps;
    json stabilityRecovery=nullptr;int motionLimitedSteps=0,overloadReleaseEvents=0;
    std::string message="Grasper holds tissue; select scissors and close over membrane to cut";
    static Edge edge(int a,int b){return {std::min(a,b),std::max(a,b)};}
    explicit Membrane(const TissueConfig& cfg=TissueConfig{}):config(cfg){makeMesh();reset(0);}~Membrane(){if(root)sofa::simulation::node::unload(root);}
    void makeMesh(){
        original.clear();normals.clear();sourceFaces.clear();edgeFaces.clear();
        liverMotionGuard.reset();
        if(config.anatomy&&config.phase6RegulatedGrip){
            std::vector<phase6collision::Vec> vertices;for(const auto&v:config.anatomy->liverVertices)vertices.push_back({v[0],v[1],v[2]});
            liverMotionGuard=std::make_unique<phase6collision::Collider>(vertices,config.anatomy->liverFaces);
        }
        if(config.anatomy){original=config.anatomy->vertices;normals=config.anatomy->normals;sourceFaces=config.anatomy->faces;for(int f=0;f<int(sourceFaces.size());f++)for(int k=0;k<3;k++)edgeFaces[edge(sourceFaces[f][k],sourceFaces[f][(k+1)%3])].push_back(f);return;}
        for(int y=0;y<Ny;y++)for(int x=0;x<Nx;x++){double phase=Pi*y/(Ny-1),slope=config.curvature*Pi/config.length*std::cos(phase);original.emplace_back(-config.width*.5+x*config.width/(Nx-1),-config.length*.5+y*config.length/(Ny-1),.006+config.curvature*std::sin(phase));normals.push_back(unit(V(0,-slope,1)));}
        for(int y=0;y<Ny-1;y++)for(int x=0;x<Nx-1;x++){int a=x+Nx*y,b=a+1,c=a+Nx,d=c+1;sourceFaces.push_back({a,b,d});sourceFaces.push_back({a,d,c});}
        for(int f=0;f<int(sourceFaces.size());f++)for(int k=0;k<3;k++)edgeFaces[edge(sourceFaces[f][k],sourceFaces[f][(k+1)%3])].push_back(f);
    }
    bool fixedMaterial(int org)const{return config.anatomy?config.anatomy->fixedIds.count(org)!=0:org/Nx>=Ny-config.fixedRows;}
    V limitTip(int k,V v)const{
        v=V(std::clamp(v[0],-.085,.085),std::clamp(v[1],-.065,.06),std::clamp(v[2],-.002,.08));
        V ref=unit(V(0,0,.006)-tools[k].pivot),dir=v-tools[k].pivot;double radius=std::clamp(length(dir),.12,.30);dir=unit(dir);
        double angle=std::acos(std::clamp(dot3(dir,ref),-1.0,1.0));if(angle>32*Pi/180)dir=ref*std::cos(32*Pi/180)+unit(dir-ref*dot3(dir,ref))*std::sin(32*Pi/180);
        return tools[k].pivot+dir*radius;
    }
    static std::vector<V> jawPoints(const V& tip,const V& pivot,double roll,double angle,int j,JawPose& p){
        V axis=unit(pivot-tip),base=unit(cross3(axis,V(0,0,1)));V side=base*std::cos(roll*Pi/180)+cross3(axis,base)*std::sin(roll*Pi/180),width=unit(cross3(axis,side));
        double sign=j?1.0:-1.0;V forward=-axis*std::cos(angle*Pi/180)+side*(sign*std::sin(angle*Pi/180));
        p.center=tip+axis*JawL+side*(sign*(JawT*.5+.00010))+forward*(JawL*.5);p.axis=unit(forward);p.side=width;p.normal=unit(cross3(forward,width));
        int segments=2;std::vector<V> v;for(int ring=0;ring<=segments;ring++)for(auto c:std::vector<std::array<int,2>>{{-1,-1},{1,-1},{1,1},{-1,1}})v.push_back(p.center+p.axis*((double(ring)/segments-.5)*JawL)+p.side*(c[0]*JawW*.5)+p.normal*(c[1]*JawT*.5));return v;
    }
    std::vector<V> jawVertices(int k,int j){
        auto& t=tools[k];
        return jawPoints(t.tip,t.pivot,t.roll,t.angle,j,t.poses[j]);
    }
    // Engineering tool admission. Divide opposing virtual work by swept
    // distance to get a directional load in N. Translating out of a contact
    // remains admissible even while rotation or jaw closure is resisted.
    // These are controller limits, not calibrated tissue failure loads.
    static double admittedFraction(const Tool& old,const V& tip,double roll,double angle,double onsetN,double limitN){
        // Force alone misses thin, locally crushed elements under a light
        // load. As available volume/area diminishes, reduce only motion doing
        // positive work against this tool's own measured tissue reaction.
        if(old.force<=onsetN) return 1;
        double work=0,sweep=0;
        JawPose unused;
        for(int j=0;j<2;++j){
            const auto before=jawPoints(old.tip,old.pivot,old.roll,old.angle,j,unused);
            const auto after=jawPoints(tip,old.pivot,roll,angle,j,unused);
            for(size_t i=0;i<before.size();++i){
                const V movement=after[i]-before[i];
                work-=dot3(old.jawVertexForces[j][i],movement);
                sweep=std::max(sweep,length(movement));
            }
        }
        if(sweep<1e-12) return 1;
        return std::clamp((limitN-work/sweep)/(limitN-onsetN),0.,1.);
    }
    // Reconstruct vertex fans from immutable face IDs. A cut separates exactly
    // the two fans beside each cut edge, leaving crack-tip connectivity intact.
    void rebuildTopology(std::vector<V>& x,std::vector<V>& v){
        auto oldTriangles=triangles;auto oldX=x,oldV=v;int oldLayerNodes=layerNodes;DSU fans(int(sourceFaces.size()*3));
        auto corner=[&](int f,int vertex){for(int k=0;k<3;k++)if(sourceFaces[f][k]==vertex)return 3*f+k;throw std::runtime_error("Invalid mesh fan");};
        for(auto&[e,fs]:edgeFaces)if(fs.size()==2&&!cuts.count(e))for(int vertex:e)fans.join(corner(fs[0],vertex),corner(fs[1],vertex));
        std::map<int,int> nodeMap;rest.clear();origins.clear();triangles.clear();fixed.clear();x.clear();v.clear();
        for(int f=0;f<int(sourceFaces.size());f++){Face out;for(int k=0;k<3;k++){
            int fan=fans.get(3*f+k),org=sourceFaces[f][k];auto[it,inserted]=nodeMap.emplace(fan,int(rest.size()));out[k]=it->second;
            if(inserted){rest.push_back(original[org]+normals[org]*(config.thickness*.5));origins.push_back(org);if(fixedMaterial(org))fixed.push_back(out[k]);
                if(oldTriangles.empty()){x.push_back(rest.back());v.emplace_back(0,0,0);}else{x.push_back(oldX[oldTriangles[f][k]]);v.push_back(oldV[oldTriangles[f][k]]);}}
        }triangles.push_back(out);}
        layerNodes=int(rest.size());std::vector<int> bottomOld(layerNodes,-1);if(!oldTriangles.empty())for(int f=0;f<int(sourceFaces.size());f++)for(int k=0;k<3;k++)bottomOld[triangles[f][k]]=oldTriangles[f][k]+oldLayerNodes;
        for(int i=0;i<layerNodes;i++){rest.push_back(rest[i]-normals[origins[i]]*config.thickness);origins.push_back(origins[i]);if(fixedMaterial(origins[i]))fixed.push_back(i+layerNodes);if(oldTriangles.empty()){x.push_back(rest.back());v.emplace_back(0,0,0);}else{x.push_back(oldX[bottomOld[i]]);v.push_back(oldV[bottomOld[i]]);}}
        // Consistent prism tessellation: sort each face by immutable material
        // vertex ID so neighboring prisms choose the same side-face diagonal.
        tets.clear();std::map<Edge,int> boundary;int surfaceCount=int(triangles.size());
        for(int f=0;f<surfaceCount;f++){auto top=triangles[f],sorted=top;std::sort(sorted.begin(),sorted.end(),[&](int a,int b){return origins[a]<origins[b];});int A=sorted[0],B=sorted[1],C=sorted[2],a=A+layerNodes,b=B+layerNodes,c=C+layerNodes;tets.push_back({a,b,c,C});tets.push_back({a,b,B,C});tets.push_back({a,A,B,C});triangles.push_back({top[2]+layerNodes,top[1]+layerNodes,top[0]+layerNodes});for(int k=0;k<3;k++)boundary[edge(top[k],top[(k+1)%3])]++;}
        std::map<Face,std::pair<int,Face>> volumeFaces;for(auto&tet:tets){if(dot3(rest[tet[1]]-rest[tet[0]],cross3(rest[tet[2]]-rest[tet[0]],rest[tet[3]]-rest[tet[0]]))<0)std::swap(tet[0],tet[1]);for(Face f:{Face{tet[0],tet[2],tet[1]},Face{tet[0],tet[1],tet[3]},Face{tet[0],tet[3],tet[2]},Face{tet[1],tet[2],tet[3]}}){auto key=f;std::sort(key.begin(),key.end());auto&entry=volumeFaces[key];entry.first++;entry.second=f;}}
        for(auto&[key,value]:volumeFaces)if(value.first==1){bool bottom=true,top=true;for(int i:key){bottom&=i>=layerNodes;top&=i<layerNodes;}if(!bottom&&!top)triangles.push_back(value.second);}
        masses.assign(rest.size(),0);for(auto&tet:tets){double volume=std::abs(dot3(rest[tet[1]]-rest[tet[0]],cross3(rest[tet[2]]-rest[tet[0]],rest[tet[3]]-rest[tet[0]])))/6;for(int i:tet)masses[i]+=volume*config.density/4;}
        DSU connected(int(rest.size()));for(auto&tet:tets)for(int k=1;k<4;k++)connected.join(tet[0],tet[k]);std::set<int> roots;for(int i=0;i<int(rest.size());i++)roots.insert(connected.get(i));components=int(roots.size());
    }
    void synchronizeMappedState(){
        // FreeMotionAnimationLoop detects contacts before propagating corrected
        // positions at the end of a step. Manual restores must therefore update
        // mapped collision x/v and free x/v before the next collision traversal.
        sofa::simulation::common::MechanicalOperations mapping(sofa::core::ExecParams::defaultInstance(),root.get());
        mapping.propagateXAndV(sofa::core::vec_id::write_access::position,sofa::core::vec_id::write_access::velocity);
        // SOFA allocates mapped free vectors lazily. A propagation visitor does
        // not allocate absent storage at graph creation. Initialize this mapped
        // surface's storage from its already synchronized current state first.
        auto* body=root->getChild("membrane");auto* surface=body?body->getChild("surface"):nullptr;
        auto* collision=surface?dynamic_cast<MO*>(surface->getMechanicalState()):nullptr;
        if(!collision)throw std::runtime_error("Mapped collision state unavailable");
        collision->xfree.setValue(collision->x.getValue());collision->vfree.setValue(collision->v.getValue());
        mapping.propagateXAndV(sofa::core::vec_id::write_access::freePosition,sofa::core::vec_id::write_access::freeVelocity);
    }
    void create(const std::vector<V>& x,const std::vector<V>& v){
        if(config.phase9ProfileSerialFreeMotion&&!config.phase9Outputs())throw std::invalid_argument("Serial free-motion profiling requires the Phase9 physics output tag");
        auto sim=std::make_shared<sofa::simulation::graph::DAGSimulation>();sofa::simulation::Simulation::theSimulation=sim;root=sim->createNewGraph("EndoForgePhase3");root->setDt(H);root->setGravity(V(0,0,0));
        // The dense-liver execution path retains every collision primitive and
        // solver tolerance. Free motion and detection join before contact response.
        auto animationLoop=config.phase6Assembly?(config.phase9Outputs()?add(root.get(),"FreeMotionAnimationLoop",{{"parallelCollisionDetectionAndFreeMotion",config.serialFreeMotion()?"false":"true"},{"nbThreads","4"}}):add(root.get(),"FreeMotionAnimationLoop",{{"parallelCollisionDetectionAndFreeMotion",config.serialFreeMotion()?"false":"true"}})):add(root.get(),"FreeMotionAnimationLoop");
        if(config.phase9Outputs()){
            auto contact=sofa::core::objectmodel::New<sofa::component::constraint::lagrangian::solver::Phase9ContactSolver>();
            contact->setName("contactSolver");
            field(contact,"computeConstraintForces","true");
            root->addObject(contact); solver=contact.get();
        } else {
            solver=dynamic_cast<ConstraintSolver*>(add(root.get(),config.phase6RegulatedGrip?"NNCGConstraintSolver":"BlockGaussSeidelConstraintSolver",{{"name","contactSolver"},{"maxIterations","80"},{"tolerance","0.000001"},{"computeConstraintForces","true"}}).get());
        }
        // Loaded Phase9 contacts can just miss the residual bound at 300
        // iterations. A larger convergence budget avoids rebuilding the whole
        // graph for those marginal misses; tolerances and all quality gates
        // remain unchanged. The budget is part of strict recording config.
        if(config.phase6RegulatedGrip){field(solver,"maxIterations",config.phase9Outputs()?"600":"300");field(solver,"tolerance","0.00000001");field(solver,"scaleTolerance","false");field(solver,"allVerified","true");field(solver,"sor","1");}
        auto collisionPipeline=add(root.get(),"CollisionPipeline",{{"depth",config.phase6Assembly?"12":"8"}});add(root.get(),"BruteForceBroadPhase");add(root.get(),"BVHNarrowPhase");
        // Use SOFA's local feature-validity cones. External LMD filters are not
        // installed in this graph; setting useLMDFilters=true would bypass these
        // tests and admit artificial/back-facing edge contacts during oblique entry.
        anatomyIntersection=nullptr;
        if(config.anatomy){auto proximity=sofa::core::objectmodel::New<Phase5Intersection>();proximity->setName("anatomyPairwiseProximity");root->addObject(proximity);anatomyIntersection=proximity.get();}
        else add(root.get(),"LocalMinDistance",{{"alarmDistance","0.0015"},{"contactDistance","0.00045"},{"angleCone","0"},{"useLMDFilters","false"}});
        add(root.get(),"CollisionResponse",{{"response","FrictionContactConstraint"},{"responseParams","mu="+std::to_string(config.friction)}});
        auto body=root->createChild("membrane");add(body.get(),"EulerImplicitSolver",{{"name","integrator"},{"rayleighStiffness",std::to_string(config.rayleighStiffness)},{"rayleighMass",std::to_string(config.rayleighMass)}});Obj linearSolver;
        if(config.phase9Outputs()){
            auto ldl=sofa::core::objectmodel::New<Phase9Compliance>();
            ldl->setName("linearSolver");body->addObject(ldl);linearSolver=ldl;
        }else linearSolver=add(body.get(),"SparseLDLSolver",{{"name","linearSolver"},{"template","CompressedRowSparseMatrixMat3x3d"}});
        // SOFA computes independent rows/triplets of J*M^-1*J^T in parallel.
        // Each dot product retains its original summation order, and barriers
        // separate the lower/diagonal/upper phases. Physical solver settings
        // and the Phase1--5 graph remain unchanged.
        if(config.phase6Assembly){field(linearSolver,"nbThreads","4");field(linearSolver,"parallelInverseProduct","true");}
        std::ostringstream tri,tet;for(auto&f:triangles)for(int i:f)tri<<i<<' ';for(auto&f:tets)for(int i:f)tet<<i<<' ';
        add(body.get(),"TetrahedronSetTopologyContainer",{{"name","topology"},{"position",vecText(rest)},{"tetrahedra",tet.str()}});
        dofs=dynamic_cast<MO*>(add(body.get(),"MechanicalObject",{{"name","dofs"},{"template","Vec3d"},{"position",vecText(rest)},{"rest_position",vecText(rest)}}).get());
        add(body.get(),"DiagonalMass",{{"vertexMass",indices(masses)}});
        fastElasticity=nullptr;
        if(config.phase6Assembly){sofa::core::sptr<Phase6FEM> elastic=config.phase9Outputs()?sofa::core::sptr<Phase6FEM>(sofa::core::objectmodel::New<Phase9FEM>()):sofa::core::objectmodel::New<Phase6FEM>();elastic->setName("elasticity");field(elastic,"method","large");field(elastic,"youngModulus",std::to_string(config.young));field(elastic,"poissonRatio",std::to_string(config.poisson));body->addObject(elastic);fastElasticity=elastic.get();}
        else add(body.get(),"TetrahedronFEMForceField",{{"name","elasticity"},{"method","large"},{"youngModulus",std::to_string(config.young)},{"poissonRatio",std::to_string(config.poisson)}});
        add(body.get(),"FixedProjectiveConstraint",{{"indices",indices(fixed)}});add(body.get(),"LinearSolverConstraintCorrection",{{"linearSolver","@linearSolver"},{"ODESolver","@integrator"},{"regularizationTerm",config.phase6RegulatedGrip?"0":"0.01"}});
        bedNodes.clear();bedDofs=nullptr;
        if(config.anatomy){
            auto anchors=body->createChild("liverBedAnchors");
            bedDofs=dynamic_cast<MO*>(add(anchors.get(),"MechanicalObject",{{"name","dofs"},{"position",vecText(config.anatomy->anchors)}}).get());
            add(anchors.get(),"UniformMass",{{"totalMass","0.00001"}});add(anchors.get(),"FixedProjectiveConstraint",{{"fixAll","true"}});
            std::ostringstream springs;
            for(size_t a=0;a<config.anatomy->attachmentIds.size();a++){
                int material=config.anatomy->attachmentIds[a],node=-1;for(int i=0;i<layerNodes;i++)if(origins[i]==material){node=i;break;}
                if(node<0)throw std::runtime_error("Missing liver bed material node");bedNodes.push_back(node);
                const double weight=config.anatomy->attachmentWeights.at(a);
                if(config.anatomy->source.contains("attachment_vertex_weights"))springs<<std::setprecision(17);
                springs<<node<<' '<<a<<' '<<config.anatomy->attachmentStiffness*weight<<' '<<config.anatomy->attachmentDamping*weight<<' '<<std::setprecision(15)<<length(rest[node]-config.anatomy->anchors[a])<<' ';
            }
            add(body.get(),"StiffSpringForceField",{{"name","liverBedAttachment"},{"object1","@dofs"},{"object2","@liverBedAnchors/dofs"},{"spring",springs.str()}});
        }
        auto surface=body->createChild("surface");add(surface.get(),"MeshTopology",{{"name","topology"},{"position",vecText(rest)},{"triangles",tri.str()}});add(surface.get(),"MechanicalObject",{{"name","dofs"},{"position",vecText(rest)}});
        // Closed thin tissue and box jaws need all mesh feature pairs: point-face
        // alone misses an edge crossing a face between the 5 mm tissue nodes.
        // Line-Line constraints supply those contacts before a curved withdrawal
        // can change sides. These remain native Coulomb-friction SOFA constraints;
        // no node projection, requested-path rerouting, or grasp springs are used.
        for(auto name:{"TriangleCollisionModel","LineCollisionModel","PointCollisionModel"})add(surface.get(),name,{{"group","1"},{"contactFriction",std::to_string(config.friction)},{"selfCollision","false"}});add(surface.get(),"IdentityMapping",{{"input","@../dofs"},{"output","@dofs"}});
        for(int k=0;k<2;k++)for(int j=0;j<2;j++){
            int segments=2,end=segments*4;std::ostringstream box;box<<"0 2 1 0 3 2 "<<end<<' '<<end+1<<' '<<end+2<<' '<<end<<' '<<end+2<<' '<<end+3<<' ';for(int r=0;r<segments;r++)for(int side=0;side<4;side++){int a=r*4+side,b=r*4+(side+1)%4,c=b+4,d=a+4;box<<a<<' '<<b<<' '<<c<<' '<<a<<' '<<c<<' '<<d<<' ';}
            tools[k].listeners[j].clear();auto node=root->createChild("tool"+std::to_string(k)+"jaw"+std::to_string(j));auto verts=jawVertices(k,j);
            add(node.get(),"MeshTopology",{{"name","topology"},{"position",vecText(verts)},{"triangles",box.str()}});tools[k].dofs[j]=dynamic_cast<MO*>(add(node.get(),"MechanicalObject",{{"name","dofs"},{"position",vecText(verts)}}).get());
            int n=0;for(auto name:{"TriangleCollisionModel","LineCollisionModel","PointCollisionModel"}){auto model=add(node.get(),name,{{"name","collision"+std::to_string(n++)},{"group","2"},{"simulated","false"},{"moving","true"},{"contactFriction",std::to_string(config.friction)},{"selfCollision","false"}});
                auto listener=sofa::core::objectmodel::New<Listener>(dynamic_cast<sofa::core::CollisionModel*>(model.get()),nullptr);listener->setName("contacts"+std::to_string(k)+std::to_string(j)+std::to_string(n));root->addObject(listener);tools[k].listeners[j].push_back(listener.get());}
        }
        auto tray=root->createChild(config.anatomy?"liver":"tray");std::string plane="-.1375 -.1075 -.0043 .1375 -.1075 -.0043 .1375 .1075 -.0043 -.1375 .1075 -.0043",planeFaces="0 1 2 0 2 3";
        if(config.anatomy){plane=vecText(config.anatomy->liverVertices);std::ostringstream faces;for(auto&f:config.anatomy->liverFaces)for(int n:f)faces<<n<<' ';planeFaces=faces.str();}
        add(tray.get(),"MeshTopology",{{"name","topology"},{"position",plane},{"triangles",planeFaces}});add(tray.get(),"MechanicalObject",{{"name","dofs"},{"position",plane}});add(tray.get(),"TriangleCollisionModel",{{"group","2"},{"simulated","false"},{"moving","false"},{"contactFriction",std::to_string(config.friction)}});
        if(config.anatomy)for(auto type:{"LineCollisionModel","PointCollisionModel"})add(tray.get(),type,{{"group","2"},{"simulated","false"},{"moving","false"},{"contactFriction",std::to_string(config.friction)}});
        std::cout<<"Phase3 initializing graph nodes="<<rest.size()<<std::endl;sofa::simulation::node::initRoot(root.get());std::cout<<"Phase3 graph ready"<<std::endl;if(!dofs||!solver)throw std::runtime_error("Phase3 component unavailable");
        if(config.phase6Assembly){
            // Observe the already initialized shared scheduler. Do not create,
            // reinitialize, or infer its size from a component's requested count.
            auto value=[](Obj object,const char*name){auto*data=object->findData(name);if(!data)throw std::runtime_error(std::string("Missing execution data: ")+name);return data->getValueString();};
            auto flag=[&](Obj object,const char*name){const auto text=value(object,name);if(text=="1"||text=="true")return true;if(text=="0"||text=="false")return false;throw std::runtime_error(std::string("Invalid execution flag: ")+name);};
            const auto schedulerType=value(animationLoop,"taskSchedulerType");
            const auto*scheduler=sofa::simulation::MainTaskSchedulerRegistry::getTaskScheduler(schedulerType);
            if(!scheduler||scheduler->getThreadCount()<1)throw std::runtime_error("Shared execution scheduler unavailable after graph initialization");
            if(config.phase9Outputs()&&scheduler->getThreadCount()!=4)throw std::runtime_error("Phase9 requires its declared four-thread shared scheduler");
            config.executionRuntime={{"collision_pipeline_depth",std::stoi(value(collisionPipeline,"depth"))},{"parallel_collision_detection_and_free_motion",flag(animationLoop,"parallelCollisionDetectionAndFreeMotion")},{"parallel_ode_solving",flag(animationLoop,"parallelODESolving")},{"parallel_inverse_product",flag(linearSolver,"parallelInverseProduct")},{"shared_scheduler_type",schedulerType},{"shared_scheduler_effective_threads",scheduler->getThreadCount()},{"sampling_point","after_graph_initialization"}};
            // SOFA rewrites a component's nbThreads only when that component
            // initializes the shared pool. Thus first graph 8 and later graph 0
            // can describe the same effective eight-thread configuration. Keep
            // these raw observations visible, outside strict replay config.
            executionDiagnostics={{"schema","endoforge.execution-initialization-diagnostics.v1"},{"loop_nb_threads_data",std::stoi(value(animationLoop,"nbThreads"))},{"linear_solver_nb_threads_data",std::stoi(value(linearSolver,"nbThreads"))},{"shared_scheduler_type",schedulerType},{"shared_scheduler_effective_threads",scheduler->getThreadCount()},{"sampling_point","after_graph_initialization"},{"scope","Raw component Data reflect initialization history; requested policy and effective scheduler remain in strict execution_settings."}};
            if(config.phase9ProfileSerialFreeMotion)executionDiagnostics["diagnostic_provenance"]=config.phase9ProfileProvenance();
            std::cout<<"Execution configuration "<<config.data().at("execution_settings").dump()<<std::endl;
            std::cout<<"Execution diagnostics "<<executionDiagnostics.dump()<<std::endl;
        }else{config.executionRuntime=nullptr;executionDiagnostics=nullptr;}
        auto pos=dofs->x.getValue(),vel=dofs->v.getValue();for(size_t i=0;i<x.size();i++){pos[i]=x[i];vel[i]=v[i];}dofs->x.setValue(pos);dofs->v.setValue(vel);dofs->xfree.setValue(pos);dofs->vfree.setValue(vel);
        synchronizeMappedState();updateJaws(true);

    }
    void initializeXPBD(){
        if(!config.xpbd)return;
        if(!xpbdSolver){
            phase10::ElasticModel model;
            for(auto& p:rest)model.rest.push_back(phase10::eigenVector(p));
            model.masses=masses;model.fixed=fixed;model.tets=tets;model.young=config.young;model.poisson=config.poisson;
            model.massDamping=config.rayleighMass;model.strainDamping=config.rayleighStiffness;
            for(size_t i=0;i<bedNodes.size();++i){double w=config.anatomy->attachmentWeights[i];
                model.bed.push_back({bedNodes[i],phase10::eigenVector(config.anatomy->anchors[i]),w*config.anatomy->attachmentStiffness,w*config.anatomy->attachmentDamping});}
            xpbdSolver=std::make_unique<phase10::TissueSolver>(std::move(model),rest,triangles,config.hybridSettings);
        }
        xpbdSolver->resetMeasurements();xpbdSolver->clearTractionHistory();
        committedDualLoad=inputDualLoad=false;
        executionDiagnostics={{"implementation","phase10-corotated-compliant-block-v1"},{"actual_solver",config.solverName()},{"position_precision","double"}};
    }
    void reset(int id){
        releaseRecoilArmed=false;acceptedSqueezeKnot={};acceptedClosedCommand={};captureFirstFrame={};
        frameForceAudit={};
        committedDualLoad=inputDualLoad=false;
        // Validate the authored starting geometry before destroying a live state.
        // An overlapping/inside home is rejected; reset is never an escape motion.
        if(liverMotionGuard)for(int k=0;k<2;k++){Tool home;home.pivot=config.anatomy->pivots[k];home.tip=config.anatomy->home[k];const auto pose=collisionPose(home);const auto result=liverMotionGuard->admit(pose,pose);if(!result.initial_valid||result.blocked)throw std::runtime_error("Phase6 authored home violates rigid-liver clearance: "+result.reason);}
        if(root){sofa::simulation::node::unload(root);root.reset();}cuts.clear();triangles.clear();tools={};
        for(int k=0;k<2;k++){tools[k].pivot=config.anatomy?config.anatomy->pivots[k]:V(k?-.12:.12,-.14,.15);tools[k].tip=tools[k].commanded=config.anatomy?config.anatomy->home[k]:V(k?.022:-.022,-.047,.006);}
        if(liverMotionGuard)for(auto&t:tools)t.motionGuard=liverMotionGuard->admit(collisionPose(t),collisionPose(t));
        std::vector<V>x,v;rebuildTopology(x,v);create(x,v);initializeXPBD();resetId=id;revision++;cutCount=0;cutLength=0;time=0;maxDisp=0;healthy=true;paused=false;minArea=minVolume=1;maxAcceptedSubstepTravel=maxAcceptedConstraintResidual=0;lastStepAccepted=true;rejectedStepQuality=nullptr;stabilityRecovery=nullptr;motionLimitedSteps=overloadReleaseEvents=0;if(config.phase6RegulatedGrip){lastSubsteps=preferredSubsteps=config.xpbd?phase10::DefaultSubsteps:1;adaptiveRetries=substepRecoveryFrames=0;}message=config.anatomy?"Gallbladder ready - two frictional graspers and elastic liver-bed attachment":"Reset complete - intact membrane";
    }
    static void releaseTool(Tool&t){t.grasping=t.latched=false;t.anchorFace=-1;t.lost=0;t.closureRate=0;t.gripState="released";}
    void invalidatePhase9ContactSamples(){committedDualLoad=false;if(xpbdSolver)xpbdSolver->clearTractionHistory();if(config.phase9Outputs())for(auto&t:tools){t.contactResultantOnTool=V(0,0,0);t.jawContactResultantsOnTool={V(0,0,0),V(0,0,0)};t.contactForceSampleDuration=0;t.contactForceSampleValid=false;}}
    void release(int k,const std::string& reason){releaseTool(tools[k]);message=reason;}
    void stopInput(const std::string& reason){committedDualLoad=false;if(xpbdSolver)xpbdSolver->clearTractionHistory();for(int k=0;k<2;k++){auto&t=tools[k];t.closed=0;t.commanded=t.tip;t.commandedRoll=t.roll;t.strokeEdges.clear();if(!liverMotionGuard)release(k,reason);}if(liverMotionGuard)message="Input stopped - opening requested; actual release awaits admitted jaw motion";}
    bool command(const json&j){
        if(!j.is_object()||j.value("type","")!="command")return false;
        if(!j.contains("reset_id")||!j["reset_id"].is_number_integer()||j["reset_id"].get<double>()<0||j["reset_id"].get<double>()>2147483647||!j.contains("paused")||!j["paused"].is_boolean()||!j.contains("active_tool")||!j["active_tool"].is_number_integer()||!j.contains("tools")||!j["tools"].is_array()||j["tools"].size()!=2)throw std::invalid_argument("Invalid phase3 command");
        int active=j["active_tool"].get<int>();if(active<0||active>1)throw std::invalid_argument("Invalid active tool");
        if(j.contains("seq")&&(!j["seq"].is_number_unsigned()&&!j["seq"].is_number_integer()||j["seq"].get<double>()<0))throw std::invalid_argument("Invalid sequence");
        std::array<V,2> positions;double closures[2],rolls[2];for(int k=0;k<2;k++){auto&t=j["tools"][k];if(!t.is_object()||!t.contains("tip_m")||!t["tip_m"].is_array()||t["tip_m"].size()!=3||!t.contains("closed")||!t["closed"].is_number()||!t.contains("roll_deg")||!t["roll_deg"].is_number())throw std::invalid_argument("Invalid tool");for(auto&a:t["tip_m"])if(!a.is_number())throw std::invalid_argument("Invalid tip");positions[k]=V(t["tip_m"][0].get<double>(),t["tip_m"][1].get<double>(),t["tip_m"][2].get<double>());closures[k]=t["closed"].get<double>();rolls[k]=t["roll_deg"].get<double>();if(!std::isfinite(length(positions[k]))||!std::isfinite(closures[k])||!std::isfinite(rolls[k]))throw std::invalid_argument("Nonfinite tool");}
        bool holdTip[2]{},holdRoll[2]{},bounded[2]{};
        if(phase6Input)for(int k=0;k<2;k++){const auto&input=j["tools"][k];for(auto name:{"hold_tip","hold_roll","bounded_target"})if(input.contains(name)&&!input[name].is_boolean())throw std::invalid_argument("Phase6 motion flags must be boolean");holdTip[k]=input.value("hold_tip",false);holdRoll[k]=input.value("hold_roll",false);bounded[k]=input.value("bounded_target",false);}
        int rid=j["reset_id"].get<int>();bool changed=rid!=resetId;if(changed)reset(rid);if(active!=activeTool){tools[activeTool].commanded=tools[activeTool].tip;if(phase6Input)tools[activeTool].commandedRoll=tools[activeTool].roll;}if(active!=1)tools[1].strokeEdges.clear();activeTool=active;paused=j["paused"].get<bool>();
        for(int k=0;k<2;k++){auto&t=tools[k];if(changed||k==active){t.commanded=limitTip(k,positions[k]);t.commandedRoll=std::remainder(rolls[k],360.0);t.closed=std::clamp(closures[k],0.0,1.0);
                if(phase6Input){
                    // Resolve hold against the current native pose, not delayed
                    // display feedback. Persist the resulting ordinary position
                    // command for deterministic replay of effective actions.
                    if(holdTip[k])t.commanded=t.tip;
                    else if(bounded[k]){V lead=t.commanded-t.tip;const double d=length(lead);if(d>.001)t.commanded=t.tip+lead*(.001/d);}
                    if(holdRoll[k])t.commandedRoll=t.roll;
                    else if(bounded[k])t.commandedRoll=std::remainder(t.roll+std::clamp(std::remainder(t.commandedRoll-t.roll,360.),-4.,4.),360.);
                }
            }else if(closures[k]<.5)t.closed=0;if(t.closed<.5)t.strokeEdges.clear();}
        if(phase6Input&&j.contains("seq"))lastCommandSequence=j["seq"].get<uint64_t>();
        if(changed)updateJaws(true);return true;
    }
    void updateJaws(bool snap=false){for(int k=0;k<2;k++)for(int j=0;j<2;j++){auto& t=tools[k];auto vertices=jawVertices(k,j);auto x=t.dofs[j]->x.getValue(),target=x,vel=t.dofs[j]->v.getValue();for(size_t i=0;i<vertices.size();i++){vel[i]=snap?V(0,0,0):(vertices[i]-x[i])/integrationStep;target[i]=vertices[i];}if(snap)t.dofs[j]->x.setValue(target);t.dofs[j]->xfree.setValue(target);t.dofs[j]->v.setValue(vel);t.dofs[j]->vfree.setValue(vel);}}
    void commitJaws(){for(int k=0;k<2;k++)for(int j=0;j<2;j++){auto vertices=jawVertices(k,j);auto x=tools[k].dofs[j]->x.getValue();for(size_t i=0;i<vertices.size();i++)x[i]=vertices[i];tools[k].dofs[j]->x.setValue(x);}}
    void contacts(){
        const auto&lambda=solver->d_constraintForces.getValue();const auto&x=dofs->x.getValue();const bool phase9=config.phase9Outputs();
        invalidatePhase9ContactSamples();
        for(int k=0;k<2;k++){auto&t=tools[k];t.contactCount=0;t.inner[0]=t.inner[1]=0;t.force=0;t.innerNormalForce[0]=t.innerNormalForce[1]=0;t.innerPressureCenter[0]=t.innerPressureCenter[1]=V(0,0,0);t.penetration=0;t.contactPoints.clear();std::vector<bool> rows(lambda.size(),false);
            for(int j=0;j<2;j++){
                t.innerConstraintNormalForce[j]=t.innerConstraintTangentForce[j]=t.innerFrictionMax[j]=0;t.innerPositiveNormalContacts[j]=t.innerSaturatedContacts[j]=0;t.innerDiagnostics[j].clear();
                t.jawVertexForces[j].fill(V(0,0,0));
                for(auto*l:t.listeners[j])for(auto&group:l->getContactsVector())for(auto&c:group)if(c.value<.0001){t.contactCount++;bool first=c.elem.first.getCollisionModel()->getContext()==t.dofs[j]->getContext();V point=c.point[first?0:1],normal=first?V(c.normal):-V(c.normal);V innerNormal=t.poses[j].normal*(j?-1.:1.);if(dot3(point-t.poses[j].center,innerNormal)>JawT*.1&&dot3(normal,innerNormal)>.15){t.inner[j]++;t.contactPoints.emplace_back(c.point[first?1:0]);}}
                auto&matrix=t.dofs[j]->c.getValue();for(auto row=matrix.begin();row!=matrix.end();++row)if(row.index()<rows.size()){
                    rows[row.index()]=true;
                    // The mapped jaw Jacobian retains the sign and both friction
                    // directions. Sum its nodal reactions once, without using
                    // getLambda(), whose mapped storage can contain duplicates.
                    if(phase9)for(auto col=row.begin();col!=row.end();++col){
                        const V reaction=col.val()*(double(lambda[row.index()])/integrationStep);
                        t.jawContactResultantsOnTool[j]+=reaction;
                        t.jawVertexForces[j][col.index()]+=reaction;
                    }
                    // Each Coulomb constraint has normal,tangent,tangent rows.
                    // Reconstruct the normal row's mapped contact point from J;
                    // use only the inner face and its normal impulse component.
                    if(config.phase6RegulatedGrip&&row.index()%3==0){
                        V direction(0,0,0);for(auto col=row.begin();col!=row.end();++col)direction+=col.val();
                        const double norm2=dot3(direction,direction);if(norm2<1e-16)continue;
                        V point(0,0,0);const auto&jaw=t.dofs[j]->x.getValue();
                        for(auto col=row.begin();col!=row.end();++col)point+=jaw[col.index()]*(dot3(col.val(),direction)/norm2);
                        const V inward=t.poses[j].normal*(j?-1.:1.);const double projection=-dot3(direction,inward);
                        if(dot3(point-t.poses[j].center,inward)>JawT*.1&&projection>.15){
                            const double normalForce=std::max(0.,double(lambda[row.index()]))*projection/integrationStep;
                            t.innerNormalForce[j]+=normalForce;t.innerPressureCenter[j]+=point*normalForce;
                            if(lambda[row.index()]>0&&row.index()+2<lambda.size()){
                                const double normalImpulse=lambda[row.index()],tangentImpulse=std::hypot(double(lambda[row.index()+1]),double(lambda[row.index()+2]));
                                const double utilization=tangentImpulse/(config.friction*normalImpulse);
                                t.innerConstraintNormalForce[j]+=normalImpulse/integrationStep;t.innerConstraintTangentForce[j]+=tangentImpulse/integrationStep;
                                t.innerFrictionMax[j]=std::max(t.innerFrictionMax[j],utilization);++t.innerPositiveNormalContacts[j];if(utilization>=1.-1e-6)++t.innerSaturatedContacts[j];
                                if(config.phase6ContactDiagnostics)t.innerDiagnostics[j].push_back({point,direction/std::sqrt(norm2),normalImpulse,double(lambda[row.index()+1]),double(lambda[row.index()+2]),integrationStep,int(row.index())});
                            }
                        }
                    }
                }
                if(t.innerNormalForce[j]>0)t.innerPressureCenter[j]/=t.innerNormalForce[j];
            }
            if(phase9)t.contactResultantOnTool=t.jawContactResultantsOnTool[0]+t.jawContactResultantsOnTool[1];
            for(size_t i=0;i+2<lambda.size();i+=3)if(rows[i])t.force+=std::sqrt(lambda[i]*lambda[i]+lambda[i+1]*lambda[i+1]+lambda[i+2]*lambda[i+2])/integrationStep;
            for(auto&p:t.poses)for(auto&q:x){V d=q-p.center;double a=JawL*.5-std::abs(dot3(d,p.axis)),b=JawW*.5-std::abs(dot3(d,p.side)),c=JawT*.5-std::abs(dot3(d,p.normal));if(a>0&&b>0&&c>0)t.penetration=std::max(t.penetration,std::min({a,b,c}));}
        }
    }
    void captureAnchor(int toolIndex=0){auto&t=tools[toolIndex];const auto&x=dofs->x.getValue();double best=1e9;V cp;for(int f=0;f<int(sourceFaces.size());f++){auto&a=triangles[f];V q=closestTriangle(t.tip,x[a[0]],x[a[1]],x[a[2]]);if(length(q-t.tip)<best){best=length(q-t.tip);cp=q;t.anchorFace=f;}}
        auto&a=triangles[t.anchorFace];V b=x[a[1]]-x[a[0]],c=x[a[2]]-x[a[0]],d=cp-x[a[0]];double bb=dot3(b,b),bc=dot3(b,c),cc=dot3(c,c),den=bb*cc-bc*bc,u=(dot3(d,b)*cc-dot3(d,c)*bc)/den,v=(dot3(d,c)*bb-dot3(d,b)*bc)/den;t.anchorWeights=V(1-u-v,u,v);t.anchorLocal=cp-t.tip;t.slip=0;
    }
    bool split(const std::set<Edge>& batch){
        auto oldCuts=cuts;auto oldRest=rest;auto oldOrigins=origins;auto oldFixed=fixed;auto oldTriangles=triangles;auto oldTets=tets;int oldLayers=layerNodes;auto oldMasses=masses;auto oldTools=tools;auto oldRoot=root;auto oldDofs=dofs;auto oldSolver=solver;int oldComponents=components;double oldLength=cutLength;
        bool any=false;for(auto&e:batch)if(edgeFaces.count(e)&&edgeFaces[e].size()==2&&!cuts.count(e)){cuts.insert(e);cutLength+=length(original[e[1]]-original[e[0]]);any=true;}if(!any)return false;
        auto start=Clock::now();std::vector<V>x(dofs->x.getValue().begin(),dofs->x.getValue().end()),v(dofs->v.getValue().begin(),dofs->v.getValue().end());rebuildTopology(x,v);
        // Keep the entire old SOFA graph alive until the replacement is ready.
        // On construction failure its positions, constraints and anchors remain
        // valid, so no partial revision is sent to the renderer.
        try{root.reset();create(x,v);}catch(...){if(root)sofa::simulation::node::unload(root);root=oldRoot;dofs=oldDofs;solver=oldSolver;cuts=oldCuts;rest=oldRest;origins=oldOrigins;fixed=oldFixed;triangles=oldTriangles;tets=oldTets;layerNodes=oldLayers;masses=oldMasses;tools=oldTools;components=oldComponents;cutLength=oldLength;message="Topology rebuild rejected - previous state retained";safetyStops++;return false;}
        sofa::simulation::node::unload(oldRoot);revision++;cutCount++;lastRebuildMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();message="Physical cut - membrane connectivity split";return true;
    }
    bool bladeCut(){
        auto&t=tools[1];if(activeTool!=1||t.closed<.5||t.strokeUsed)return false;
        // Native inner-blade contact seeds nearest 5 mm material mesh edges
        // inside a 12 mm blade segment / 7 mm closing-wedge envelope. The
        // 3.6 mm contact-to-edge snap is a disclosed discretization bound.
        V back=unit(t.pivot-t.tip),a=t.tip,b=t.tip+back*.012;const auto&x=dofs->x.getValue();std::set<Edge> batch;
        for(auto&[e,faces]:edgeFaces)if(faces.size()==2&&!cuts.count(e)){
            int f=faces.front(),ia=-1,ib=-1;for(int j=0;j<3;j++){if(sourceFaces[f][j]==e[0])ia=triangles[f][j];if(sourceFaces[f][j]==e[1])ib=triangles[f][j];}
            V midpoint=(x[ia]+x[ib])*.5,ab=b-a;double s=std::clamp(dot3(midpoint-a,ab)/dot3(ab,ab),0.,1.);V closest=a+ab*s;
            bool actualContact=false;for(auto&cp:t.contactPoints)if(length(cp-midpoint)<.0036){actualContact=true;break;}
            // Only inner blade contacts can seed a cut, and only within the
            // finite 12 mm moving blade wedge. Store contacted material edges
            // during this closing stroke; apply once the blades reach 18 deg.
            if(actualContact&&dot3(midpoint-a,back)>-.002&&dot3(midpoint-a,back)<.014&&length(midpoint-closest)<=.007)t.strokeEdges.insert(e);
        }
        if(t.angle>18)return false;t.strokeUsed=true;
        // Resolve the contacted wedge to one incision path, never a radial set
        // of severed edges that would punch out every touched triangle. Within
        // each contacted component choose the greatest blade-axis span, then
        // find its shortest mesh-edge path. Every retained edge was seeded by
        // an actual inner-blade contact during this same closing stroke.
        std::map<int,std::vector<int>> graph;for(auto&e:t.strokeEdges){graph[e[0]].push_back(e[1]);graph[e[1]].push_back(e[0]);}
        std::set<int> seen;double bestSpan=-1;int first=-1,last=-1;
        for(auto&[seed,adj]:graph)if(!seen.count(seed)){std::queue<int> q;q.push(seed);seen.insert(seed);int low=seed,high=seed;while(!q.empty()){int n=q.front();q.pop();if(dot3(original[n],back)<dot3(original[low],back))low=n;if(dot3(original[n],back)>dot3(original[high],back))high=n;for(int m:graph[n])if(seen.insert(m).second)q.push(m);}double span=dot3(original[high]-original[low],back);if(span>bestSpan){bestSpan=span;first=low;last=high;}}
        if(first>=0&&last>=0&&first!=last){std::map<int,double> distance;std::map<int,int> previous;for(auto&[n,adj]:graph)distance[n]=1e10;distance[first]=0;using Entry=std::pair<double,int>;std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;queue.push({0,first});while(!queue.empty()){auto[d,n]=queue.top();queue.pop();if(d>distance[n])continue;for(int m:graph[n]){double next=d+length(original[m]-original[n]);if(next<distance[m]){distance[m]=next;previous[m]=n;queue.push({next,m});}}}if(distance[last]<1e9){for(int n=last;n!=first;n=previous[n])batch.insert(edge(n,previous[n]));}}
        if(batch.empty()){message="Scissors closed clear of tissue - no cut";return false;}return split(batch);
    }
    void step(){
        captureFirstFrame={};
        CaptureFirstFrame proposedCapture;
        auto nextSqueezeKnots=acceptedSqueezeKnot;
        frameForceAudit={};
        phase11audit::TeacherFrameForce acceptedAudit;
        inputDualLoad=committedDualLoad;
        auto start=Clock::now();const double previousTime=time;for(auto&tool:tools)tool.actualAngleRate=0;if(!paused&&healthy){auto prevX=dofs->x.getValue(),prevV=dofs->v.getValue();
            // Candidate and retries are transactional: pose, contact latch,
            // release state and requested targets must refer to one accepted step.
            auto oldTools=tools;auto nextTools=tools;std::array<V,2> oldTip;double oldAngle[2],oldRoll[2];bool releasedByMotion=false;
            const bool recoverable=config.phase9Outputs()&&config.phase6RegulatedGrip;
            const double oldVolume=minVolume,oldArea=minArea;
            const double shapeReserve=std::clamp((std::min(oldVolume,oldArea)-.47)/(.78-.47),0.,1.);
            double contactFraction[2]={1,1};
            for(int k=0;k<2;k++){auto&t=nextTools[k];oldTip[k]=t.tip;oldAngle[k]=t.angle;oldRoll[k]=t.roll;V d=t.commanded-t.tip;double distance=length(d);if(distance>.018*Dt)d*=.018*Dt/distance;t.tip+=d;t.roll=std::remainder(t.roll+std::clamp(std::remainder(t.commandedRoll-t.roll,360.),-60*Dt,60*Dt),360.);
                t.closureRate=0;
                if(t.closed<.5||(t.overloadRelease&&(!recoverable||k==activeTool||t.force>.12)))t.angle=std::min(40.,t.angle+65*Dt);
                else if(!t.needsOpen){
                    if(t.latched&&config.phase6RegulatedGrip){
                        // A single commanded post-contact gap stroke. The target
                        // is set only by the accepted first-contact event; no
                        // later force, slip or contact state changes this angle.
                        if(t.angle>t.holdAngle){t.closureRate=-GripAngularRateDegS;t.angle=std::max(t.holdAngle,t.angle-GripAngularRateDegS*Dt);}
                    }else{
                        if(t.latched&&t.force<GripClosureLoadN)t.holdAngle=std::max(0.,t.holdAngle-.6);
                        t.angle=std::max(t.latched?t.holdAngle:(k==1&&!config.anatomy?8.:0.),t.angle-40*Dt);
                    }
                }
                if(prescribedJawsDiagnostic)t.angle=prescribedJawAngles[k];
                const bool openContact=k==activeTool && !oldTools[k].latched && t.closed<.5 && oldAngle[k]>=35;
                const double onsetN=openContact?.008+shapeReserve*(.038-.008):.012+shapeReserve*(.12-.012);
                const double limitN=openContact?.025+shapeReserve*(.065-.025):.03+shapeReserve*(.19-.03);
                if(recoverable && oldTools[k].force>onsetN){
                    const auto& old=oldTools[k];
                    const double translation=admittedFraction(old,t.tip,old.roll,old.angle,onsetN,limitN);
                    const double rotation=admittedFraction(old,old.tip,t.roll,old.angle,onsetN,limitN);
                    const double jaw=admittedFraction(old,old.tip,old.roll,t.angle,onsetN,limitN);
                    if(translation<1) t.tip=old.tip+(t.tip-old.tip)*translation;
                    if(rotation<1) t.roll=std::remainder(old.roll+std::remainder(t.roll-old.roll,360.)*rotation,360.);
                    if(jaw<1) t.angle=old.angle+(t.angle-old.angle)*jaw;
                    contactFraction[k]=std::min({translation,rotation,jaw});
                    // A prescribed open jaw can continue crushing one cell at a
                    // fixed pose. Give the loaded surface a short separating
                    // stroke before it reaches the expensive subdivision regime.
                    // An outward user command keeps its full native speed.
                    if(openContact && old.contactCount && (translation<.85 || distance<1e-10)){
                        const double loadExcess=std::clamp((old.force-.065)/.06,0.,1.);
                        const double strainExcess=std::clamp((.64-oldVolume)/.24,0.,1.);
                        const double relief=.00030*std::max(loadExcess,strainExcess);
                        if(relief>1e-9 && length(old.contactResultantOnTool)>1e-8){
                            V delta=t.tip-old.tip+unit(old.contactResultantOnTool)*relief;
                            if(length(delta)>.018*Dt)delta=unit(delta)*(.018*Dt);
                            t.tip=limitTip(k,old.tip+delta);
                            contactFraction[k]=std::min(contactFraction[k],translation<1?translation:0.);
                        }
                    }
                }
                if(liverMotionGuard){
                    const auto admission=liverMotionGuard->admit(collisionPose(oldTools[k]),collisionPose(t));
                    if(!admission.initial_valid){tools=oldTools;tools[k].motionGuard=admission;healthy=false;lastStepAccepted=false;invalidatePhase9ContactSamples();message="Invalid rigid-liver starting pose - reset required";frame++;stepMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();return;}
                    if(admission.accepted_fraction<1){const auto pose=phase6collision::interpolate(collisionPose(oldTools[k]),collisionPose(t),admission.accepted_fraction);
                        if(admission.accepted_fraction==0)t=oldTools[k];
                        t.tip=V(pose.tip.x,pose.tip.y,pose.tip.z);t.roll=std::remainder(pose.roll_deg,360.);t.angle=pose.angle_deg;
                    }t.motionGuard=admission;
                }
                if(t.closed<.5&&(!liverMotionGuard||t.angle>oldAngle[k]+1e-12||oldAngle[k]>=40.-1e-12)){
                    if(t.latched&&!liverMotionGuard){releaseTool(t);releasedByMotion=true;}t.strokeEdges.clear();t.needsOpen=false;t.overloadRelease=false;if(t.angle>28)t.strokeUsed=false;t.gripState=t.latched?"opening":"open";
                }
            }
            std::array<V,2> nextTip;double nextAngle[2],nextRoll[2];for(int k=0;k<2;k++){nextTip[k]=nextTools[k].tip;nextAngle[k]=nextTools[k].angle;nextRoll[k]=nextTools[k].roll;}
            bool accepted=false,finite=true;double oldTime=root->getTime();int worstTet=-1;
            int baseParts=std::max(config.hybridSettings.minimumSubsteps,config.phase6RegulatedGrip?preferredSubsteps:1);
            const bool fullyOpen=allowOpenContactContinuation && config.hybridSettings.hybrid && !inputDualLoad &&
                nextTools[0].closed<.5 && nextTools[1].closed<.5 &&
                oldAngle[0]>=40.-1e-12 && oldAngle[1]>=40.-1e-12 && nextAngle[0]>=40.-1e-12 && nextAngle[1]>=40.-1e-12;
            bool openContinuation=false;
            bool lowEnergyOpenContact=false, gentleApproach=false;
            bool stationaryAtContactResolution=false;
            if(fullyOpen){
                double tissueTravel=0.;
                for(const auto& v:prevV)tissueTravel=std::max(tissueTravel,length(v)*Dt);
                openContinuation=oldTools[0].contactCount>0 || oldTools[1].contactCount>0 || tissueTravel>.4*config.thickness;
                if(oldTools[0].force<.008 && oldTools[1].force<.008 &&
                    tissueTravel<=.4*config.thickness && contactFraction[0]==1. && contactFraction[1]==1.){
                    std::vector<unsigned char> masks(prevX.size());
                    for(int hand=0;hand<2 && !gentleApproach;++hand)
                    for(int jaw=0;jaw<2 && !gentleApproach;++jaw){
                        JawPose from,to;
                        const auto before=jawPoints(oldTip[hand],oldTools[hand].pivot,oldRoll[hand],oldAngle[hand],jaw,from);
                        const auto after=jawPoints(nextTip[hand],nextTools[hand].pivot,nextRoll[hand],nextAngle[hand],jaw,to);
                        double travel=0.;
                        for(size_t i=0;i<before.size();++i)travel=std::max(travel,length(after[i]-before[i]));
                        // Expanded boxes only allocate time resolution. They never
                        // create contact, forces, changes of tool motion or new rows.
                        const double reach=phase10contact::Settings{}.activationDistance+travel+tissueTravel;
                        for(size_t i=0;i<prevX.size();++i){
                            const V offset=prevX[i]-from.center;
                            const double x=dot3(offset,from.axis), y=dot3(offset,from.side), z=dot3(offset,from.normal);
                            const double lx=.5*JawL+reach, ly=.5*JawW+reach, lz=.5*JawT+reach;
                            masks[i]=(x < -lx) | ((x>lx)<<1) | ((y < -ly)<<2) |
                                     ((y>ly)<<3) | ((z < -lz)<<4) | ((z>lz)<<5);
                        }
                        for(const auto& face:triangles){
                            if((masks[face[0]] & masks[face[1]] & masks[face[2]])==0){
                                gentleApproach=true;
                                break;
                            }
                        }
                    }
                    if(gentleApproach)baseParts=std::max(baseParts,2);
                }
                if(openContinuation){
                    double boundaryTravel=0.;
                    for(int hand=0;hand<2;hand++)for(int jaw=0;jaw<2;jaw++){
                        JawPose unused;
                        const auto from=jawPoints(oldTip[hand],oldTools[hand].pivot,oldRoll[hand],oldAngle[hand],jaw,unused);
                        const auto to=jawPoints(nextTip[hand],nextTools[hand].pivot,nextRoll[hand],nextAngle[hand],jaw,unused);
                        for(std::size_t i=0;i<from.size();i++)boundaryTravel=std::max(boundaryTravel,length(to[i]-from[i]));
                    }
                    stationaryAtContactResolution=boundaryTravel<=phase11::SolverSettings::singleContactTolerance;
                    // Once a previously loaded grasper has opened, small reaction can
                    // persist while the tissue recoils. A contact row alone does not
                    // distinguish this state from sustained indentation of the wall.
                    constexpr double minimumOpenAdmissionOnsetN=.008;
                    lowEnergyOpenContact=oldTools[0].force<minimumOpenAdmissionOnsetN &&
                        oldTools[1].force<minimumOpenAdmissionOnsetN &&
                        contactFraction[0]==1. && contactFraction[1]==1. &&
                        tissueTravel+boundaryTravel<=.5*config.thickness;
                    int estimated=1;
                    while(estimated<8 && (tissueTravel+boundaryTravel)>estimated*.5*config.thickness)estimated*=2;
                    baseParts=std::max(baseParts,estimated);
                }
            }
            auto requestedTools=nextTools;
            bool openingLoadedTool=false,anyClosingCommand=false;
            for(int k=0;k<2;++k){
                anyClosingCommand|=nextTools[k].closed>=.5;
                openingLoadedTool|=nextTools[k].closed<.5 && nextAngle[k]>oldAngle[k]+1e-8 &&
                    (oldTools[k].contactCount>0 || oldTools[k].latched || releaseRecoilArmed);
            }
            const bool releaseResolution=config.hybridSettings.hybrid && !inputDualLoad && !anyClosingCommand &&
                (openingLoadedTool || (releaseRecoilArmed && fullyOpen && (!openContinuation || lowEnergyOpenContact)));
            int closingTool=-1;double plannedSqueezeKnot=.5;
            bool closingJaw=false;
            for(int k=0;k<2;++k)
                closingJaw|=nextTools[k].closed>=.5 && nextAngle[k]<oldAngle[k]-1e-8;
            for(int k=0;k<2;++k)
                if(nextTools[k].closed>=.5 && nextTools[1-k].closed<.5 && nextAngle[k]<oldAngle[k]-1e-8)
                    closingTool=k;
            if(closingTool>=0 && acceptedSqueezeKnot[closingTool]>0.)
                plannedSqueezeKnot=acceptedSqueezeKnot[closingTool];
            // Both live inputs and recorded commands update tools[].closed before step().
            // The last committed command and the last actual unilateral load determine the edge.
            const bool firstSupportedClose=closingTool>=0 && !acceptedClosedCommand[closingTool] &&
                oldTools[closingTool].contactForceSampleValid &&
                std::isfinite(oldTools[closingTool].innerNormalForce[0]) &&
                std::isfinite(oldTools[closingTool].innerNormalForce[1]) &&
                ((oldTools[closingTool].innerNormalForce[0]>0.) != (oldTools[closingTool].innerNormalForce[1]>0.));
            if(releaseResolution)baseParts=std::max(baseParts,4);
            else if(config.hybridSettings.hybrid && closingJaw)baseParts=std::max(baseParts,2);
            bool requestedMotion=false;for(int k=0;k<2;k++)requestedMotion|=length(nextTip[k]-oldTip[k])>1e-12||std::abs(nextAngle[k]-oldAngle[k])>1e-12||std::abs(std::remainder(nextRoll[k]-oldRoll[k],360.))>1e-12;
            stabilityRecovery=nullptr;json firstRejected=nullptr,finalRejected=nullptr;int trialCount=0,acceptedPolicy=0;double acceptedFraction=1;
            size_t compressedElements=0;
            // Every recovery starts from the last accepted mechanical state.
            // Neither vertices nor velocities are projected, damped, or reset.
            auto rebuildAcceptedState=[&](){
                if(config.xpbd){
                    tools=oldTools;dofs->x.setValue(prevX);dofs->v.setValue(prevV);dofs->xfree.setValue(prevX);dofs->vfree.setValue(prevV);
                    root->setTime(oldTime);updateJaws(true);return;
                }
                auto previousRoot=root;tools=oldTools;root.reset();
                create(std::vector<V>(prevX.begin(),prevX.end()),std::vector<V>(prevV.begin(),prevV.end()));
                for(int k=0;k<2;k++)for(int j=0;j<2;j++){
                    oldTools[k].dofs[j]=nextTools[k].dofs[j]=requestedTools[k].dofs[j]=tools[k].dofs[j];
                    oldTools[k].listeners[j]=nextTools[k].listeners[j]=requestedTools[k].listeners[j]=tools[k].listeners[j];
                }
                sofa::simulation::node::unload(previousRoot);root->setTime(oldTime);
            };
            const bool hasContact=oldTools[0].contactCount>0 || oldTools[1].contactCount>0;
            const bool unloadFirst=recoverable && hasContact && (oldVolume<.30 || oldArea<.22);
            const bool retryFromHeldState=recoverable && !lastStepAccepted;
            const bool activeToolInContact=oldTools[activeTool].contactCount>0;
            const std::array<int,5> ordinaryOrder{0,1,2,3,4}, compressedOrder{4,0,1,2,3}, stationaryOrder{0,4,1,2,3};
            // Reattempt the requested motion first. With a tip movement smaller
            // than the contact resolution its fractional variants are almost
            // identical. Prefer a validated separating step before those retries.
            const auto& order=unloadFirst?compressedOrder:(stationaryAtContactResolution?stationaryOrder:ordinaryOrder);
            for(int attempt=0;attempt<(recoverable?5:1)&&!accepted;++attempt){
              const int policy=order[attempt];
              if(policy==0 && trialCount>0){
                // An early separating sweep may itself have failed. Restart the
                // operator's requested direction from exactly the committed pose.
                nextTools=requestedTools;acceptedFraction=1;
                for(int k=0;k<2;++k){nextTip[k]=nextTools[k].tip;nextAngle[k]=nextTools[k].angle;nextRoll[k]=nextTools[k].roll;}
                rebuildAcceptedState();
              }
              if(policy>0){
                if(policy<4&&!requestedMotion)continue;
                nextTools=policy==4?oldTools:requestedTools;
                acceptedFraction=policy==1?.5:policy==2?.125:0.;
                bool canUnload=false;
                for(int k=0;k<2;k++){
                    auto&t=nextTools[k];
                    if(policy<4){
                        t.tip=oldTip[k]+(requestedTools[k].tip-oldTip[k])*acceptedFraction;
                        t.angle=oldAngle[k]+(requestedTools[k].angle-oldAngle[k])*acceptedFraction;
                        t.roll=oldRoll[k]+std::remainder(requestedTools[k].roll-oldRoll[k],360.)*acceptedFraction;
                        // Grip labels will be resolved only after actual contact.
                        t.latched=oldTools[k].latched;t.grasping=oldTools[k].grasping;t.needsOpen=oldTools[k].needsOpen;
                        t.overloadRelease=oldTools[k].overloadRelease;t.strokeUsed=oldTools[k].strokeUsed;t.strokeEdges=oldTools[k].strokeEdges;t.gripState=oldTools[k].gripState;
                        if(t.closed<.5&&(t.angle>oldAngle[k]+1e-12||oldAngle[k]>=40.-1e-12)){
                            t.needsOpen=t.overloadRelease=false;t.strokeEdges.clear();if(t.angle>28)t.strokeUsed=false;t.gripState=t.latched?"opening":"open";
                        }
                    }else if((k==activeTool || !activeToolInContact) &&
                             (oldTools[k].closed>=.5||oldTools[k].latched||oldTools[k].contactCount>0)){
                        canUnload=true;t.angle=std::min(40.,oldAngle[k]+65*Dt);
                        t.commanded=t.tip;t.commandedRoll=t.roll;t.overloadRelease=true;t.needsOpen=true;t.gripState="unloading";
                        // An open jaw has no angular travel left for unloading.
                        // Use the accepted contact reaction as a short separating
                        // translation and validate the entire sweep and FEM step.
                        if(oldTools[k].contactCount>0 && (oldVolume<.55||oldArea<.50||oldTools[k].force>.12)){
                            V away=oldTools[k].contactResultantOnTool;
                            if(length(away)<1e-8)away=oldTools[k].tip-requestedTools[k].tip;
                            if(length(away)>1e-12)t.tip=limitTip(k,t.tip+unit(away)*(.018*Dt));
                            t.commanded=t.tip;
                        }
                        if(liverMotionGuard){
                            auto admission=liverMotionGuard->admit(collisionPose(oldTools[k]),collisionPose(t));
                            const auto pose=phase6collision::interpolate(collisionPose(oldTools[k]),collisionPose(t),admission.accepted_fraction);
                            t.tip=V(pose.tip.x,pose.tip.y,pose.tip.z);t.commanded=t.tip;t.angle=pose.angle_deg;t.motionGuard=admission;
                        }
                    }
                    nextTip[k]=t.tip;nextAngle[k]=t.angle;nextRoll[k]=t.roll;
                }
                if(policy==4&&!canUnload)continue;
                rebuildAcceptedState();
              }
            bool refineNumericalContact=false;
            for(int parts:config.phase6RegulatedGrip?std::vector<int>{1,2,4,8,16}:std::vector<int>{1,2,4}){
                // A compressed moving element can cross its volume floor even
                // with the tool held. Resolve its unloading dynamics first.
                const int initialParts=(unloadFirst&&policy==4)||(retryFromHeldState&&policy==0)?std::max(baseParts,8):((policy==0||policy==4)?baseParts:1);
                if(parts<initialParts)continue;
                // Bound per-update retry work. Give the operator a chance to
                // reverse, instead of exhausting five subdivision ladders on
                // the same unachievable input before servicing the socket.
                const int maximumParts=(policy==4||(policy==0&&(retryFromHeldState||baseParts>=8||openContinuation)))?16:(policy==0?4:1);
                if(recoverable && parts>initialParts && parts>maximumParts && !refineNumericalContact)break;
                if(parts>initialParts){
                    adaptiveRetries++;
                    if(config.phase6RegulatedGrip){
                        // A rejected solve also changes contact mappings and
                        // solver caches. Rebuild those from the saved mechanical
                        // state, then rebind graph handles in both semantic copies.
                        rebuildAcceptedState();
                    }else{dofs->x.setValue(prevX);dofs->v.setValue(prevV);dofs->xfree.setValue(prevX);dofs->vfree.setValue(prevV);synchronizeMappedState();root->setTime(oldTime);tools=oldTools;updateJaws(true);}
                }
                tools=nextTools;
                Phase9FEM* compressionFem=recoverable?static_cast<Phase9FEM*>(fastElasticity):nullptr;
                if(compressionFem)compressionFem->compressionModulusPa=Phase9FEM::compressionBulkMultiplier*config.young/(3*(1-2*config.poisson));
                compressedElements=0;
                trialCount++;
                integrationStep=Dt/parts;root->setDt(integrationStep);minVolume=minArea=1;worstTet=-1;maxAcceptedSubstepTravel=maxAcceptedConstraintResidual=0;finite=true;accepted=true;lastSubsteps=parts;
                if(xpbdSolver){xpbdSolver->beginAdvanceAudit();xpbdSolver->beginTractionAttempt();}
                phase11audit::TeacherFrameForce trialAudit;
                trialAudit.start=time;trialAudit.trial=trialCount;trialAudit.policy=policy;trialAudit.requestedParts=parts;
                // Place the shorter interval next to the evolving contact. A
                // new one is approached from outside; a previously loaded one
                // can change immediately when its boundary starts to move.
                const bool graded=config.hybridSettings.hybrid && policy==0 && parts==2 &&
                    !inputDualLoad && !releaseResolution && (gentleApproach || closingJaw) &&
                    !(requestedTools[0].closed>=.5 && requestedTools[1].closed>=.5);
                double firstKnot=.5;
                if(graded && closingTool>=0 && acceptedSqueezeKnot[closingTool]>0.){
                    firstKnot=acceptedSqueezeKnot[closingTool];
                }else if(graded && closingTool>=0){
                    int pressureSides=0;
                    for(int k=0;k<2;++k){
                        if(closingJaw && !(nextAngle[k]<oldAngle[k]-1e-8))continue;
                        for(int face=0;face<2;++face)
                            if(oldTools[k].innerNormalForce[face]>0.)++pressureSides;
                    }
                    if(pressureSides==1){
                        double wallTravel=0.;
                        for(const auto& v:prevV)wallTravel=std::max(wallTravel,Dt*length(v));
                        const auto contact=phase10contact::Settings{};
                        const double ratio=std::clamp(1.5*wallTravel/(contact.activationDistance-contact.contactOffset),1./32.,.5);
                        constexpr std::array<int,11> shortLevels{1,2,3,4,5,6,7,8,10,12,16};
                        double shortTime=shortLevels.front()/32.;
                        for(int level:shortLevels){
                            const double fraction=level/32.;
                            if(std::abs(fraction-ratio)<std::abs(shortTime-ratio))shortTime=fraction;
                        }
                        firstKnot=1.-shortTime;
                    }
                }
                // A resolved travel clock may replace this parent plan only on an accepted
                // first interval pair when the variant has requested persistence.
                if(graded && closingTool>=0)plannedSqueezeKnot=firstKnot;
                const bool captureFirst=graded && firstSupportedClose;
                phase11travel::Estimate travel;
                int loadedFace=-1;
                if(captureFirst){
                    const auto& oldTool=oldTools[closingTool];
                    loadedFace=oldTool.innerNormalForce[0]>0.?0:1;
                    JawPose endpoint;
                    jawPoints(nextTip[closingTool],oldTool.pivot,nextRoll[closingTool],nextAngle[closingTool],loadedFace,endpoint);
                    const auto& actual=oldTool.poses[loadedFace];
                    travel=phase11travel::estimate(oldTool.innerDiagnostics[loadedFace],prevV,Dt,[&](const auto& row){
                        return std::make_pair(phase10contact::world(actual,row.boxLocal),phase10contact::world(endpoint,row.boxLocal));
                    });
                }
                const double physicalFirstKnot=travel.resolved()?1.-travel.shortTicks/32.:firstKnot;
                for(int sub=1;sub<=parts;sub++){
                    const double knot=graded && sub==1?physicalFirstKnot:double(sub)/parts;
                    if(graded){integrationStep=Dt*(sub==1?physicalFirstKnot:1.-physicalFirstKnot);root->setDt(integrationStep);}
                    for(int k=0;k<2;k++){tools[k].tip=oldTip[k]+(nextTip[k]-oldTip[k])*knot;tools[k].angle=oldAngle[k]+(nextAngle[k]-oldAngle[k])*knot;tools[k].roll=oldRoll[k]+std::remainder(nextRoll[k]-oldRoll[k],360.)*knot;}
                    if(anatomyIntersection){double speed=0;for(const auto&v:dofs->v.getValue())speed=std::max(speed,length(v));anatomyIntersection->setLiverEnvelope(speed,integrationStep);}
                    const auto substepStart=dofs->x.getValue();
                    if(config.xpbd){
                        const phase10contact::JawFrames previous{tools[0].poses,tools[1].poses};
                        updateJaws();xpbdSolver->step(*dofs,tools,previous,integrationStep,config.friction,*liverMotionGuard,inputDualLoad,releaseResolution,closingJaw,gentleApproach);
                        if(profileSubstepAttempts){
                            const auto& s=*xpbdSolver;
                            profiledSubsteps.push_back({{"trial",trialCount},{"policy",policy},{"parts",parts},{"substep",sub},
                                {"capture_first_close",captureFirst && travel.resolved()},{"capture_travel_eligible",captureFirst},{"physical_step_s",integrationStep},
                                {"predict_ms",s.predictMs},{"detection_ms",s.contactsMs},{"predictor_material_ms",s.materialMs},
                                {"predictor_contact_ms",s.dualMs},{"hybrid_correction_ms",s.correctionMs},{"newton_ms",s.newtonMs()},
                                {"newton_calls",s.newtonCalls()},{"sweeps",s.sweepsUsed},{"backtracks",s.lineSearchBacktracks},
                                {"position_residual_m",s.balanceAfterM},{"contact_residual_m",s.residual}});
                        }
                        root->setTime(root->getTime()+integrationStep);commitJaws();
                    }else{
                        updateJaws();sofa::simulation::node::animate(root.get(),integrationStep);commitJaws();contacts();
                    }
                    const auto&trial=dofs->x.getValue();
                    if(compressionFem)compressedElements=std::max(compressedElements,compressionFem->compressed.size());
                    const double constraintResidual=config.xpbd?xpbdSolver->residual:solver->d_currentError.getValue();maxAcceptedConstraintResidual=std::max(maxAcceptedConstraintResidual,constraintResidual);
                    for(auto&f:triangles){double den=length(cross3(rest[f[1]]-rest[f[0]],rest[f[2]]-rest[f[0]]));double ratio=length(cross3(trial[f[1]]-trial[f[0]],trial[f[2]]-trial[f[0]]))/den;if(!std::isfinite(ratio))finite=false;minArea=std::min(minArea,ratio);}
                    for(size_t id=0;id<tets.size();++id){const auto&tet=tets[id];double restVolume=dot3(rest[tet[1]]-rest[tet[0]],cross3(rest[tet[2]]-rest[tet[0]],rest[tet[3]]-rest[tet[0]]));double ratio=dot3(trial[tet[1]]-trial[tet[0]],cross3(trial[tet[2]]-trial[tet[0]],trial[tet[3]]-trial[tet[0]]))/restVolume;if(!std::isfinite(ratio))finite=false;if(ratio<minVolume){minVolume=ratio;worstTet=int(id);}}
                    for(size_t i=0;i<trial.size();i++){if(!std::isfinite(length(trial[i]))||length(trial[i]-rest[i])>.20)finite=false;maxAcceptedSubstepTravel=std::max(maxAcceptedSubstepTravel,length(trial[i]-substepStart[i]));}
                    const bool intoCompression=recoverable && requestedMotion && policy<3 &&
                        ((minVolume<.30 && minVolume<oldVolume-.005)||(minArea<.22 && minArea<oldArea-.005));
                    if(!finite||minVolume<.08||minArea<.035||!std::isfinite(tools[0].force)||!std::isfinite(tools[1].force)||tools[0].force>3||tools[1].force>3||(config.phase6RegulatedGrip&&(maxAcceptedSubstepTravel>config.thickness||!std::isfinite(constraintResidual)||constraintResidual>TissueConfig::Phase6MaximumConstraintResidual))||intoCompression){
                        if(recoverable){
                            json gates=json::array();
                            if(!finite)gates.push_back("invalid_geometry");
                            if(minVolume<.08)gates.push_back("tet_volume");
                            if(minArea<.035)gates.push_back("triangle_area");
                            if(!std::isfinite(tools[0].force)||!std::isfinite(tools[1].force)||tools[0].force>3||tools[1].force>3)gates.push_back("contact_force");
                            if(maxAcceptedSubstepTravel>config.thickness)gates.push_back("node_travel");
                            if(!std::isfinite(constraintResidual)||constraintResidual>TissueConfig::Phase6MaximumConstraintResidual)gates.push_back("constraint_residual");
                            if(intoCompression)gates.push_back("compression_reserve");
                            // Numerical contact error on the requested path gets
                            // the finer integration ladder before an overload
                            // release is considered. All physical gates still apply.
                            refineNumericalContact=config.xpbd&&policy==0&&gates.size()==1&&gates[0]=="constraint_residual";
                            finalRejected={{"gates",gates},{"policy",policy},{"parts",parts},{"substep",sub},{"force_n",{tools[0].force,tools[1].force}},{"minimum_volume_tetrahedron",worstTet},{"min_tet_volume_ratio",minVolume},{"min_triangle_area_ratio",minArea},{"finite_geometry",finite},{"maximum_constraint_residual",constraintResidual},{"maximum_substep_node_travel_m",maxAcceptedSubstepTravel}};
                            if(config.xpbd){
                                const auto w=xpbdSolver->worstJaw();
                                finalRejected["xpbd_contact"]={{"jaw_residual_m",xpbdSolver->jawResidual},{"liver_residual_m",xpbdSolver->hepaticResidual},{"sweeps",xpbdSolver->sweepsUsed},
                                    {"worst_jaw",{{"tool",w.tool},{"jaw",w.jaw},{"face",w.face},{"nodes",w.nodes},{"barycentric",jvec(w.bary)},{"gap_m",w.gap},
                                        {"lambda",w.lambda},{"normal_mobility",w.normalMobility},{"friction_utilization",w.frictionUtilization},{"normal",jvec(w.normal)},{"entry_normal",jvec(w.entryNormal)}}}};
                            }
                            if(firstRejected.is_null())firstRejected=finalRejected;
                        }
                        if(config.phase6ContactDiagnostics)std::cout<<"Rejected trial parts="<<parts<<" sub="<<sub<<" nodeTravel="<<maxAcceptedSubstepTravel<<" minVolume="<<minVolume<<" forces="<<tools[0].force<<","<<tools[1].force<<" residual="<<solver->d_currentError.getValue()<<" iterations="<<solver->d_currentIterations.getValue()<<std::endl;
                        accepted=false;break;
                    }
                    if(phase11audit::recordingEnabled && config.phase9Outputs())trialAudit.append(sub,integrationStep,tools,config.xpbd);
                }
                if(accepted){
                    if(captureFirst){
                        if(TissueConfig::retainTravelClock && travel.resolved())plannedSqueezeKnot=physicalFirstKnot;
                        proposedCapture={closingTool,physicalFirstKnot,plannedSqueezeKnot,loadedFace,travel};
                    }
                    if(phase11audit::recordingEnabled && config.phase9Outputs()){trialAudit.committed=true;acceptedAudit=std::move(trialAudit);}
                    acceptedPolicy=policy;break;
                }
                if(xpbdSolver)xpbdSolver->discardTractionAttempt();
                if(firstRejected.is_null())firstRejected={{"min_tet_volume_ratio",minVolume},{"min_triangle_area_ratio",minArea},{"finite_geometry",finite},{"minimum_volume_tetrahedron",worstTet},{"maximum_constraint_residual",maxAcceptedConstraintResidual},{"maximum_substep_node_travel_m",maxAcceptedSubstepTravel}};
                // A prescribed displacement can crush an element even with a
                // converged contact solve. Backtrack that motion before spending
                // seconds refining the same overload. Numerical failures still
                // use the full adaptive subdivision ladder; recovery must pass
                // exactly the same geometric, force and solver checks.
                const bool physicalLimit=minVolume<.30||minArea<.22||tools[0].force>3||tools[1].force>3;
                if(recoverable&&policy<4&&physicalLimit&&finite&&maxAcceptedSubstepTravel<=config.thickness&&std::isfinite(maxAcceptedConstraintResidual)&&maxAcceptedConstraintResidual<=TissueConfig::Phase6MaximumConstraintResidual&&std::isfinite(tools[0].force)&&std::isfinite(tools[1].force))break;
            }
            }
            if(accepted&&acceptedPolicy>0){
                if(acceptedPolicy==4)overloadReleaseEvents++;else motionLimitedSteps++;
                stabilityRecovery={{"mode",acceptedPolicy==4?"unloading":"motion_limited"},{"motion_fraction",acceptedFraction},{"solve_attempts",trialCount},{"trigger",firstRejected}};
            }
            if(accepted && (contactFraction[0]<1 || contactFraction[1]<1)){
                if(acceptedPolicy==0){
                    ++motionLimitedSteps;
                    stabilityRecovery={{"mode","motion_limited"},{"motion_fraction",std::min(contactFraction[0],contactFraction[1])},{"solve_attempts",trialCount}};
                }
                stabilityRecovery["directional_admission"]=contactFraction;
                for(int k=0;k<2;++k)if(contactFraction[k]<1){
                    tools[k].commanded=tools[k].tip;
                    tools[k].commandedRoll=tools[k].roll;
                }
            }
            if(accepted && compressedElements && !stabilityRecovery.is_null())
                stabilityRecovery["peak_compression_regularized_tetrahedra_in_substep"]=compressedElements;
            // Retain a successful refinement briefly. Repeatedly trying an
            // already rejected coarse solve costs latency without adding accuracy.
            if(config.phase6RegulatedGrip&&accepted){
                const auto& active=tools[activeTool];
                const bool clearOpenTrial=recoverable && active.closed<.5 && !active.latched && lastSubsteps>1 &&
                    (contactFraction[activeTool]<1 || oldVolume<.55 || oldTools[activeTool].overloadRelease) &&
                    minVolume>.37 && minArea>.4 && maxAcceptedSubstepTravel<.4*config.thickness &&
                    maxAcceptedConstraintResidual<.45*TissueConfig::Phase6MaximumConstraintResidual;
                if(clearOpenTrial){preferredSubsteps=lastSubsteps/2;substepRecoveryFrames=1;}
                else if(acceptedPolicy>0||lastSubsteps>baseParts){preferredSubsteps=lastSubsteps;substepRecoveryFrames=8;}
                else if(substepRecoveryFrames>0)--substepRecoveryFrames;
                else if(preferredSubsteps>1){preferredSubsteps/=2;substepRecoveryFrames=8;}
            }
            if(accepted && config.hybridSettings.hybrid){
                for(int k=0;k<2;++k){
                    if(k==closingTool && tools[k].closed>=.5 && tools[1-k].closed<.5 &&
                       tools[k].angle<oldAngle[k]-1e-8)nextSqueezeKnots[k]=plannedSqueezeKnot;
                    else nextSqueezeKnots[k]=0.;
                }
                if(anyClosingCommand)releaseRecoilArmed=false;
                else if(openingLoadedTool)releaseRecoilArmed=true;
                else if(fullyOpen && !openContinuation && maxAcceptedSubstepTravel<phase11::SolverSettings::singlePositionTolerance)
                    releaseRecoilArmed=false;
            }
            lastStepAccepted=accepted;rejectedStepQuality=nullptr;const auto&x=dofs->x.getValue();
            if(!accepted){
              if(recoverable){
                // A bad trial says nothing about the validity of the last
                // committed state. Discard its caches and leave the service
                // receptive to the next input. Do not advance the physics
                // clock or publish failed contact forces as measurements.
                rebuildAcceptedState();
                tools=oldTools;
                updateJaws(true);
                minVolume=oldVolume;minArea=oldArea;
                for(auto& t:tools){
                    t.commanded=t.tip;t.commandedRoll=t.roll;
                    t.contactForceSampleValid=false;t.contactForceSampleDuration=0;
                }
                appliedCommandSequence=lastCommandSequence;
                rejectedStepQuality=finalRejected;
                stabilityRecovery={{"mode","motion_limited"},{"accepted",false},{"motion_fraction",0.},{"solve_attempts",trialCount},{"trigger",firstRejected},{"last_rejection",finalRejected}};
                ++motionLimitedSteps;
                message="Contact motion rejected - withdraw or change direction";
                std::cerr<<"PHASE9_CONTACT_REJECT frame="<<frame<<" attempts="<<trialCount
                         <<" first="<<firstRejected.dump()<<" last="<<finalRejected.dump()<<std::endl;
                ++frame;stepMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                return;
              }
              if(config.phase6RegulatedGrip){
                rejectedStepQuality={{"min_tet_volume_ratio",minVolume},{"min_triangle_area_ratio",minArea},{"finite_geometry",finite},{"minimum_volume_tetrahedron",worstTet},{"maximum_constraint_residual",maxAcceptedConstraintResidual},{"maximum_substep_node_travel_m",maxAcceptedSubstepTravel}};
                // Public quality metrics describe the restored geometry. The
                // rejected trial is retained separately, never presented as it.
                minVolume=minArea=1;
                for(const auto&f:triangles)minArea=std::min(minArea,length(cross3(prevX[f[1]]-prevX[f[0]],prevX[f[2]]-prevX[f[0]]))/length(cross3(rest[f[1]]-rest[f[0]],rest[f[2]]-rest[f[0]])));
                for(const auto&tet:tets)minVolume=std::min(minVolume,dot3(prevX[tet[1]]-prevX[tet[0]],cross3(prevX[tet[2]]-prevX[tet[0]],prevX[tet[3]]-prevX[tet[0]]))/dot3(rest[tet[1]]-rest[tet[0]],cross3(rest[tet[2]]-rest[tet[0]],rest[tet[3]]-rest[tet[0]])));
              }
                dofs->x.setValue(prevX);dofs->v.setValue(prevV);dofs->xfree.setValue(prevX);dofs->vfree.setValue(prevV);synchronizeMappedState();root->setTime(oldTime);tools=oldTools;invalidatePhase9ContactSamples();for(int k=0;k<2;k++){tools[k].force=0;tools[k].innerNormalForce[0]=tools[k].innerNormalForce[1]=0;for(int j=0;j<2;j++){tools[k].innerConstraintNormalForce[j]=tools[k].innerConstraintTangentForce[j]=tools[k].innerFrictionMax[j]=0;tools[k].innerPositiveNormalContacts[j]=tools[k].innerSaturatedContacts[j]=0;tools[k].innerDiagnostics[j].clear();}tools[k].contactCount=0;tools[k].penetration=0;if(config.phase9Outputs()){tools[k].inner[0]=tools[k].inner[1]=0;tools[k].contactPoints.clear();}}updateJaws(true);safetyStops++;stopInput("Safety stop - open tools or reset");if(config.phase6RegulatedGrip||!finite||minVolume<.08||minArea<.035)healthy=false;}
            else{
                if(releasedByMotion)message="Jaws opened - released";
                if(config.phase9Outputs())for(auto&t:tools){t.contactForceSampleDuration=integrationStep;t.contactForceSampleValid=std::isfinite(length(t.contactResultantOnTool))&&std::isfinite(length(t.jawContactResultantsOnTool[0]))&&std::isfinite(length(t.jawContactResultantsOnTool[1]));}
                time+=Dt;for(int k=0;k<2;k++)tools[k].actualAngleRate=(tools[k].angle-oldAngle[k])/Dt;if(phase6Input)appliedCommandSequence=lastCommandSequence;
                for(int k=0;k<(config.anatomy?2:1);k++){auto&t=tools[k];
                    // A release request is not evidence that the jaws separated.
                    // In Phase6 a blocked or microscopic opening retains the
                    // grip label while actual bilateral contact still carries load.
                    if(liverMotionGuard&&(t.closed<.5||t.overloadRelease)&&t.latched){
                        if(t.inner[0]<=0||t.inner[1]<=0||t.force<=.00001)release(k,"Friction grip released after contact separation");
                        else{t.grasping=true;t.lost=0;t.gripState=t.motionGuard.blocked?"holding":"opening";}
                    }
                    const bool supportedInitialGrip=!config.phase6RegulatedGrip||t.latched||(t.innerNormalForce[0]>=TissueConfig::Phase6MinimumBilateralNormalN&&t.innerNormalForce[1]>=TissueConfig::Phase6MinimumBilateralNormalN&&t.innerNormalForce[0]+t.innerNormalForce[1]>=TissueConfig::Phase6MinimumTotalInnerNormalN);
                    if(t.closed>=.5&&!t.needsOpen){if(t.inner[0]>0&&t.inner[1]>0&&t.force>(t.latched?.00001:.03)&&supportedInitialGrip){if(!t.latched){t.latched=true;t.establishedAngle=t.angle;t.holdAngle=config.phase6RegulatedGrip?finiteGapTarget(t.angle,config.phase6GapStrokeM):t.angle;captureAnchor(k);}t.grasping=true;t.lost=0;t.gripState="holding";}
                    else if(t.latched&&++t.lost>9){release(k,"Friction contact lost - open and regrasp");t.needsOpen=true;t.gripState="slipping";}else if(!t.latched)t.gripState=t.contactCount?"contact":"closing";}
                    if(t.anchorFace>=0){auto&f=triangles[t.anchorFace];V q=x[f[0]]*t.anchorWeights[0]+x[f[1]]*t.anchorWeights[1]+x[f[2]]*t.anchorWeights[2];t.slip=std::max(t.slip,length(q-t.tip-t.anchorLocal));}}
                if(recoverable)for(auto&t:tools)if(t.overloadRelease){t.gripState=t.latched?"unloading":"open to rearm";message="Tissue load limited - open jaws to acknowledge, then regrasp";}
                if(!config.anatomy){if(tools[1].closed>=.5)tools[1].gripState=tools[1].strokeUsed?"closed":"cutting";bladeCut();}
            }
        }
        maxDisp=0;const auto&x=dofs->x.getValue();for(size_t i=0;i<x.size();i++){double d=length(x[i]-rest[i]);if(!std::isfinite(d)||d>.20){healthy=false;stopInput("Solver safety stop - reset");break;}maxDisp=std::max(maxDisp,d);}
        if(xpbdSolver && config.hybridSettings.hybrid && healthy && lastStepAccepted && time>previousTime){
            acceptedSqueezeKnot=nextSqueezeKnots;
            for(int k=0;k<2;++k)acceptedClosedCommand[k]=tools[k].closed>=.5;
            captureFirstFrame=proposedCapture;
            xpbdSolver->commitTractionAttempt();
            committedDualLoad=std::all_of(tools.begin(),tools.end(),[](const auto& tool){
                return tool.contactForceSampleValid && std::isfinite(tool.innerNormalForce[0])
                    && std::isfinite(tool.innerNormalForce[1]) && tool.innerNormalForce[0]>0. && tool.innerNormalForce[1]>0.;
            });
        }
        if(healthy&&acceptedAudit.committed)frameForceAudit=std::move(acceptedAudit);
        frame++;stepMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    json vertices()const{json a=json::array();for(auto&v:dofs->x.getValue())a.push_back(jvec(v));return a;}
    json toolState(int k)const{
        auto&t=tools[k];json jp=json::array();for(auto&p:t.poses)jp.push_back({{"center_m",jvec(p.center)},{"axis",jvec(p.axis)},{"side",jvec(p.side)},{"normal",jvec(p.normal)}});
        json result={{"tip_m",jvec(t.tip)},{"roll_deg",t.roll},{"jaw_open_fraction",t.angle/40},{"jaw_angle_deg",t.angle},{"grasping",t.grasping},{"force_n",t.force},{"contact_force_n",t.force},{"contact_count",t.contactCount},{"inner_contacts",{t.inner[0],t.inner[1]}},{"penetration_m",t.penetration},{"slip_distance_m",t.slip},{"grip_state",t.gripState},{"jaw_poses",jp},{"pivot_m",jvec(t.pivot)}};
        if(config.phase9Outputs()){
            result["overload_release_active"]=t.overloadRelease;
            result["open_acknowledgement_required"]=t.needsOpen;
            result["contact_force_sample_valid"]=t.contactForceSampleValid;
            result["contact_force_sample_duration_s"]=t.contactForceSampleValid?json(t.contactForceSampleDuration):json(nullptr);
            result["contact_resultant_on_tool_n"]=t.contactForceSampleValid?jvec(t.contactResultantOnTool):json(nullptr);
            result["contact_resultant_magnitude_n"]=t.contactForceSampleValid?json(length(t.contactResultantOnTool)):json(nullptr);
            result["jaw_contact_resultants_on_tool_n"]=t.contactForceSampleValid?json{jvec(t.jawContactResultantsOnTool[0]),jvec(t.jawContactResultantsOnTool[1])}:json{nullptr,nullptr};
            result["contact_force_sum_magnitudes_n"]=t.force;
        }
        if(config.phase6RegulatedGrip){
            const auto&g=t.motionGuard;result["motion_guard"]={{"implementation",phase6collision::Implementation},{"blocked",g.blocked},{"reason",g.reason},{"accepted_fraction",g.accepted_fraction},{"initial_valid",g.initial_valid},{"witness_triangle",g.witness_triangle},{"clearance_margin_m",phase6collision::Settings{}.clearance_m},{"initial_clearance_m",g.initial_clearance_m},{"endpoint_clearance_m",g.endpoint_clearance_m},{"work_count",g.work_count}};
            result["inner_normal_force_n"]={t.innerNormalForce[0],t.innerNormalForce[1]};result["post_contact_requested_angle_rate_deg_s"]=t.closureRate;result["actual_jaw_angle_rate_deg_s"]=t.actualAngleRate;
            result["initial_contact_jaw_angle_deg"]=t.establishedAngle;result["commanded_latch_angle_deg"]=t.holdAngle;result["post_contact_closure_active"]=t.latched&&t.angle>t.holdAngle+1e-12;
            result["post_contact_requested_gap_stroke_m"]=config.phase6GapStrokeM;result["post_contact_actual_gap_reduction_m"]=t.latched?json(centralJawGap(t.establishedAngle)-centralJawGap(t.angle)):json(nullptr);result["central_inner_gap_m"]=centralJawGap(t.angle);
            result["ideal_symmetric_wedge_margin_deg"]=std::atan(config.friction)*180/Pi-t.angle;
            result["inner_pressure_center_m"]=json::array();result["inner_pressure_axis_position_m"]=json::array();result["inner_friction_max_utilization"]=json::array();result["inner_friction_weighted_utilization"]=json::array();
            result["inner_constraint_normal_force_n"]={t.innerConstraintNormalForce[0],t.innerConstraintNormalForce[1]};result["inner_constraint_tangential_force_n"]={t.innerConstraintTangentForce[0],t.innerConstraintTangentForce[1]};result["inner_positive_normal_contacts"]={t.innerPositiveNormalContacts[0],t.innerPositiveNormalContacts[1]};result["inner_friction_saturated_contacts"]={t.innerSaturatedContacts[0],t.innerSaturatedContacts[1]};result["inner_friction_mu"]=config.friction;result["inner_friction_saturation_relative_tolerance"]=1e-6;
            for(int j=0;j<2;j++){
                result["inner_friction_max_utilization"].push_back(t.innerConstraintNormalForce[j]>0?json(t.innerFrictionMax[j]):json(nullptr));result["inner_friction_weighted_utilization"].push_back(t.innerConstraintNormalForce[j]>0?json(t.innerConstraintTangentForce[j]/(config.friction*t.innerConstraintNormalForce[j])):json(nullptr));
                result["inner_pressure_center_m"].push_back(t.innerNormalForce[j]>0?jvec(t.innerPressureCenter[j]):json(nullptr));result["inner_pressure_axis_position_m"].push_back(t.innerNormalForce[j]>0?json(dot3(t.innerPressureCenter[j]-t.poses[j].center,t.poses[j].axis)):json(nullptr));
            }
            if(config.phase6ContactDiagnostics){result["inner_constraint_diagnostics"]=json::array();for(int j=0;j<2;j++){json contacts=json::array();for(const auto&c:t.innerDiagnostics[j])contacts.push_back({{"constraint_normal_row",c.row},{"material_nodes",c.nodes},{"material_barycentric",jvec(c.bary)},{"jaw_box_local_m",jvec(c.boxLocal)},{"point_m",jvec(c.point)},{"jaw_jacobian_normal",jvec(c.normal)},{"normal_impulse_n_s",c.normalImpulse},{"tangent_impulses_n_s",{c.tangent1,c.tangent2}},{"integration_step_s",c.dt}});result["inner_constraint_diagnostics"].push_back(contacts);}}
        }return result;
    }
    json hello(){json j={{"type","hello"},{"protocol",3},{"units","m"},{"vertices",vertices()},{"triangles",triangles},{"topology_revision",revision},{"solver","SOFA TetrahedronFEM + friction contact; full-thickness mesh-edge fan splitting"},{"dt",Dt},{"material_validated",false},{"thickness_m",Thickness},{"mesh_spacing_m",.005},{"total_mass_kg",TotalMass},{"tool_count",2},{"pivot_m",jvec(tools[0].pivot)}};if(config.phase6Assembly)j["execution_diagnostics"]=executionDiagnostics;return j;}
    json state(bool omitBulk=false){json j={{"type","state"},{"protocol",3},{"frame",frame},{"reset_id",resetId},{"time",time},{"topology_revision",revision},{"cut_count",cutCount},{"cut_edge_count",cuts.size()},{"component_count",components},{"cut_length_m",cutLength},{"step_ms",stepMs},{"topology_rebuild_ms",lastRebuildMs},{"max_displacement_m",maxDisp},{"healthy",healthy},{"message",message},{"active_tool",activeTool},{"tools",{toolState(0),toolState(1)}},{"safety_stops",safetyStops},{"min_triangle_area_ratio",minArea},{"min_tet_volume_ratio",minVolume},{"adaptive_retries",adaptiveRetries},{"last_substeps",lastSubsteps}};if(config.phase9Outputs()){j["frame_force_recording_enabled"]=phase11audit::recordingEnabled;if(phase11audit::recordingEnabled)j["frame_force_audit"]=frameForceAudit.data(Dt,!omitBulk);}if(!omitBulk){j["vertices"]=vertices();j["triangles"]=triangles;}if(config.phase6Assembly)j["execution_diagnostics"]=executionDiagnostics;auto first=toolState(0);for(auto&[key,value]:first.items())j[key]=value;if(phase6Input){j["adaptive_solver"]={{"accepted",lastStepAccepted},{"substeps",lastSubsteps},{"preferred_next_substeps",preferredSubsteps},{"coarsening_cooldown_remaining",substepRecoveryFrames},{"maximum_substep_node_travel_m",maxAcceptedSubstepTravel},{"maximum_constraint_residual",maxAcceptedConstraintResidual},{"measurement_scope",lastStepAccepted?"accepted_substeps":"rejected_final_attempt"},{"rejected_trial_quality",rejectedStepQuality}};j["interaction_version"]="phase6-bounded-position-hold-v1";j["last_command_seq"]=lastCommandSequence;j["applied_command_seq"]=appliedCommandSequence;j["manual_target_lead_limit_m"]=.001;j["manual_roll_lead_limit_deg"]=4;j["commanded_tips_m"]={jvec(tools[0].commanded),jvec(tools[1].commanded)};j["commanded_rolls_deg"]={tools[0].commandedRoll,tools[1].commandedRoll};}if(config.phase9Outputs()){j["stability_recovery"]={{"last_step",stabilityRecovery},{"motion_limited_steps",motionLimitedSteps},{"overload_release_events",overloadReleaseEvents},{"opening_acknowledgement_required",tools[0].overloadRelease||tools[1].overloadRelease}};}return j;}
};

int selfTestPhase3(Membrane&t,const std::filesystem::path&out){
    json r={{"phase",3},{"checks",json::object()},{"stages",json::array()}};bool allHealthy=true,allFinite=true;std::vector<double> costs;auto check=[&](const char*n,bool b){r["checks"][n]=b;std::cout<<n<<"="<<b<<std::endl;};
    auto run=[&](int n,const char*name){for(int i=0;i<n;i++){t.step();costs.push_back(t.stepMs);allHealthy&=t.healthy&&t.safetyStops==0;for(auto&tool:t.tools)allFinite&=std::isfinite(tool.force)&&std::isfinite(tool.penetration);for(auto&x:t.dofs->x.getValue())allFinite&=std::isfinite(length(x));}auto j=t.state();j.erase("vertices");j.erase("triangles");j.erase("jaw_poses");j["stage"]=name;r["stages"].push_back(j);std::cout<<name<<" "<<j.dump()<<std::endl;};
    run(15,"rest");check("rest_equilibrium",t.healthy&&t.maxDisp<1e-8);
    auto &g=t.tools[0],&s=t.tools[1];g.commanded=V(-.022,-.034,.0045);run(24,"approach");g.closed=1;run(45,"grasp");check("bilateral_grip",g.grasping);g.commanded[2]+=.004;run(30,"traction");check("grip_transfers_traction",g.grasping&&t.maxDisp>.002);
    t.activeTool=1;{int id=16+Membrane::Nx;auto q=t.dofs->x.getValue()[id];s.commanded=q+V(0,0,-.002);}run(35,"scissors_approach");s.closed=1;run(30,"scissors_cut");check("blade_closure_changes_topology",t.cutCount>0&&t.rest.size()>2*t.original.size());check("dual_tool_hold_during_cut",g.grasping);check("cut_state_healthy",t.healthy);
    int n=t.cutCount;run(10,"closed_stationary");check("one_cut_per_closure",t.cutCount==n);s.closed=0;run(25,"scissors_open");t.activeTool=0;s.commanded=V(.005,-.038,.003);run(35,"inactive_scissors_move");s.closed=1;run(35,"inactive_scissors_close");check("inactive_scissors_cannot_cut",t.cutCount==n);
    t.reset(10);s.commanded=V(.022,-.035,.05);run(90,"clear_air");t.activeTool=1;s.closed=1;run(35,"air_closure");check("air_closure_does_not_cut",t.cutCount==0);
    t.reset(11);auto initialMass=std::accumulate(t.masses.begin(),t.masses.end(),0.);std::set<Membrane::Edge> full;for(int x=0;x<Membrane::Nx-1;x++)full.insert(Membrane::edge(x+Membrane::Nx*3,x+1+Membrane::Nx*3));t.split(full);check("full_cut_separates_components",t.components==2);check("cut_preserves_mass",std::abs(std::accumulate(t.masses.begin(),t.masses.end(),0.)-initialMass)<1e-12);check("cut_preserves_material_elements",t.tets.size()==3*t.sourceFaces.size());
    int rev=t.revision,nodeCount=int(t.rest.size());check("repeated_same_edge_cut_idempotent",!t.split(full)&&t.revision==rev&&t.rest.size()==nodeCount);
    // Verify constitutive decoupling with a displacement on one fragment: the
    // other side has no shared node and remains at equilibrium after integration.
    auto x=t.dofs->x.getValue();for(size_t i=0;i<x.size();i++)if(t.origins[i]/Membrane::Nx<3&&t.origins[i]%Membrane::Nx<12)x[i][2]+=.001;t.dofs->x.setValue(x);run(15,"separated_load_probe");double other=0;for(size_t i=0;i<t.rest.size();i++)if(t.origins[i]/Membrane::Nx>3)other=std::max(other,length(t.dofs->x.getValue()[i]-t.rest[i]));check("separated_fragment_has_no_cross_cut_elastic_load",other<1e-8);
    t.reset(12);check("reset_restores_intact_topology",t.cuts.empty()&&t.components==1&&t.rest.size()==2*t.original.size()&&t.resetId==12);bool limits=true;for(int k=0;k<2;k++)for(V p:{V(10,10,10),V(-10,-10,-10),t.tools[k].pivot}){V d=t.limitTip(k,p)-t.tools[k].pivot;limits&=length(d)>=.12-1e-8&&length(d)<=.30+1e-8;}check("both_rcm_insertion_limits",limits);
    t.stopInput("timeout");check("watchdog_opens_both_tools",t.tools[0].closed==0&&t.tools[1].closed==0&&!t.tools[0].grasping);
    check("every_regular_step_healthy_without_protection",allHealthy);check("every_regular_state_finite",allFinite);std::sort(costs.begin(),costs.end());r["metrics"]={{"step_p95_ms",costs[size_t(.95*(costs.size()-1))]},{"step_max_ms",costs.back()},{"samples",costs.size()}};
    bool passed=true;for(auto&v:r["checks"].items())passed&=v.value().get<bool>();r["passed"]=passed;r["model"]={{"center_grid_nodes",t.original.size()},{"physical_node_count",t.rest.size()},{"boundary_triangle_count",t.triangles.size()},{"faces",t.sourceFaces.size()},{"spacing_m",.005},{"mass_kg",initialMass},{"bulk_young_pa",25000},{"tet_count",t.tets.size()},{"thickness_m",Membrane::Thickness},{"physics_substep_s",Membrane::H},{"output_dt_s",Dt},{"scissor_min_half_angle_deg",8},{"cut_commit_half_angle_deg",18},{"contact_compliance_regularization",.01}};std::ofstream(out)<<r.dump(2);return passed?0:2;
}
