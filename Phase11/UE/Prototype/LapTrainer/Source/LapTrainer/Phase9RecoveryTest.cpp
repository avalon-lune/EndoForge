#include "TrainingScene.h"
#include "SimulationBridge.h"
#include "CoreGlobals.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// Opt-in, real-controller acceptance exercise. This file owns test bookkeeping
// only. It never writes a tool pose, a latch, a transport flag or a reset ID.
// The ordinary input/controller/bridge/native path must perform every action.
namespace Phase9RecoveryTest
{
    constexpr double TipToleranceMm = .1;
    constexpr double RollToleranceDeg = .15;
    constexpr double StillSeconds = 1.2;
    constexpr double TotalTimeoutSeconds = 300;

    enum class EStage : uint8
    {
        WaitingForProductReady, Approach, Grasp, Pull, Release, ArmInterruption,
        Interruption, Finished
    };

    const TCHAR* StageName(EStage Stage)
    {
        switch (Stage)
        {
        case EStage::WaitingForProductReady: return TEXT("waiting_for_product_ready");
        case EStage::Approach: return TEXT("left_ready_preset");
        case EStage::Grasp: return TEXT("left_grasp");
        case EStage::Pull: return TEXT("left_traction");
        case EStage::Release: return TEXT("left_release");
        case EStage::ArmInterruption: return TEXT("settle_held_before_interruption");
        case EStage::Interruption: return TEXT("interruption_and_recovery");
        default: return TEXT("finished");
        }
    }

    const TCHAR* ActionName(int32 Action)
    {
        switch (Action)
        {
        case 0: return TEXT("normal-01");
        case 1: return TEXT("normal-02");
        case 2: return TEXT("held-delay-1450-01");
        case 3: return TEXT("after-delay-1450-01");
        case 4: return TEXT("held-delay-3800-01");
        case 5: return TEXT("after-delay-3800-01");
        default: return TEXT("complete");
        }
    }

