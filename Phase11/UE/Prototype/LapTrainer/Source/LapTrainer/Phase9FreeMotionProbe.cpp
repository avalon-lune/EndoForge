// Opt-in acceptance bookkeeping only. All actions enter through PlayerController
// keys and the ordinary controller/bridge/native path. No pose or tissue writes.
#include "TrainingScene.h"
#include "SimulationBridge.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
    struct FFreeProbe
    {
        bool Started=false,Done=false,Healthy=true,NoReset=true,Regrasp=false,Released=false;
        int32 Stage=0,Ticks=0,Reset=0;
        uint64 Simulation=0,Poll=0;
        double Start=0,StageStart=0,PeakContact=0,PeakForce=0,PathMm=0,PullMm=0,DeformationMm=0;
        FVector Base=FVector::ZeroVector,Side=FVector::ZeroVector,Previous=FVector::ZeroVector,GripBase=FVector::ZeroVector;
        TArray<FVector> GripVertices;
        FString Buffer;
    };
    TMap<const ATrainingScene*,FFreeProbe> FreeProbes;
    bool FreeEnabled(){return FParse::Param(FCommandLine::Get(),TEXT("LapFreeMotionProbe"));}
    TSharedPtr<FJsonValue> FreeVector(const FVector& V)
    {return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z)});}
    bool FreeWrite(const FString& Path,const TSharedRef<FJsonObject>& Value)
    {FString Text;return FJsonSerializer::Serialize(Value,TJsonWriterFactory<>::Create(&Text))&&FFileHelper::SaveStringToFile(Text,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);}
}

bool ATrainingScene::UpdatePhase9FreeMotionProbe()
{
    if(!FreeEnabled()||!bPhase9||!bPhase5Test||Phase5Stage!=10||!Bridge)return false;
    auto& S=FreeProbes.FindOrAdd(this);if(S.Done)return false;
    const auto* L=Bridge->GetToolState(0);const auto* R=Bridge->GetToolState(1);
    if(!L||!R)return true;
    const double Now=FPlatformTime::Seconds();
    if(!S.Started)
    {
        if(ActiveTool!=0||L->bGrasping||R->bGrasping||L->JawOpenFraction<.99||R->JawOpenFraction<.99||Phase6Interaction.Tools[0].bPositionTarget)return true;
        S.Started=true;S.Start=S.StageStart=Now;S.Reset=Bridge->GetAcknowledgedResetId();S.Simulation=Bridge->GetSimulationId();
        S.Base=S.Previous=L->ActualTipCm;S.Side=Camera->GetRightVector();S.Side.Z=0;S.Side.Normalize();
        SetTestKey(EKeys::Two,false);
    }
    S.NoReset&=Bridge->GetAcknowledgedResetId()==S.Reset&&Bridge->GetSimulationId()==S.Simulation;
    S.Healthy&=Bridge->IsHealthy()&&Bridge->GetSafetyStopCount()==0;
    const auto& P=Bridge->GetPhase7ProgressionObservation();
    if(P.PollId!=S.Poll)
    {
        S.Poll=P.PollId;S.PathMm+=FVector::Distance(L->ActualTipCm,S.Previous)*10;S.Previous=L->ActualTipCm;
        S.PeakContact=FMath::Max(S.PeakContact,double(L->ContactCount));S.PeakForce=FMath::Max(S.PeakForce,double(L->ForceNewton));
        auto Row=MakeShared<FJsonObject>();Row->SetNumberField(TEXT("probe_stage"),S.Stage);Row->SetNumberField(TEXT("wall_s"),P.WallSeconds);
        Row->SetNumberField(TEXT("native_s"),P.NativeSeconds);Row->SetNumberField(TEXT("poll_id"),P.PollId);Row->SetNumberField(TEXT("state_id"),P.StateId);
        Row->SetNumberField(TEXT("simulation_id"),P.SimulationId);Row->SetNumberField(TEXT("reset_id"),Bridge->GetAcknowledgedResetId());
        Row->SetNumberField(TEXT("applied_seq"),Bridge->GetAppliedCommandSequence());Row->SetNumberField(TEXT("queued_seq"),Bridge->GetQueuedCommandSequence());
        Row->SetField(TEXT("actual_tip_cm"),FreeVector(L->ActualTipCm));Row->SetField(TEXT("actor_target_cm"),FreeVector(ToolTips[0]));
        const auto& Queued=Bridge->GetLastQueuedCommands();if(Queued.IsValidIndex(0))Row->SetField(TEXT("admitted_target_cm"),FreeVector(Queued[0].TipCm));
        Row->SetBoolField(TEXT("grasping"),L->bGrasping);Row->SetBoolField(TEXT("motion_blocked"),L->bMotionBlocked);
        Row->SetNumberField(TEXT("jaw_open_fraction"),L->JawOpenFraction);Row->SetNumberField(TEXT("contact_count"),L->ContactCount);
        Row->SetNumberField(TEXT("force_n"),L->ForceNewton);Row->SetNumberField(TEXT("penetration_mm"),L->PenetrationMm);
        Row->SetNumberField(TEXT("step_ms"),Bridge->GetPhysicsStepMs());Row->SetBoolField(TEXT("healthy"),S.Healthy);
        FString Text;FJsonSerializer::Serialize(Row,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));S.Buffer+=Text+TEXT("\n");
    }
    auto Next=[&](){StopTestMotion();SetTestKey(EKeys::F,false);SetTestKey(EKeys::Two,false);++S.Stage;S.Ticks=0;S.StageStart=Now;};
    const bool First=S.Ticks++==0;
    if(!S.Healthy||!S.NoReset||Now-S.Start>75||Now-S.StageStart>18)
    {FinishPhase5Test(TEXT("Free-motion InputKey probe lost health/reset continuity or finite-action progress"));return true;}
    switch(S.Stage)
    {
    case 0: if(DriveTestTo(S.Base+S.Side*.05))Next();break; // 0.5 mm side push
    case 1: if(DriveTestTo(S.Base))Next();break; // actual reverse, not target-only
    case 2:
        SetTestKey(EKeys::Two,First);
        if(!First&&Now-S.StageStart>.2&&!Phase6Interaction.Tools[0].bPositionTarget&&FVector::Distance(L->ActualTipCm,Phase6SampledReadyTargets[0])<=.012)Next();break;
    case 3:
        SetTestKey(EKeys::F,First);
        if(L->bGrasping&&L->ContactCount>0&&L->ForceNewton>0)
        {S.Regrasp=true;S.GripBase=L->ActualTipCm;TArray<int32> Faces;Bridge->GetSurface(S.GripVertices,Faces);Next();}break;
    case 4:
        if(!L->bGrasping){FinishPhase5Test(TEXT("Free-motion InputKey probe lost its physical regrasp during traction"));return true;}
        if(DriveTestTo(S.GripBase+FVector(0,0,.05)))
        {
            S.PullMm=FVector::Distance(L->ActualTipCm,S.GripBase)*10;
            TArray<FVector> V;TArray<int32> Faces;if(Bridge->GetSurface(V,Faces)&&V.Num()==S.GripVertices.Num())
                for(int32 I=0;I<V.Num();++I)S.DeformationMm=FMath::Max(S.DeformationMm,FVector::Distance(V[I],S.GripVertices[I])*10);
            Next();
        }break;
    case 5:
        SetTestKey(EKeys::F,First);
        if(!L->bGrasping&&L->JawOpenFraction>.99){S.Released=true;Next();}break;
    case 6:
        S.Done=true;FinishPhase9FreeMotionProbe();return true;
    }
    return true;
}