    TSharedPtr<FJsonValue> VectorJson(const FVector& V)
    {
        return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{
            MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y),
            MakeShared<FJsonValueNumber>(V.Z)});
    }

    bool SaveJson(const FString& Path, const TSharedRef<FJsonObject>& Object)
    {
        FString Text;
        if (!FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Text))) return false;
        const FString Temporary = Path + TEXT(".tmp");
        return FFileHelper::SaveStringToFile(Text, *Temporary,
                   FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
            IFileManager::Get().Move(*Path, *Temporary, true, true);
    }

    bool ReadMarker(const FString& Path, TSharedPtr<FJsonObject>& Out)
    {
        if (Out.IsValid()) return true;
        FString Text;
        TSharedPtr<FJsonObject> Parsed;
        if (!FFileHelper::LoadFileToString(Text, *Path) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Parsed) || !Parsed.IsValid())
            return false;
        Out = Parsed;
        return true;
    }

    struct FSnapshot
    {
        double WallSeconds = 0, NativeSeconds = 0;
        uint64 StateId = 0, SimulationId = 0, StepIndex = 0, AppliedSequence = 0, QueuedSequence = 0;
        int32 ResetId = 0, ActiveTool = 0;
        FLapToolState Tools[2];
        FVector ActorTips[2];
        FVector PresentedTips[2], ActiveRenderedTip = FVector::ZeroVector;
        float ActorRolls[2] = {0, 0};
        bool ActorClosed[2] = {false, false}, ActorLatched[2] = {false, false};
        bool PositionTarget[2] = {false, false};
    };

    TSharedRef<FJsonObject> SnapshotJson(const FSnapshot& S)
    {
        auto O = MakeShared<FJsonObject>();
        O->SetNumberField(TEXT("wall_monotonic_s"), S.WallSeconds);
        O->SetNumberField(TEXT("native_s"), S.NativeSeconds);
        O->SetNumberField(TEXT("state_id"), static_cast<double>(S.StateId));
        O->SetNumberField(TEXT("simulation_id"), static_cast<double>(S.SimulationId));
        O->SetNumberField(TEXT("step_index"), static_cast<double>(S.StepIndex));
        O->SetNumberField(TEXT("applied_command_seq"), static_cast<double>(S.AppliedSequence));
        O->SetNumberField(TEXT("queued_command_seq"), static_cast<double>(S.QueuedSequence));
        O->SetNumberField(TEXT("reset_id"), S.ResetId);
        O->SetNumberField(TEXT("active_tool"), S.ActiveTool);
        TArray<TSharedPtr<FJsonValue>> Tools;
        for (int32 I = 0; I < 2; ++I)
        {
            const auto& T = S.Tools[I];
            auto Tool = MakeShared<FJsonObject>();
            Tool->SetNumberField(TEXT("tool"), I);
            Tool->SetField(TEXT("authoritative_tip_cm"), VectorJson(T.ActualTipCm));
            Tool->SetNumberField(TEXT("authoritative_roll_deg"), T.RollDeg);
            Tool->SetBoolField(TEXT("grasping"), T.bGrasping);
            Tool->SetNumberField(TEXT("jaw_open_fraction"), T.JawOpenFraction);
            Tool->SetStringField(TEXT("grip_state"), T.GripState);
            Tool->SetNumberField(TEXT("force_n"), T.ForceNewton);
            Tool->SetBoolField(TEXT("overload_release_active"), T.bOverloadReleaseActive);
            Tool->SetField(TEXT("actor_target_tip_cm"), VectorJson(S.ActorTips[I]));
            Tool->SetField(TEXT("presented_actual_tip_cm"), VectorJson(S.PresentedTips[I]));
            Tool->SetNumberField(TEXT("actor_target_roll_deg"), S.ActorRolls[I]);
            Tool->SetBoolField(TEXT("actor_closed"), S.ActorClosed[I]);
            Tool->SetBoolField(TEXT("actor_latched"), S.ActorLatched[I]);
            Tool->SetBoolField(TEXT("actor_position_target"), S.PositionTarget[I]);
            Tools.Add(MakeShared<FJsonValueObject>(Tool));
        }
        O->SetArrayField(TEXT("tools"), Tools);
        O->SetField(TEXT("active_rendered_tip_cm"), VectorJson(S.ActiveRenderedTip));
        return O;
    }

    double TipDifferenceMm(const FSnapshot& A, const FSnapshot& B, int32 Tool)
    {
        return FVector::Distance(A.Tools[Tool].ActualTipCm, B.Tools[Tool].ActualTipCm) * 10.;
    }

    double RollDifferenceDeg(const FSnapshot& A, const FSnapshot& B, int32 Tool)
    {
        return FMath::Abs(FMath::FindDeltaAngleDegrees(A.Tools[Tool].RollDeg, B.Tools[Tool].RollDeg));
    }

    bool BothOpen(const FSnapshot& S)
    {
        for (int32 I = 0; I < 2; ++I)
            if (S.Tools[I].bGrasping || S.Tools[I].JawOpenFraction < .99f ||
                S.ActorClosed[I] || S.ActorLatched[I] || S.PositionTarget[I]) return false;
        return true;
    }

    struct FInterruption
    {
        FString Stem;
        int32 RequestedDelayMs = 0;
        double TriggerSeconds = 0, StartedObservedSeconds = 0, DoneObservedSeconds = 0;
        double StaleSeconds = 0, AttackSeconds = 0, InputsReleasedSeconds = 0, FirstFreshSeconds = 0;
        double StableSince = 0, CompletedSeconds = 0;
        uint64 RecoveryCountBefore = 0, RecoveryCountAfter = 0, LastBeforeResumeStateId = 0;
        int32 StableStates = 0;
        bool bTriggered = false, bSawRecovering = false, bSawStale = false, bAttacked = false;
        bool bInputsReleased = false, bFirstFresh = false, bVerified = false, bPostCycleCompleted = false;
        double MaximumOldNewTipMm[2] = {0, 0}, MaximumOldNewRollDeg[2] = {0, 0};
        double MaximumStillTipMm[2] = {0, 0}, MaximumStillRollDeg[2] = {0, 0};
        bool bHasPresentedFrame = false;
        uint64 PreviousPresentedFrame = 0;
        int32 PresentedFramePairs = 0, StalePresentedFramePairs = 0, RecoveredPresentedFramePairs = 0;
        int32 PreviousPresentedActiveTool = 0;
        double PreviousPresentedSeconds = 0, MaximumPresentedGapSeconds = 0, MaximumRenderedAliasStepMm = 0;
        FVector PreviousPresentedTips[2], PreviousActiveRenderedTip = FVector::ZeroVector;
        double MaximumPresentedStepMm[2] = {0, 0};
        TArray<TSharedPtr<FJsonValue>> PresentedFrameSamples;
        FSnapshot Before, FirstFresh, StableStart, Last;
        TSharedPtr<FJsonObject> StartedMarker, DoneMarker;
    };

    TSharedRef<FJsonObject> InterruptionJson(const FInterruption& F)
    {
        auto O = MakeShared<FJsonObject>();
        O->SetStringField(TEXT("fixture_stem"), F.Stem);
        O->SetNumberField(TEXT("requested_one_way_delay_ms"), F.RequestedDelayMs);
        O->SetBoolField(TEXT("trigger_created"), F.bTriggered);
        O->SetBoolField(TEXT("recovering_gate_observed"), F.bSawRecovering);
        O->SetBoolField(TEXT("stale_detected"), F.bSawStale);
        O->SetBoolField(TEXT("preset_close_wheel_and_held_motion_injected"), F.bAttacked);
        O->SetBoolField(TEXT("injected_inputs_released"), F.bInputsReleased);
        O->SetBoolField(TEXT("new_authoritative_state_observed"), F.bFirstFresh);
        O->SetBoolField(TEXT("recovery_open_and_still_verified"), F.bVerified);
        O->SetBoolField(TEXT("subsequent_grasp_pull_release_completed"), F.bPostCycleCompleted);
        O->SetNumberField(TEXT("trigger_wall_monotonic_s"), F.TriggerSeconds);
        O->SetNumberField(TEXT("started_marker_observed_wall_monotonic_s"), F.StartedObservedSeconds);
        O->SetNumberField(TEXT("done_marker_observed_wall_monotonic_s"), F.DoneObservedSeconds);
        O->SetNumberField(TEXT("stale_observed_wall_monotonic_s"), F.StaleSeconds);
        O->SetNumberField(TEXT("attack_wall_monotonic_s"), F.AttackSeconds);
        O->SetNumberField(TEXT("inputs_released_wall_monotonic_s"), F.InputsReleasedSeconds);
        O->SetNumberField(TEXT("first_fresh_wall_monotonic_s"), F.FirstFreshSeconds);
        O->SetNumberField(TEXT("continuous_still_started_wall_monotonic_s"), F.StableSince);
        O->SetNumberField(TEXT("completed_wall_monotonic_s"), F.CompletedSeconds);
        O->SetNumberField(TEXT("continuous_still_accepted_states"), F.StableStates);
        O->SetNumberField(TEXT("recovery_count_before"), static_cast<double>(F.RecoveryCountBefore));
        O->SetNumberField(TEXT("recovery_count_after"), static_cast<double>(F.RecoveryCountAfter));
        O->SetNumberField(TEXT("presented_adjacent_frame_pairs"), F.PresentedFramePairs);
        O->SetNumberField(TEXT("stale_presented_adjacent_frame_pairs"), F.StalePresentedFramePairs);
        O->SetNumberField(TEXT("recovered_presented_adjacent_frame_pairs"), F.RecoveredPresentedFramePairs);
        O->SetNumberField(TEXT("maximum_presented_sample_gap_s"), F.MaximumPresentedGapSeconds);
        O->SetNumberField(TEXT("active_rendered_tip_adjacent_frame_max_mm"), F.MaximumRenderedAliasStepMm);
        O->SetArrayField(TEXT("presented_frame_samples"), F.PresentedFrameSamples);
        if (F.StartedMarker.IsValid()) O->SetObjectField(TEXT("fixture_started"), F.StartedMarker);
        if (F.DoneMarker.IsValid()) O->SetObjectField(TEXT("fixture_done"), F.DoneMarker);
        if (F.bTriggered) O->SetObjectField(TEXT("old_authoritative_state"), SnapshotJson(F.Before));
        if (F.bFirstFresh) O->SetObjectField(TEXT("first_new_authoritative_state"), SnapshotJson(F.FirstFresh));
        if (F.StableSince > 0) O->SetObjectField(TEXT("still_start_state"), SnapshotJson(F.StableStart));
        if (F.bFirstFresh) O->SetObjectField(TEXT("last_authoritative_state"), SnapshotJson(F.Last));
        TArray<TSharedPtr<FJsonValue>> Deltas;
        for (int32 I = 0; I < 2; ++I)
        {
            auto D = MakeShared<FJsonObject>();
            D->SetNumberField(TEXT("tool"), I);
            D->SetNumberField(TEXT("old_to_new_tip_max_mm"), F.MaximumOldNewTipMm[I]);
            D->SetNumberField(TEXT("old_to_new_roll_max_deg"), F.MaximumOldNewRollDeg[I]);
            D->SetNumberField(TEXT("continuous_still_tip_max_mm"), F.MaximumStillTipMm[I]);
            D->SetNumberField(TEXT("continuous_still_roll_max_deg"), F.MaximumStillRollDeg[I]);
            D->SetNumberField(TEXT("presented_actual_tip_adjacent_frame_max_mm"), F.MaximumPresentedStepMm[I]);
            Deltas.Add(MakeShared<FJsonValueObject>(D));
        }
        O->SetArrayField(TEXT("authoritative_pose_deltas"), Deltas);
        return O;
    }
}

// Forward-declare this type in TrainingScene.h and keep a TSharedPtr to it there.
// All recovery-only fields remain outside the normal scene/input state.
struct FPhase9RecoveryTestState
{
    Phase9RecoveryTest::EStage Stage = Phase9RecoveryTest::EStage::WaitingForProductReady;
    FString ControlDirectory;
    double StartedSeconds = 0, StageStartedSeconds = 0, LastProgressSeconds = 0;
    double StableSince = 0, LastNewStateSeconds = 0, CycleStartedSeconds = 0;
    bool bFinished = false, bBaselineEstablished = false;
    int32 Action = 0, CompletedCycles = 0, StableStates = 0, PullClicks = 0;
    int32 BaselineActorResetCount = 0, BaselineNativeResetId = 0;
    uint64 BaselineSimulationId = 0, BaselineRecoveryCount = 0;
    uint64 MotionFence = 0, LastSampleStateId = MAX_uint64, LastSampleSimulationId = MAX_uint64;
    double MaximumTissueDisplacementMm = 0;
    int32 ReleaseAction = -1, ReleaseRetractionClicks = 0;
    uint64 ReleaseMotionFence = 0;
    bool bReleaseRetraction = false, bReleaseOpenObserved = false;
    FVector ReleaseOrigin = FVector::ZeroVector, ReleasePreviousTip = FVector::ZeroVector;
    double ReleaseRetractionPathMm = 0;
    TArray<FKey> PulseReleases;
    TArray<FString> Failures;
    TArray<TSharedPtr<FJsonValue>> Events, Samples, Cycles;
    TArray<FVector> GraspVertices;
    Phase9RecoveryTest::FSnapshot Baseline, LastSample, HoldAnchor, GraspState;
    Phase9RecoveryTest::FInterruption Interruptions[2];
};