void ATrainingScene::FinishPhase9FreeMotionProbe(const FString& Failure)
{
    if(!FreeEnabled())return;auto* S=FreeProbes.Find(this);if(!S)return;
    auto Root=MakeShared<FJsonObject>();Root->SetStringField(TEXT("schema"),TEXT("endoforge.phase9.free-motion-input-probe.v1"));
    Root->SetStringField(TEXT("scope"),TEXT("After the original real dual release, continuous same native simulation: normal PlayerController Ctrl+direction side push 0.5 mm, reverse, public material-bound ready key, F regrasp, Ctrl+wheel 0.5 mm traction, F release. No tissue, pose, latch, command-budget or solver mutation. Native, actor and viewport endpoints are distinct."));
    auto C=MakeShared<FJsonObject>();C->SetBoolField(TEXT("complete"),S->Done);C->SetBoolField(TEXT("same_simulation_and_reset"),S->NoReset);
    C->SetBoolField(TEXT("healthy_without_safety_stop"),S->Healthy);C->SetBoolField(TEXT("physical_regrasp"),S->Regrasp);
    C->SetBoolField(TEXT("actual_path_at_least_1mm"),S->PathMm>=1);C->SetBoolField(TEXT("actual_regrasp_traction_at_least_0_35mm"),S->PullMm>=.35);
    C->SetBoolField(TEXT("additional_tissue_deformation_at_least_0_1mm"),S->DeformationMm>=.1);C->SetBoolField(TEXT("released_after_regrasp"),S->Released);
    Root->SetObjectField(TEXT("checks"),C);Root->SetBoolField(TEXT("passed"),Failure.IsEmpty()&&S->Done&&S->NoReset&&S->Healthy&&S->Regrasp&&S->Released&&S->PathMm>=1&&S->PullMm>=.35&&S->DeformationMm>=.1);
    Root->SetStringField(TEXT("failure"),Failure);Root->SetNumberField(TEXT("path_mm"),S->PathMm);Root->SetNumberField(TEXT("pull_mm"),S->PullMm);
    Root->SetNumberField(TEXT("additional_tissue_deformation_mm"),S->DeformationMm);Root->SetNumberField(TEXT("peak_force_n"),S->PeakForce);Root->SetNumberField(TEXT("peak_contacts"),S->PeakContact);
    Root->SetNumberField(TEXT("simulation_id"),S->Simulation);Root->SetNumberField(TEXT("reset_id"),S->Reset);
    if(!FreeWrite(FPaths::Combine(Phase5Directory,TEXT("free-motion-input-probe.json")),Root)||
       !FFileHelper::SaveStringToFile(S->Buffer,*FPaths::Combine(Phase5Directory,TEXT("free-motion-input-probe-polls.jsonl")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        Phase5Failures.AddUnique(TEXT("Free-motion InputKey probe evidence write failed"));
}