void ATrainingScene::UpdatePhase9RecoveryTest()
{
    using namespace Phase9RecoveryTest;
    if (!FParse::Param(FCommandLine::Get(), TEXT("LapRecoveryTest"))) return;
    const double Now = FPlatformTime::Seconds();
    if (!Phase9RecoveryTestState.IsValid())
    {
        Phase9RecoveryTestState = MakeShared<FPhase9RecoveryTestState>();
        auto& Initial = *Phase9RecoveryTestState;
        Initial.StartedSeconds = Initial.StageStartedSeconds = Now;
        Initial.Interruptions[0].Stem = TEXT("delay-1450-01");
        Initial.Interruptions[0].RequestedDelayMs = 1450;
        Initial.Interruptions[1].Stem = TEXT("delay-3800-01");
        Initial.Interruptions[1].RequestedDelayMs = 3800;
        FString RequestedDirectory;
        const bool HasDirectory = FParse::Value(FCommandLine::Get(), TEXT("LapRecoveryControlDir="), RequestedDirectory);
        const bool AbsoluteDirectory = HasDirectory && !RequestedDirectory.IsEmpty() && !FPaths::IsRelative(RequestedDirectory);
        Initial.ControlDirectory = AbsoluteDirectory ? FPaths::ConvertRelativePathToFull(RequestedDirectory) :
            FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Phase9Recovery")));
        if (!AbsoluteDirectory) Initial.Failures.Add(TEXT("-LapRecoveryControlDir must name an absolute directory"));
        if (!bPhase9 || bVisualPreview) Initial.Failures.Add(TEXT("Recovery exercise requires -LapPhase9 and the real native bridge"));
        if (bPhase5Test || bPhase6Test || bPhase3Test || bPhase4Test)
            Initial.Failures.Add(TEXT("Other synthetic input exercises are enabled; -LapRecoveryTest must own controller input"));
        if (!IFileManager::Get().MakeDirectory(*Initial.ControlDirectory, true))
            Initial.Failures.Add(TEXT("Unable to create recovery control/evidence directory"));
        for (const auto& F : Initial.Interruptions)
            for (const TCHAR* Suffix : {TEXT(".trigger"), TEXT(".started.json"), TEXT(".done.json")})
                if (IFileManager::Get().FileExists(*FPaths::Combine(Initial.ControlDirectory, F.Stem + Suffix)))
                    Initial.Failures.Add(FString(TEXT("Stale fixture file already exists: ")) + F.Stem + Suffix);
        UE_LOG(LogTemp, Display, TEXT("LAP_PHASE9_RECOVERY_TEST start control=%s input=PlayerController_InputKey timeout_s=%.0f"),
            *Initial.ControlDirectory, TotalTimeoutSeconds);
    }
    auto& S = *Phase9RecoveryTestState;
    if (S.bFinished) return;

    auto Event = [&](const TCHAR* Kind, const FString& Detail)
    {
        auto O = MakeShared<FJsonObject>();
        O->SetNumberField(TEXT("wall_monotonic_s"), Now);
        O->SetNumberField(TEXT("elapsed_wall_s"), Now - S.StartedSeconds);
        O->SetStringField(TEXT("event"), Kind);
        O->SetStringField(TEXT("detail"), Detail);
        O->SetStringField(TEXT("stage"), StageName(S.Stage));
        O->SetStringField(TEXT("action"), ActionName(S.Action));
        S.Events.Add(MakeShared<FJsonValueObject>(O));
    };
    auto Key = [&](const FKey& K, bool Down)
    {
        if (TestHeldKeys.Contains(K.GetFName()) == Down) return;
        SetTestKey(K, Down);
        Event(TEXT("controller_input"), K.ToString() + (Down ? TEXT(":pressed") : TEXT(":released")));
    };
    auto ReleaseInputs = [&]()
    {
        const TArray<FName> Held = TestHeldKeys.Array();
        for (const FName& K : Held) Key(FKey(K), false);
        S.PulseReleases.Reset();
    };
    auto Pulse = [&](const FKey& K)
    {
        Key(K, true);
        S.PulseReleases.AddUnique(K);
    };
    // A key pulse lasts one ordinary UpdateInput call. Dwell/timeout decisions
    // below use monotonic wall time and accepted native states, never tick counts.
    const TArray<FKey> Releases = S.PulseReleases;
    S.PulseReleases.Reset();
    for (const FKey& K : Releases) Key(K, false);

    auto BuildReport = [&](bool Final, bool Passed)
    {
        auto O = MakeShared<FJsonObject>();
        O->SetStringField(TEXT("schema"), TEXT("endoforge.phase9.interaction_recovery_test.v1"));
        O->SetNumberField(TEXT("phase"), 9);
        O->SetBoolField(TEXT("final"), Final);
        O->SetBoolField(TEXT("passed"), Final && Passed);
        O->SetNumberField(TEXT("intended_exit_code"), Final ? (Passed ? 0 : 1) : -1);
        O->SetNumberField(TEXT("ue_process_id"), FPlatformProcess::GetCurrentProcessId());
        O->SetStringField(TEXT("control_directory"), S.ControlDirectory);
        O->SetStringField(TEXT("stage"), StageName(S.Stage));
        O->SetStringField(TEXT("action"), ActionName(S.Action));
        O->SetNumberField(TEXT("elapsed_wall_s"), Now - S.StartedSeconds);
        O->SetNumberField(TEXT("maximum_wall_s"), TotalTimeoutSeconds);
        O->SetNumberField(TEXT("completed_grasp_pull_release_cycles"), S.CompletedCycles);
        O->SetStringField(TEXT("input_path"), TEXT("SetTestKey -> PlayerController InputKey -> ordinary UpdateInput / Phase6 motion -> bridge -> native. No reset or direct pose/latch assignment."));
        O->SetStringField(TEXT("fixture_contract"), TEXT("UE creates an empty <stem>.trigger. The external one-way transport fixture writes valid <stem>.started.json and <stem>.done.json; their full contents are retained. UE observation times are its own monotonic clock, not fixture timestamps."));
        O->SetStringField(TEXT("old_new_pose_reference"), TEXT("Both authoritative rigid tool tips/rolls at the final live held state before stale, compared with every newly accepted state after stale through continuous open/still recovery."));
        O->SetStringField(TEXT("process_continuity_scope"), TEXT("One UE process; unchanged native simulation_id/reset_id and monotonic state_id/step_index/native time throughout. Native PID/process ownership is additionally established by the external fixture/orchestrator markers when supplied."));
        auto Limits = MakeShared<FJsonObject>();
        Limits->SetNumberField(TEXT("authoritative_tip_delta_mm"), TipToleranceMm);
        Limits->SetNumberField(TEXT("authoritative_roll_delta_deg"), RollToleranceDeg);
        Limits->SetNumberField(TEXT("continuous_open_still_seconds"), StillSeconds);
        Limits->SetNumberField(TEXT("minimum_distinct_still_states"), 8);
        Limits->SetNumberField(TEXT("traction_target_mm"), 1);
        Limits->SetNumberField(TEXT("minimum_traction_tissue_displacement_mm"), .5);
        O->SetObjectField(TEXT("limits"), Limits);
        auto Checks = MakeShared<FJsonObject>();
        Checks->SetBoolField(TEXT("real_product_ready"), S.bBaselineEstablished);
        Checks->SetBoolField(TEXT("two_normal_and_two_post_recovery_cycles"), S.CompletedCycles == 4);
        Checks->SetBoolField(TEXT("both_interruptions_verified"), S.Interruptions[0].bVerified && S.Interruptions[1].bVerified);
        Checks->SetBoolField(TEXT("control_regained_after_each_interruption"), S.Interruptions[0].bPostCycleCompleted && S.Interruptions[1].bPostCycleCompleted);
        bool PresentedVerified = true;
        for (const auto& F : S.Interruptions)
            PresentedVerified &= F.bVerified && F.PresentedFramePairs >= 8 && F.StalePresentedFramePairs > 0 &&
                F.RecoveredPresentedFramePairs >= 8 && F.MaximumPresentedStepMm[0] <= TipToleranceMm + 1.e-9 &&
                F.MaximumPresentedStepMm[1] <= TipToleranceMm + 1.e-9 &&
                F.MaximumRenderedAliasStepMm <= TipToleranceMm + 1.e-9;
        Checks->SetBoolField(TEXT("both_presented_tools_adjacent_frame_motion_within_0_1mm"), PresentedVerified);
        Checks->SetBoolField(TEXT("same_native_simulation_without_reset"), S.bBaselineEstablished && Bridge &&
            Bridge->GetSimulationId() == S.BaselineSimulationId && ResetCount == S.BaselineActorResetCount &&
            Bridge->GetAcknowledgedResetId() == S.BaselineNativeResetId);
        Checks->SetBoolField(TEXT("exactly_two_recovery_episodes"), S.bBaselineEstablished && Bridge &&
            Bridge->GetRecoveryCount() == S.BaselineRecoveryCount + 2);
        Checks->SetBoolField(TEXT("zero_terminal_or_unhealthy_states"), Bridge && Bridge->GetSafetyStopCount() == 0 && Bridge->GetUnhealthyStateCount() == 0);
        Checks->SetBoolField(TEXT("zero_protocol_rejections"), Bridge && Bridge->GetRejectedStateCount() == 0);
        Checks->SetBoolField(TEXT("finished_live_healthy_open"), Bridge && Bridge->IsHealthy() && !Bridge->IsInteractionRecovering() &&
            S.CompletedCycles == 4 && BothOpen(S.LastSample));
        O->SetObjectField(TEXT("checks"), Checks);
        if (S.bBaselineEstablished) O->SetObjectField(TEXT("baseline_authoritative_state"), SnapshotJson(S.Baseline));
        O->SetNumberField(TEXT("baseline_recovery_count"), static_cast<double>(S.BaselineRecoveryCount));
        O->SetNumberField(TEXT("final_recovery_count"), Bridge ? static_cast<double>(Bridge->GetRecoveryCount()) : -1);
        O->SetNumberField(TEXT("native_safety_stop_count"), Bridge ? static_cast<double>(Bridge->GetSafetyStopCount()) : -1);
        O->SetNumberField(TEXT("unhealthy_state_count"), Bridge ? static_cast<double>(Bridge->GetUnhealthyStateCount()) : -1);
        O->SetNumberField(TEXT("rejected_state_count"), Bridge ? static_cast<double>(Bridge->GetRejectedStateCount()) : -1);
        TArray<TSharedPtr<FJsonValue>> Faults;
        for (const auto& F : S.Interruptions) Faults.Add(MakeShared<FJsonValueObject>(InterruptionJson(F)));
        O->SetArrayField(TEXT("interruptions"), Faults);
        O->SetArrayField(TEXT("cycles"), S.Cycles);
        O->SetArrayField(TEXT("events"), S.Events);
        O->SetArrayField(TEXT("accepted_state_samples"), S.Samples);
        TArray<TSharedPtr<FJsonValue>> Errors;
        for (const FString& F : S.Failures) Errors.Add(MakeShared<FJsonValueString>(F));
        O->SetArrayField(TEXT("errors"), Errors);
        return O;
    };
    auto Finish = [&](const FString& Failure)
    {
        if (!Failure.IsEmpty()) S.Failures.AddUnique(Failure);
        ReleaseInputs();
        S.bFinished = true;
        S.Stage = EStage::Finished;
        bool Passed = S.Failures.IsEmpty();
        auto Report = BuildReport(true, Passed);
        const auto& Checks = Report->GetObjectField(TEXT("checks"));
        for (const auto& Check : Checks->Values) Passed &= Check.Value->AsBool();
        if (!Passed && S.Failures.IsEmpty()) S.Failures.Add(TEXT("Final acceptance checks were not all satisfied"));
        Report = BuildReport(true, Passed);
        if (!SaveJson(FPaths::Combine(S.ControlDirectory, TEXT("phase9-recovery-test.json")), Report))
        {
            Passed = false;
            S.Failures.Add(TEXT("Final recovery evidence write failed"));
            UE_LOG(LogTemp, Error, TEXT("LAP_PHASE9_RECOVERY_TEST could not write final JSON to %s"), *S.ControlDirectory);
        }
        SaveJson(FPaths::Combine(S.ControlDirectory, TEXT("phase9-recovery-progress.json")), BuildReport(true, Passed));
        UE_LOG(LogTemp, Display, TEXT("LAP_PHASE9_RECOVERY_TEST %s cycles=%d recoveries=%llu wall_s=%.3f errors=%s"),
            Passed ? TEXT("PASS") : TEXT("FAIL"), S.CompletedCycles,
            static_cast<unsigned long long>(Bridge ? Bridge->GetRecoveryCount() : 0), Now - S.StartedSeconds,
            *FString::Join(S.Failures, TEXT(" | ")));
        // The opt-in exercise always terminates with a meaningful process code;
        // it does not depend on LapAutoExit or another milestone's test finisher.
        FPlatformMisc::RequestExitWithStatus(false, Passed ? 0 : 1);
    };
    auto ChangeStage = [&](EStage Stage)
    {
        S.Stage = Stage;
        S.StageStartedSeconds = Now;
        S.StableSince = 0;
        S.StableStates = 0;
        Event(TEXT("stage"), StageName(Stage));
        UE_LOG(LogTemp, Display, TEXT("LAP_PHASE9_RECOVERY_STAGE action=%s stage=%s wall_s=%.3f"),
            ActionName(S.Action), StageName(Stage), Now - S.StartedSeconds);
        S.LastProgressSeconds = 0;
    };
    auto StartApproach = [&]()
    {
        ReleaseInputs();
        S.CycleStartedSeconds = Now;
        S.PullClicks = 0;
        S.MotionFence = 0;
        S.MaximumTissueDisplacementMm = 0;
        Pulse(EKeys::Two);
        ChangeStage(EStage::Approach);
    };
    auto SamplePresentation = [&](FInterruption& F) -> FString
    {
        // Called once per distinct UE frame at actor-Tick entry, including frames
        // with no native packet. These are the actual preceding UpdateInstrument
        // outputs used to position both instruments, not bridge tip substitutes.
        if (F.bHasPresentedFrame && F.PreviousPresentedFrame == GFrameCounter) return FString();
        if (ActualTips[0].ContainsNaN() || ActualTips[1].ContainsNaN() || RenderedTip.ContainsNaN())
            return TEXT("A presented instrument tip became non-finite during recovery");
        auto O = MakeShared<FJsonObject>();
        O->SetNumberField(TEXT("ue_frame"), static_cast<double>(GFrameCounter));
        O->SetNumberField(TEXT("wall_monotonic_s"), Now);
        O->SetNumberField(TEXT("active_tool"), ActiveTool);
        O->SetBoolField(TEXT("connected"), Bridge && Bridge->IsConnected());
        O->SetBoolField(TEXT("interaction_recovering"), Bridge && Bridge->IsInteractionRecovering());
        O->SetBoolField(TEXT("stale_already_observed"), F.bSawStale);
        O->SetNumberField(TEXT("latest_native_state_id"), Bridge ? static_cast<double>(Bridge->GetStateId()) : -1);
        O->SetField(TEXT("left_actual_tip_cm"), VectorJson(ActualTips[0]));
        O->SetField(TEXT("right_actual_tip_cm"), VectorJson(ActualTips[1]));
        O->SetField(TEXT("active_rendered_tip_cm"), VectorJson(RenderedTip));
        FString Failure;
        if (F.bHasPresentedFrame)
        {
            ++F.PresentedFramePairs;
            if (F.bSawStale && !F.bFirstFresh) ++F.StalePresentedFramePairs;
            if (F.bFirstFresh) ++F.RecoveredPresentedFramePairs;
            F.MaximumPresentedGapSeconds = FMath::Max(F.MaximumPresentedGapSeconds, Now - F.PreviousPresentedSeconds);
            O->SetNumberField(TEXT("previous_ue_frame"), static_cast<double>(F.PreviousPresentedFrame));
            O->SetNumberField(TEXT("sample_gap_s"), Now - F.PreviousPresentedSeconds);
            for (int32 I = 0; I < 2; ++I)
            {
                const double StepMm = FVector::Distance(ActualTips[I], F.PreviousPresentedTips[I]) * 10.;
                F.MaximumPresentedStepMm[I] = FMath::Max(F.MaximumPresentedStepMm[I], StepMm);
                O->SetNumberField(I == 0 ? TEXT("left_adjacent_frame_step_mm") : TEXT("right_adjacent_frame_step_mm"), StepMm);
                if (StepMm > TipToleranceMm + 1.e-9)
                    Failure = FString::Printf(TEXT("%s presented tool %d jumped %.6f mm between UE frames %llu and %llu"),
                        *F.Stem, I, StepMm, static_cast<unsigned long long>(F.PreviousPresentedFrame),
                        static_cast<unsigned long long>(GFrameCounter));
            }
            const bool SameActiveTool = ActiveTool == F.PreviousPresentedActiveTool;
            O->SetBoolField(TEXT("active_rendered_tip_compares_same_tool"), SameActiveTool);
            if (SameActiveTool)
            {
                const double StepMm = FVector::Distance(RenderedTip, F.PreviousActiveRenderedTip) * 10.;
                F.MaximumRenderedAliasStepMm = FMath::Max(F.MaximumRenderedAliasStepMm, StepMm);
                O->SetNumberField(TEXT("active_rendered_tip_adjacent_frame_step_mm"), StepMm);
                if (StepMm > TipToleranceMm + 1.e-9)
                    Failure = FString::Printf(TEXT("%s active RenderedTip jumped %.6f mm between adjacent presented samples"), *F.Stem, StepMm);
            }
        }
        F.PresentedFrameSamples.Add(MakeShared<FJsonValueObject>(O));
        F.bHasPresentedFrame = true;
        F.PreviousPresentedFrame = GFrameCounter;
        F.PreviousPresentedSeconds = Now;
        F.PreviousPresentedTips[0] = ActualTips[0];
        F.PreviousPresentedTips[1] = ActualTips[1];
        F.PreviousActiveRenderedTip = RenderedTip;
        F.PreviousPresentedActiveTool = ActiveTool;
        return Failure;
    };

    if (!S.Failures.IsEmpty()) { Finish(FString()); return; }
    if (Now - S.StartedSeconds > TotalTimeoutSeconds)
    { Finish(FString::Printf(TEXT("Monotonic 300-second recovery exercise timeout at %s / %s"), ActionName(S.Action), StageName(S.Stage))); return; }
    if (!AnatomyError.IsEmpty()) { Finish(AnatomyError); return; }

    FSnapshot Current;
    const FLapToolState* Left = Bridge ? Bridge->GetToolState(0) : nullptr;
    const FLapToolState* Right = Bridge ? Bridge->GetToolState(1) : nullptr;
    FString StateType;
    const bool HasState = Bridge && Left && Right && Bridge->GetAcceptedState().IsValid() &&
        Bridge->GetAcceptedState()->TryGetStringField(TEXT("type"), StateType) && StateType == TEXT("state");
    bool NewState = false;
    if (HasState)
    {
        Current.WallSeconds = Now;
        Current.NativeSeconds = Bridge->GetNativeTime();
        Current.StateId = Bridge->GetStateId();
        Current.SimulationId = Bridge->GetSimulationId();
        Current.StepIndex = Bridge->GetStepIndex();
        Current.AppliedSequence = Bridge->GetAppliedCommandSequence();
        Current.QueuedSequence = Bridge->GetQueuedCommandSequence();
        Current.ResetId = Bridge->GetAcknowledgedResetId();
        Current.ActiveTool = ActiveTool;
        Current.ActiveRenderedTip = RenderedTip;
        Current.Tools[0] = *Left;
        Current.Tools[1] = *Right;
        for (int32 I = 0; I < 2; ++I)
        {
            Current.ActorTips[I] = ToolTips[I];
            Current.PresentedTips[I] = ActualTips[I];
            Current.ActorRolls[I] = ToolRolls[I];
            Current.ActorClosed[I] = ToolClosed[I];
            Current.ActorLatched[I] = Phase5Latches[I];
            Current.PositionTarget[I] = Phase6Interaction.Tools[I].bPositionTarget;
        }
        NewState = Current.StateId != S.LastSampleStateId || Current.SimulationId != S.LastSampleSimulationId;
    }
    if (S.bBaselineEstablished)
    {
        if (!Bridge || Bridge->GetSafetyStopCount() != 0 || Bridge->GetUnhealthyStateCount() != 0)
        { Finish(TEXT("Unexpected native terminal/safety stop or unhealthy authoritative state")); return; }
        if (Bridge->GetRejectedStateCount() != 0)
        { Finish(TEXT("Unexpected protocol rejection during the recovery exercise")); return; }
        if (!Bridge->GetSessionError().IsEmpty() || Bridge->GetSessionMode() != TEXT("idle"))
        { Finish(TEXT("Unexpected native session error or mode change")); return; }
        if (ResetCount != S.BaselineActorResetCount)
        { Finish(TEXT("A reset occurred; recovery must succeed without resetting the exercise")); return; }
        if (HasState && (Current.SimulationId != S.BaselineSimulationId || Current.ResetId != S.BaselineNativeResetId ||
            Current.StateId < S.LastSample.StateId || Current.StepIndex < S.LastSample.StepIndex ||
            Current.NativeSeconds + 1.e-9 < S.LastSample.NativeSeconds))
        { Finish(TEXT("Native simulation/reset identity or monotonic progression changed across recovery")); return; }
        if (S.Stage != EStage::Interruption && Bridge->IsInteractionRecovering())
        { Finish(TEXT("Unexpected recovery episode outside an armed transport interruption")); return; }
    }
    if (HasState && NewState)
    {
        S.LastNewStateSeconds = Now;
        S.LastSampleStateId = Current.StateId;
        S.LastSampleSimulationId = Current.SimulationId;
        S.LastSample = Current;
        if (S.bBaselineEstablished)
        {
            auto Sample = SnapshotJson(Current);
            Sample->SetStringField(TEXT("action"), ActionName(S.Action));
            Sample->SetStringField(TEXT("stage"), StageName(S.Stage));
            Sample->SetBoolField(TEXT("interaction_recovering"), Bridge->IsInteractionRecovering());
            S.Samples.Add(MakeShared<FJsonValueObject>(Sample));
        }
    }
    if (Now - S.LastProgressSeconds >= 2)
    {
        if (!SaveJson(FPaths::Combine(S.ControlDirectory, TEXT("phase9-recovery-progress.json")), BuildReport(false, false)))
        { Finish(TEXT("Recovery progress evidence write failed")); return; }
        S.LastProgressSeconds = Now;
    }

    switch (S.Stage)
    {
    case EStage::WaitingForProductReady:
        // This is the normal product startup gate, with no foundation exercise,
        // frozen capture, rendering proof or acceptance-reset prerequisite.
        if (Now - S.StartedSeconds > 120)
        { Finish(TEXT("Normal product/native readiness did not complete within 120 seconds")); return; }
        if (!bPhase6StartupReady || !bPhase5HomeAdopted || !bHasSurface || !HasState ||
            !UGameplayStatics::GetPlayerController(this, 0) || !Bridge->IsHealthy() ||
            !Bridge->HasAcknowledgedReset() || Bridge->IsInteractionRecovering()) return;
        if (Bridge->GetSafetyStopCount() != 0 || Bridge->GetUnhealthyStateCount() != 0 ||
            Bridge->GetRejectedStateCount() != 0 || Bridge->GetRecoveryCount() != 0 || !BothOpen(Current))
        { Finish(TEXT("The initial live product state is not clean, healthy and open")); return; }
        S.Baseline = S.LastSample = Current;
        S.BaselineSimulationId = Current.SimulationId;
        S.BaselineNativeResetId = Current.ResetId;
        S.BaselineActorResetCount = ResetCount;
        S.BaselineRecoveryCount = Bridge->GetRecoveryCount();
        S.bBaselineEstablished = true;
        Event(TEXT("baseline"), TEXT("one live native simulation; no reset will be requested"));
        StartApproach();
        break;

    case EStage::Approach:
        if (Now - S.StageStartedSeconds > 30)
        { Finish(TEXT("Ordinary left ready preset did not settle within 30 seconds")); return; }
        if (!HasState) return;
        if (ActiveTool == 0 && !Phase6SampledApproachWaypoints[0].IsEmpty() &&
            !Phase6Interaction.Tools[0].bPositionTarget &&
            FVector::Distance(Left->ActualTipCm, Phase6SampledReadyTargets[0]) * 10 <= .12 &&
            FMath::Abs(FMath::FindDeltaAngleDegrees(Left->RollDeg, Phase6ReadyRolls[0])) <= .1)
        {
            if (S.StableSince <= 0) S.StableSince = Now;
            if (NewState) ++S.StableStates;
            if (Now - S.StableSince >= .15 && S.StableStates >= 2)
            { Pulse(EKeys::F); ChangeStage(EStage::Grasp); }
        }
        else { S.StableSince = 0; S.StableStates = 0; }
        break;

    case EStage::Grasp:
        if (Now - S.StageStartedSeconds > 12)
        { Finish(TEXT("Left jaw did not acquire a physical native grasp within 12 seconds")); return; }
        if (!HasState || !Left->bGrasping) { S.StableSince = 0; S.StableStates = 0; return; }
        if (S.StableSince <= 0) { S.StableSince = Now; S.HoldAnchor = Current; }
        if (NewState) ++S.StableStates;
        if (Now - S.StableSince < .25 || S.StableStates < 3) return;
        S.GraspState = Current;
        if (S.Action == 2 || S.Action == 4)
        { S.HoldAnchor = Current; ChangeStage(EStage::ArmInterruption); break; }
        {
            TArray<int32> Faces;
            if (!Bridge->GetSurface(S.GraspVertices, Faces) || S.GraspVertices.IsEmpty())
            { Finish(TEXT("No native tissue baseline is available for traction verification")); return; }
        }
        ChangeStage(EStage::Pull);
        break;

    case EStage::Pull:
        if (Now - S.StageStartedSeconds > 10)
        { Finish(TEXT("Five ordinary Ctrl+wheel traction pulses did not settle within 10 seconds")); return; }
        if (!HasState) return;
        if (!Left->bGrasping) { Finish(TEXT("Left native grasp was lost during the 1 mm traction")); return; }
        if (S.MotionFence && (Current.AppliedSequence < S.MotionFence || Phase6Interaction.Tools[0].bPositionTarget)) return;
        S.MotionFence = 0;
        if (S.PullClicks < 5)
        {
            Key(EKeys::LeftControl, true);
            Pulse(EKeys::MouseScrollUp); // ordinary precision pulse: +0.2 mm
            S.MotionFence = Bridge->GetQueuedCommandSequence() + 1;
            ++S.PullClicks;
            return;
        }
        Key(EKeys::LeftControl, false);
        if (S.StableSince <= 0) S.StableSince = Now;
        if (NewState) ++S.StableStates;
        if (Now - S.StableSince < .2 || S.StableStates < 3) return;
        {
            TArray<FVector> Vertices;
            TArray<int32> Faces;
            if (!Bridge->GetSurface(Vertices, Faces) || Vertices.Num() != S.GraspVertices.Num())
            { Finish(TEXT("Native tissue topology changed while measuring traction")); return; }
            for (int32 I = 0; I < Vertices.Num(); ++I)
                S.MaximumTissueDisplacementMm = FMath::Max(S.MaximumTissueDisplacementMm,
                    FVector::Distance(Vertices[I], S.GraspVertices[I]) * 10.);
            const FVector DeltaMm = (Left->ActualTipCm - S.GraspState.Tools[0].ActualTipCm) * 10.;
            if (DeltaMm.Z < .8 || DeltaMm.Z > 1.2 || FVector2D(DeltaMm.X, DeltaMm.Y).Size() > .1 ||
                S.MaximumTissueDisplacementMm <= .5)
            { Finish(TEXT("Accepted traction did not move the held tip by 1 mm and deform native tissue by >0.5 mm")); return; }
            auto Cycle = MakeShared<FJsonObject>();
            Cycle->SetStringField(TEXT("action"), ActionName(S.Action));
            Cycle->SetNumberField(TEXT("started_wall_monotonic_s"), S.CycleStartedSeconds);
            Cycle->SetNumberField(TEXT("precision_wheel_pulses"), S.PullClicks);
            Cycle->SetObjectField(TEXT("grasp_state"), SnapshotJson(S.GraspState));
            Cycle->SetObjectField(TEXT("traction_state"), SnapshotJson(Current));
            Cycle->SetField(TEXT("accepted_tip_delta_mm"), VectorJson(DeltaMm));
            Cycle->SetNumberField(TEXT("maximum_native_node_displacement_from_grasp_mm"), S.MaximumTissueDisplacementMm);
            S.Cycles.Add(MakeShared<FJsonValueObject>(Cycle));
            Pulse(EKeys::F);
            ChangeStage(EStage::Release);
        }
        break;

    case EStage::Release:
    {
        // Normal F opening can retain bilateral contact under the r3 contact
        // definition even at fully open jaws. Only this normal-action stage may
        // withdraw the already-open left tool. Recovery observations never use
        // this path, and keep their original pose and stillness limits.
        if (Now - S.StageStartedSeconds > 25)
        { Finish(TEXT("Normal open/retract release did not clear physical grasp within 25 seconds and at most 6 mm")); return; }
        if (!HasState) return;
        if (S.ReleaseAction != S.Action)
        {
            S.ReleaseAction = S.Action;
            S.ReleaseRetractionClicks = 0;
            S.ReleaseMotionFence = 0;
            S.bReleaseRetraction = false;
            S.bReleaseOpenObserved = false;
            S.ReleaseOrigin = S.ReleasePreviousTip = Left->ActualTipCm;
            S.ReleaseRetractionPathMm = 0;
            S.Cycles.Last()->AsObject()->SetObjectField(TEXT("f_release_initial_state"), SnapshotJson(Current));
        }
        if (NewState)
        {
            S.ReleaseRetractionPathMm += FVector::Distance(S.ReleasePreviousTip, Left->ActualTipCm) * 10.;
            S.ReleasePreviousTip = Left->ActualTipCm;
        }
        const FVector RetractionDeltaMm = (Left->ActualTipCm - S.ReleaseOrigin) * 10.;
        const bool OpenCommand = !Current.ActorClosed[0] && !Current.ActorLatched[0];
        const bool OpenLeft = OpenCommand && Left->JawOpenFraction >= .99f;
        auto Cycle = S.Cycles.Last()->AsObject();
        Cycle->SetBoolField(TEXT("release_retraction_used"), S.bReleaseRetraction);
        Cycle->SetNumberField(TEXT("release_retraction_precision_wheel_pulses"), S.ReleaseRetractionClicks);
        Cycle->SetNumberField(TEXT("release_retraction_requested_mm"), S.ReleaseRetractionClicks * .2);
        Cycle->SetNumberField(TEXT("release_retraction_actual_z_mm"), RetractionDeltaMm.Z);
        Cycle->SetNumberField(TEXT("release_retraction_actual_distance_mm"), RetractionDeltaMm.Size());
        Cycle->SetNumberField(TEXT("release_retraction_actual_path_mm"), S.ReleaseRetractionPathMm);
        Cycle->SetNumberField(TEXT("release_retraction_limit_mm"), 6);
        Cycle->SetNumberField(TEXT("release_retraction_level_mm"), 1);
        Cycle->SetBoolField(TEXT("release_open_observed"), S.bReleaseOpenObserved);
        Cycle->SetBoolField(TEXT("release_grasp_cleared"), !Left->bGrasping && !Right->bGrasping);
        Cycle->SetBoolField(TEXT("release_continuously_open_verified"), false);
        Cycle->SetObjectField(TEXT("release_latest_state"), SnapshotJson(Current));
        if (RetractionDeltaMm.Z > 6. + 1.e-6 || RetractionDeltaMm.Size() > 6. + 1.e-6)
        { Finish(TEXT("Normal release withdrawal exceeded the 6 mm actual displacement limit")); return; }
        if (OpenLeft && !S.bReleaseOpenObserved)
        {
            S.bReleaseOpenObserved = true;
            Cycle->SetBoolField(TEXT("release_open_observed"), true);
            Cycle->SetObjectField(TEXT("f_release_fully_open_state"), SnapshotJson(Current));
            Event(TEXT("normal_release_fully_open"), Left->bGrasping ?
                TEXT("open command acknowledged; bilateral contact remains") : TEXT("open command acknowledged; physical grasp cleared"));
        }
        if (S.ReleaseMotionFence && (Current.AppliedSequence < S.ReleaseMotionFence ||
            Phase6Interaction.Tools[0].bPositionTarget))
        { S.StableSince = 0; S.StableStates = 0; return; }
        S.ReleaseMotionFence = 0;
        const bool RetractionLevelInProgress = S.ReleaseRetractionClicks % 5 != 0;
        if (!BothOpen(Current) || RetractionLevelInProgress)
        {
            S.StableSince = 0;
            S.StableStates = 0;
            if (!OpenLeft) { Key(EKeys::LeftControl, false); return; }
            if (Left->bGrasping || RetractionLevelInProgress)
            {
                if (ActiveTool != 0)
                { Finish(TEXT("Normal release withdrawal requires the original left tool to remain active")); return; }
                if (S.ReleaseRetractionClicks >= 30)
                { Finish(TEXT("Fully open left tool still has physical grasp after the 6 mm withdrawal limit")); return; }
                if (!S.bReleaseRetraction)
                {
                    S.bReleaseRetraction = true;
                    Cycle->SetObjectField(TEXT("release_retraction_started_state"), SnapshotJson(Current));
                    Event(TEXT("normal_release_retraction_started"), TEXT("F-open jaws retain contact; ordinary Ctrl+wheel withdrawal"));
                }
                // Five acknowledged precision wheel pulses form one +1 mm
                // withdrawal level. Re-evaluate physical release at each level;
                // never issue more than six levels or directly assign a pose.
                Key(EKeys::LeftControl, true);
                Pulse(EKeys::MouseScrollUp);
                S.ReleaseMotionFence = Bridge->GetQueuedCommandSequence() + 1;
                ++S.ReleaseRetractionClicks;
                Cycle->SetBoolField(TEXT("release_retraction_used"), true);
                Cycle->SetNumberField(TEXT("release_retraction_precision_wheel_pulses"), S.ReleaseRetractionClicks);
                Cycle->SetNumberField(TEXT("release_retraction_requested_mm"), S.ReleaseRetractionClicks * .2);
                if (S.ReleaseRetractionClicks % 5 == 0)
                    Event(TEXT("normal_release_retraction_level_issued"), FString::Printf(TEXT("+%.1f mm requested total"), S.ReleaseRetractionClicks * .2));
            }
            return;
        }
        Key(EKeys::LeftControl, false);
        if (S.StableSince <= 0) S.StableSince = Now;
        if (NewState) ++S.StableStates;
        if (Now - S.StableSince < .4 || S.StableStates < 3) return;
        Cycle->SetObjectField(TEXT("released_state"), SnapshotJson(Current));
        Cycle->SetBoolField(TEXT("release_grasp_cleared"), true);
        Cycle->SetBoolField(TEXT("release_continuously_open_verified"), true);
        Cycle->SetStringField(TEXT("release_result"), S.bReleaseRetraction ?
            TEXT("physical_grasp_cleared_after_open_withdrawal") : TEXT("physical_grasp_cleared_by_f_open"));
        Cycle->SetBoolField(TEXT("physical_grasp_pull_release_passed"), true);
        ++S.CompletedCycles;
        if (S.Action == 3) S.Interruptions[0].bPostCycleCompleted = true;
        if (S.Action == 5) S.Interruptions[1].bPostCycleCompleted = true;
        Event(TEXT("cycle_complete"), ActionName(S.Action));
        ++S.Action;
        if (S.Action >= 6) { Finish(FString()); return; }
        StartApproach();
        break;
    }

    case EStage::ArmInterruption:
        if (Now - S.StageStartedSeconds > 8)
        { Finish(TEXT("The grasped tools did not become stationary before transport interruption")); return; }
        if (!HasState || !Left->bGrasping) { Finish(TEXT("Native left grasp was lost before transport interruption")); return; }
        for (int32 I = 0; I < 2; ++I)
            if (TipDifferenceMm(S.HoldAnchor, Current, I) > .05 || RollDifferenceDeg(S.HoldAnchor, Current, I) > .05)
            { S.HoldAnchor = Current; S.StableSince = 0; S.StableStates = 0; }
        if (S.StableSince <= 0) S.StableSince = Now;
        if (NewState) ++S.StableStates;
        if (Now - S.StableSince < .65 || S.StableStates < 4) return;
        {
            auto& F = S.Interruptions[S.Action == 2 ? 0 : 1];
            F.Before = Current;
            F.LastBeforeResumeStateId = Current.StateId;
            F.RecoveryCountBefore = Bridge->GetRecoveryCount();
            F.TriggerSeconds = Now;
            ReleaseInputs();
            const FString Trigger = FPaths::Combine(S.ControlDirectory, F.Stem + TEXT(".trigger"));
            if (!FFileHelper::SaveStringToFile(TEXT(""), *Trigger, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            { Finish(TEXT("Unable to create the empty one-way transport interruption trigger")); return; }
            F.bTriggered = true;
            const FString PresentationFailure = SamplePresentation(F);
            if (!PresentationFailure.IsEmpty()) { Finish(PresentationFailure); return; }
            Event(TEXT("fixture_trigger"), F.Stem);
            ChangeStage(EStage::Interruption);
        }
        break;

    case EStage::Interruption:
        {
            auto& F = S.Interruptions[S.Action == 2 ? 0 : 1];
            const FString PresentationFailure = SamplePresentation(F);
            if (!PresentationFailure.IsEmpty()) { Finish(PresentationFailure); return; }
            if (Now - F.TriggerSeconds > 18)
            { Finish(FString(TEXT("Transport interruption/recovery timed out: ")) + F.Stem); return; }
            if (!F.StartedMarker.IsValid() && ReadMarker(FPaths::Combine(S.ControlDirectory, F.Stem + TEXT(".started.json")), F.StartedMarker))
            { F.StartedObservedSeconds = Now; Event(TEXT("fixture_started"), F.Stem); }
            if (!F.DoneMarker.IsValid() && ReadMarker(FPaths::Combine(S.ControlDirectory, F.Stem + TEXT(".done.json")), F.DoneMarker))
            { F.DoneObservedSeconds = Now; Event(TEXT("fixture_done"), F.Stem); }
            if (!F.StartedMarker.IsValid() && Now - F.TriggerSeconds > 6)
            { Finish(FString(TEXT("Fixture did not write a valid started marker: ")) + F.Stem); return; }

            const bool Recovering = Bridge->IsInteractionRecovering();
            if (!F.bSawRecovering && !Recovering && HasState)
            {
                // Preserve the last live held authority, rather than an actor
                // target or an extrapolated pose, as the old-frame reference.
                F.Before = Current;
                F.LastBeforeResumeStateId = Current.StateId;
            }
            if (Recovering && !F.bSawRecovering)
            {
                F.bSawRecovering = true;
                Event(TEXT("recovery_gate"), F.Stem);
            }
            if (Recovering && !F.bSawStale &&
                (!Bridge->IsConnected() || Now - S.LastNewStateSeconds >= .95 ||
                    Bridge->GetStatusText().Contains(TEXT("stale"), ESearchCase::IgnoreCase)))
            {
                F.bSawStale = true;
                F.StaleSeconds = Now;
                Event(TEXT("stale_detected"), F.Stem);
            }
            if (F.bSawStale && !F.bAttacked)
            {
                // These are deliberately hostile *ordinary* inputs while stale:
                // another preset, latched/momentary close, a finite wheel pulse,
                // and held translation/roll. The recovery guard must discard
                // them. The test only releases keys; it never clears their
                // resulting controller targets or latches on the product's behalf.
                Pulse(EKeys::Three);
                Pulse(EKeys::F);
                Pulse(EKeys::MouseScrollUp);
                Key(EKeys::SpaceBar, true);
                Key(EKeys::LeftControl, true);
                Key(EKeys::W, true);
                Key(EKeys::E, true);
                F.bAttacked = true;
                F.AttackSeconds = Now;
                Event(TEXT("stale_input_attack"), F.Stem);
            }
            if (F.bAttacked && !F.bInputsReleased && Now - F.AttackSeconds >= .25)
            {
                ReleaseInputs();
                F.bInputsReleased = true;
                F.InputsReleasedSeconds = Now;
                Event(TEXT("stale_inputs_released"), F.Stem);
            }
            if (F.bSawStale && HasState && Current.StateId > F.LastBeforeResumeStateId)
            {
                if (!F.bFirstFresh)
                {
                    F.bFirstFresh = true;
                    F.FirstFresh = Current;
                    F.FirstFreshSeconds = Now;
                    Event(TEXT("first_new_authority"), F.Stem);
                }
                F.Last = Current;
                for (int32 I = 0; I < 2; ++I)
                {
                    F.MaximumOldNewTipMm[I] = FMath::Max(F.MaximumOldNewTipMm[I], TipDifferenceMm(F.Before, Current, I));
                    F.MaximumOldNewRollDeg[I] = FMath::Max(F.MaximumOldNewRollDeg[I], RollDifferenceDeg(F.Before, Current, I));
                    if (F.MaximumOldNewTipMm[I] > TipToleranceMm + 1.e-9 ||
                        F.MaximumOldNewRollDeg[I] > RollToleranceDeg + 1.e-9)
                    {
                        Finish(FString::Printf(TEXT("%s authoritative tool %d moved across recovery: %.6f mm / %.6f deg"),
                            *F.Stem, I, F.MaximumOldNewTipMm[I], F.MaximumOldNewRollDeg[I]));
                        return;
                    }
                }
            }
            F.RecoveryCountAfter = Bridge->GetRecoveryCount();
            if (F.RecoveryCountAfter > F.RecoveryCountBefore + 1)
            { Finish(TEXT("A single configured interruption caused multiple recovery episodes")); return; }

            const bool Candidate = F.StartedMarker.IsValid() && F.DoneMarker.IsValid() && F.bSawStale &&
                F.bAttacked && F.bInputsReleased && F.bFirstFresh && HasState &&
                !Recovering && Bridge->IsHealthy() && BothOpen(Current) &&
                F.RecoveryCountAfter == F.RecoveryCountBefore + 1;
            if (!Candidate)
            {
                if (F.StableSince > 0)
                { Finish(TEXT("A recovered tool stopped remaining continuously healthy, open and input-idle")); return; }
                if (F.bFirstFresh && !Recovering && Now - F.FirstFreshSeconds > 2 && !BothOpen(Current))
                { Finish(TEXT("Recovery completed without automatically opening and clearing both tool commands")); return; }
                return;
            }
            if (F.StableSince <= 0)
            {
                F.StableSince = Now;
                F.StableStart = Current;
                F.StableStates = 0;
                Event(TEXT("continuous_open_still_started"), F.Stem);
            }
            if (NewState) ++F.StableStates;
            for (int32 I = 0; I < 2; ++I)
            {
                F.MaximumStillTipMm[I] = FMath::Max(F.MaximumStillTipMm[I], TipDifferenceMm(F.StableStart, Current, I));
                F.MaximumStillRollDeg[I] = FMath::Max(F.MaximumStillRollDeg[I], RollDifferenceDeg(F.StableStart, Current, I));
                if (F.MaximumStillTipMm[I] > TipToleranceMm + 1.e-9 || F.MaximumStillRollDeg[I] > RollToleranceDeg + 1.e-9)
                { Finish(TEXT("A recovered tool drifted beyond 0.1 mm / 0.15 degrees while no controls were held")); return; }
            }
            if (Now - F.StableSince >= StillSeconds && F.StableStates >= 8 &&
                F.PresentedFramePairs >= 8 && F.StalePresentedFramePairs > 0 && F.RecoveredPresentedFramePairs >= 8 &&
                Current.StepIndex > F.StableStart.StepIndex && Current.NativeSeconds > F.StableStart.NativeSeconds)
            {
                F.bVerified = true;
                F.CompletedSeconds = Now;
                Event(TEXT("recovery_verified"), F.Stem);
                ++S.Action;
                // The next ordinary preset, grasp, 1 mm pull and release prove
                // that the same live native process has regained real control.
                StartApproach();
            }
        }
        break;

    default:
        break;
    }
}
