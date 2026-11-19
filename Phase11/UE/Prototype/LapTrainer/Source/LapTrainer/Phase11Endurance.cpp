// Real controller input and read-only observations of one live game window.
#include "TrainingScene.h"
#include "SimulationBridge.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/SWindow.h"
#include <atomic>

namespace
{
enum ELeg { FreeOut, FreeBack, LeftReady, LeftGrip, SingleLift, RightSelect, RightReady, RightGrip,
    RightMove, LeftMove, RightRelease, LeftRelease, ClearRight, ClearLeft, CompleteCycle };
const TCHAR* LegNames[] = { TEXT("free_out"),TEXT("free_back"),TEXT("left_ready"),TEXT("left_grip"),TEXT("single_lift"),
    TEXT("right_select"),TEXT("right_ready"),TEXT("right_grip"),TEXT("right_move"),TEXT("left_move"),
    TEXT("right_release"),TEXT("left_release"),TEXT("clear_right"),TEXT("clear_left"),TEXT("complete_cycle") };
bool WriteEnduranceJson(const FString& Path,const TSharedRef<FJsonObject>& Object)
{
    FString Text;
    return FJsonSerializer::Serialize(Object,TJsonWriterFactory<>::Create(&Text))
        && FFileHelper::SaveStringToFile(Text,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
struct FJawLoad { double Count[2]{},Normal[2]{}; };
bool ReadEnduranceLoad(const TSharedPtr<FJsonObject>& Raw,FJawLoad (&Load)[2])
{
    const TArray<TSharedPtr<FJsonValue>>* Tools=nullptr;
    if(!Raw.IsValid() || !Raw->TryGetArrayField(TEXT("tools"),Tools) || Tools->Num()!=2)return false;
    for(int32 I=0;I<2;++I)
    {
        const TSharedPtr<FJsonObject>* Tool=nullptr;
        if(!(*Tools)[I]->TryGetObject(Tool))return false;
        const TArray<TSharedPtr<FJsonValue>>* Counts=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Normal=nullptr;
        if(!(*Tool)->TryGetArrayField(TEXT("inner_contacts"),Counts) || !(*Tool)->TryGetArrayField(TEXT("inner_normal_force_n"),Normal)
            || Counts->Num()!=2 || Normal->Num()!=2)return false;
        for(int32 J=0;J<2;++J)
            if(!(*Counts)[J]->TryGetNumber(Load[I].Count[J]) || !(*Normal)[J]->TryGetNumber(Load[I].Normal[J])
                || !FMath::IsFinite(Load[I].Count[J]) || !FMath::IsFinite(Load[I].Normal[J]))return false;
    }
    return true;
}
}

struct FPhase11Endurance
{
    bool Started=false,Done=false,LegEntered=false,KeyIssued=false,SwitchIssued=false;
    int32 Leg=FreeOut,Cycles=0,DualStep=1,DualDirection=1,Reset=0;
    uint64 Simulation=0,Recovery=0,Rejected=0,Unhealthy=0,Overload=0,SwitchFrame=0,LastState=0,LastPoll=0,Rows=0;
    double Created=0,StartWall=0,StartNative=0,EndWall=0,EndNative=0,LegStart=0,LastStateWall=0,LastWrite=0;
    double LastTick=0,LastPresentWall=0,PreviousNative=0,MaxStateGap=0,MaxTickGap=0,MaxPresentGap=0,ShapeMm=0;
    FVector FreeOrigin,Side,SingleOrigin,DualBase[2],OpenOrigin[2],OutwardAxis[2];
    int32 WithdrawalMm[2]{},ClearSamples=0;
    uint64 ClearState=0;
    double ClearNative=0,ClearAttemptNative=0;
    TArray<FVector> SingleVertices;
    FString Csv;
    FDelegateHandle PresentHandle;
    SWindow* Window=nullptr;
    std::atomic<uint64> Presents{0};
    uint64 PreviousPresents=0;
};

void ATrainingScene::FinishPhase11Endurance(const FString& Failure,bool bRequestExit)
{
    if(!Phase11Endurance.IsValid())return;
    auto& S=*Phase11Endurance;
    if(S.Done)return;
    S.Done=true;
    if(S.PresentHandle.IsValid() && FSlateApplication::IsInitialized())
        FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(S.PresentHandle);
    StopTestMotion();
    for(const FKey& Key:{EKeys::Two,EKeys::Three,EKeys::C,EKeys::F})SetTestKey(Key,false);
    const double Wall=S.EndWall-S.StartWall,Native=S.EndNative-S.StartNative;
    const bool Flushed=S.Csv.IsEmpty() || FFileHelper::SaveStringToFile(S.Csv,*FPaths::Combine(Phase5Directory,TEXT("endurance-polls.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append|FILEWRITE_AllowRead);
    auto R=MakeShared<FJsonObject>();
    R->SetStringField(TEXT("schema"),TEXT("endoforge.teacher.ue-free-operation.v1"));
    R->SetStringField(TEXT("failure"),Failure);
    R->SetStringField(TEXT("solver"),Bridge?Bridge->GetPhysicsSolver():FString());
    R->SetNumberField(TEXT("simulation_id"),S.Simulation);R->SetNumberField(TEXT("reset_id"),S.Reset);
    R->SetNumberField(TEXT("wall_seconds"),Wall);R->SetNumberField(TEXT("native_seconds"),Native);
    R->SetNumberField(TEXT("ratio"),Wall>0?Native/Wall:0);R->SetNumberField(TEXT("cycles"),S.Cycles);
    R->SetNumberField(TEXT("rows"),S.Rows);R->SetNumberField(TEXT("max_state_gap_s"),S.MaxStateGap);
    R->SetNumberField(TEXT("max_tick_gap_s"),S.MaxTickGap);R->SetNumberField(TEXT("max_present_gap_s"),S.MaxPresentGap);
    R->SetBoolField(TEXT("passed"),Failure.IsEmpty() && Flushed && Wall>=600. && Native>=.95*Wall && S.Cycles>=2);
    const bool Saved=WriteEnduranceJson(FPaths::Combine(Phase5Directory,TEXT("endurance-result.json")),R);
    UE_LOG(LogTemp,Display,TEXT("LAP_ENDURANCE complete=%d cycles=%d wall_s=%.6f native_s=%.6f failure=%s"),
        int(Saved && R->GetBoolField(TEXT("passed"))),S.Cycles,Wall,Native,*Failure);
    if(bRequestExit)UKismetSystemLibrary::QuitGame(this,nullptr,EQuitPreference::Quit,false);
}

void ATrainingScene::UpdatePhase11Endurance()
{
    const double Now=FPlatformTime::Seconds();
    if(!Phase11Endurance.IsValid())
    {
        Phase11Endurance=MakeShared<FPhase11Endurance,ESPMode::ThreadSafe>();
        Phase11Endurance->Created=Now;
    }
    auto& S=*Phase11Endurance;
    if(S.Done)return;
    auto Fail=[&](const TCHAR* Message){FinishPhase11Endurance(Message,true);};
    if(!bPhase9 || bPhase5Test || bPhase6Test || bPhase4Test || bPhase3Test || bVisualPreview || bPhase9RecoveryTest)
    {Fail(TEXT("Needs ordinary visible Phase9 product mode with exclusive controller input"));return;}
    if(!S.Started && Now-S.Created>120.){Fail(TEXT("Game, real instruments or viewport did not become ready"));return;}
    if(!Bridge || !bPhase6StartupReady || !bPhase5HomeAdopted)
    {if(S.Started)Fail(TEXT("Readiness lost"));return;}
    const auto& P=Bridge->GetPhase7ProgressionObservation();
    const FLapToolState* Hands[2]={Bridge->GetToolState(0),Bridge->GetToolState(1)};
    if(!Hands[0] || !Hands[1] || !P.StateId || !P.PollId || !Bridge->HasAcknowledgedReset())
    {if(S.Started)Fail(TEXT("Physical tool or reset acknowledgement lost"));return;}
    auto Open=[&](int32 I){return !Hands[I]->bGrasping && Hands[I]->JawOpenFraction>.99 && FMath::Abs(Hands[I]->ForceNewton)<1.e-6;};
    FJawLoad Loads[2];
    if(!ReadEnduranceLoad(Bridge->GetAcceptedState(),Loads)){Fail(TEXT("Missing physical jaw contact evidence"));return;}
    auto Held=[&](int32 I){return Hands[I]->bGrasping && Hands[I]->bContactForceSampleValid && Hands[I]->ForceNewton>0
        && Loads[I].Count[0]>0 && Loads[I].Count[1]>0 && Loads[I].Normal[0]>0 && Loads[I].Normal[1]>0;};
    auto Clear=[&](int32 I){return Open(I) && Hands[I]->ContactCount==0 && Loads[I].Count[0]==0 && Loads[I].Count[1]==0
        && FMath::Abs(Loads[I].Normal[0])<1.e-8 && FMath::Abs(Loads[I].Normal[1])<1.e-8;};
    if(!S.Started)
    {
        if(!Bridge->IsHealthy() || !Open(0) || !Open(1) || ActiveTool!=0 || !FSlateApplication::IsInitialized())return;
        auto* VP=GetWorld()->GetGameViewport();
        if(!VP || !VP->Viewport || !VP->GetWindow().IsValid())return;
        S.Window=VP->GetWindow().Get();
        auto Shared=Phase11Endurance;
        S.PresentHandle=FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddLambda(
            [Shared](SWindow& Window,const FTextureRHIRef&){if(&Window==Shared->Window)++Shared->Presents;});
        S.Started=true;S.LegStart=S.LastStateWall=S.LastTick=S.LastPresentWall=S.StartWall=P.WallSeconds;
        S.StartNative=S.PreviousNative=P.NativeSeconds;S.Simulation=P.SimulationId;S.Reset=Bridge->GetAcknowledgedResetId();
        S.Recovery=Bridge->GetRecoveryCount();S.Rejected=Bridge->GetRejectedStateCount();S.Unhealthy=Bridge->GetUnhealthyStateCount();
        S.Overload=Bridge->GetOverloadReleaseEvents();S.FreeOrigin=Hands[0]->ActualTipCm;
        S.Side=Camera->GetRightVector();S.Side.Z=0;S.Side.Normalize();
        S.Csv=TEXT("game_frame,wall_s,native_s,poll,state,sim,reset,queued,applied,present,cycle,leg,active,step,shape_mm");
        for(int32 I=0;I<2;++I)S.Csv+=FString::Printf(TEXT(",x%d,y%d,z%d,open%d,grip%d,force%d,contacts%da,contacts%db,normal%da,normal%db,total_contacts%d"),I,I,I,I,I,I,I,I,I,I,I);
        S.Csv+=TEXT("\n");
    }
    S.EndWall=P.WallSeconds;S.EndNative=P.NativeSeconds;
    if(!Bridge->IsHealthy() || Bridge->GetSafetyStopCount() || Bridge->IsInteractionRecovering()
        || Bridge->GetRecoveryCount()!=S.Recovery || Bridge->GetRejectedStateCount()!=S.Rejected
        || Bridge->GetUnhealthyStateCount()!=S.Unhealthy || Bridge->GetOverloadReleaseEvents()!=S.Overload
        || Bridge->IsOpeningAcknowledgementRequired() || Bridge->GetSessionMode()!=TEXT("idle")
        || bSnapshotFrozen || bResumeSnapshot || Bridge->IsFrozenResumePending() || Bridge->HasPendingSessionAction()
        || bMouseReleased || bPhase9AlignPresentation || bPhase9RequireNeutral || IsPhase6Preparing()
        || P.SimulationId!=S.Simulation || Bridge->GetAcknowledgedResetId()!=S.Reset || P.NativeSeconds<S.PreviousNative
        || P.PollId<S.LastPoll || P.StateId<S.LastState || P.WallSeconds<S.LastTick)
    {Fail(TEXT("Health, live interaction, clock, single simulation or input continuity failed"));return;}
    const uint64 Presented=S.Presents.load();
    S.MaxTickGap=FMath::Max(S.MaxTickGap,P.WallSeconds-S.LastTick);
    S.MaxStateGap=FMath::Max(S.MaxStateGap,P.WallSeconds-S.LastStateWall);
    S.MaxPresentGap=FMath::Max(S.MaxPresentGap,P.WallSeconds-S.LastPresentWall);
    if(P.NativeSeconds>S.PreviousNative)S.LastStateWall=P.WallSeconds;
    if(Presented!=S.PreviousPresents)S.LastPresentWall=P.WallSeconds;
    if(S.MaxTickGap>=1. || S.MaxStateGap>=1. || S.MaxPresentGap>=1. || Now-P.WallSeconds>=1.)
    {Fail(TEXT("One second without game polls, accepted physical progression or window presentation"));return;}
    S.LastTick=P.WallSeconds;S.LastPoll=P.PollId;S.LastState=P.StateId;S.PreviousNative=P.NativeSeconds;S.PreviousPresents=Presented;
    S.Csv+=FString::Printf(TEXT("%llu,%.9f,%.9f,%llu,%llu,%llu,%d,%llu,%llu,%llu,%d,%s,%d,%d,%.8f"),
        (unsigned long long)GFrameCounter,P.WallSeconds,P.NativeSeconds,(unsigned long long)P.PollId,(unsigned long long)P.StateId,
        (unsigned long long)P.SimulationId,S.Reset,(unsigned long long)Bridge->GetQueuedCommandSequence(),
        (unsigned long long)Bridge->GetAppliedCommandSequence(),(unsigned long long)Presented,S.Cycles,LegNames[S.Leg],ActiveTool,S.DualStep,S.ShapeMm);
    for(int32 I=0;I<2;++I)
    {
        const auto& H=*Hands[I];const auto& J=Loads[I];
        S.Csv+=FString::Printf(TEXT(",%.8f,%.8f,%.8f,%.9f,%d,%.9g,%.0f,%.0f,%.9g,%.9g,%d"),H.ActualTipCm.X,H.ActualTipCm.Y,H.ActualTipCm.Z,
            double(H.JawOpenFraction),int(H.bGrasping && H.bContactForceSampleValid),double(H.ForceNewton),J.Count[0],J.Count[1],J.Normal[0],J.Normal[1],H.ContactCount);
    }
    S.Csv+=TEXT("\n");++S.Rows;
    if(Now-S.LastWrite>=1.)
    {
        if(!FFileHelper::SaveStringToFile(S.Csv,*FPaths::Combine(Phase5Directory,TEXT("endurance-polls.csv")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append|FILEWRITE_AllowRead))
        {Fail(TEXT("Failed to flush endurance observation rows"));return;}
        S.Csv.Empty();S.LastWrite=Now;
    }
    if(Now-S.LegStart>24.){Fail(TEXT("Controller action lacked a physical acknowledgement within 24s"));return;}
    const bool First=!S.LegEntered;S.LegEntered=true;
    auto Next=[&](int32 Leg)
    {
        StopTestMotion();for(const FKey& Key:{EKeys::Two,EKeys::Three,EKeys::C,EKeys::F})SetTestKey(Key,false);
        S.Leg=Leg;S.LegEntered=false;S.LegStart=Now;S.SwitchIssued=false;S.KeyIssued=false;
    };
    auto Select=[&](int32 I)
    {
        if(S.SwitchIssued){SetTestKey(EKeys::C,false);return ActiveTool==I && GFrameCounter>S.SwitchFrame+1;}
        if(ActiveTool==I)return true;
        StopTestMotion();SetTestKey(EKeys::C,true);S.SwitchIssued=true;S.SwitchFrame=GFrameCounter;return false;
    };
    auto Pulse=[&](FKey Key){SetTestKey(Key,!S.KeyIssued);S.KeyIssued=true;};
    auto Ready=[&](int32 I){return !Phase6SampledApproachWaypoints[I].IsEmpty() && !Phase6Interaction.Tools[I].bPositionTarget
        && FVector::Distance(Hands[I]->ActualTipCm,Phase6SampledReadyTargets[I])<=.012
        && FMath::Abs(FMath::FindDeltaAngleDegrees(Hands[I]->RollDeg,Phase6ReadyRolls[I]))<=.1;};
    const bool NeedsLeft=(S.Leg>=SingleLift && S.Leg<=RightRelease) || (S.Leg==ClearRight && S.WithdrawalMm[0]==0);
    const bool NeedsRight=S.Leg==RightMove || S.Leg==LeftMove;
    if((NeedsLeft && !Held(0)) || (NeedsRight && !Held(1))){Fail(TEXT("Loaded tool lost its physical two-jaw grip"));return;}
    switch(S.Leg)
    {
    case FreeOut: if(DriveTestTo(S.FreeOrigin+S.Side*.05) && FVector::Dist(Hands[0]->ActualTipCm,S.FreeOrigin)>=.035)Next(FreeBack);break;
    case FreeBack: if(DriveTestTo(S.FreeOrigin) && FVector::Dist(Hands[0]->ActualTipCm,S.FreeOrigin)<=.012)Next(LeftReady);break;
    case LeftReady: Pulse(EKeys::Two);if(!First && Ready(0))Next(LeftGrip);break;
    case LeftGrip:
        Pulse(EKeys::F);
        if(!First && Held(0)){S.SingleOrigin=Hands[0]->ActualTipCm;TArray<int32> Faces;S.ShapeMm=0;
            if(!Bridge->GetSurface(S.SingleVertices,Faces) || S.SingleVertices.IsEmpty()){Fail(TEXT("Missing tissue at single grip"));return;}
            Next(SingleLift);}break;
    case SingleLift:
        if(DriveTestTo(S.SingleOrigin+FVector(0,0,.10)) && Hands[0]->ActualTipCm.Z-S.SingleOrigin.Z>=.085)
        {
            TArray<FVector> V;TArray<int32> Faces;
            if(!Bridge->GetSurface(V,Faces) || V.Num()!=S.SingleVertices.Num()){Fail(TEXT("Lost common tissue surface"));return;}
            for(int32 I=0;I<V.Num();++I)S.ShapeMm=FMath::Max(S.ShapeMm,10.*FVector::Distance(V[I],S.SingleVertices[I]));
            if(S.ShapeMm<.1){Fail(TEXT("Single traction lacked additional 0.1 mm material deformation"));return;} Next(RightSelect);
        }break;
    case RightSelect: if(Select(1))Next(RightReady);break;
    case RightReady: Pulse(EKeys::Three);if(!First && Ready(1))Next(RightGrip);break;
    case RightGrip:
        Pulse(EKeys::F);if(!First && Held(1)){for(int32 I=0;I<2;++I)S.DualBase[I]=Hands[I]->ActualTipCm;
            S.DualStep=1;S.DualDirection=1;Next(RightMove);}break;
    case RightMove:case LeftMove:
    {
        const int32 I=S.Leg==RightMove?1:0;
        if(!Select(I))break;
        const FVector Target=S.DualBase[I]+FVector(0,0,.02*S.DualStep);
        if(DriveTestTo(Target) && FVector::Distance(Hands[I]->ActualTipCm,Target)<=.012)
        {
            if(I==1)Next(LeftMove);
            else if(S.DualStep==0)Next(RightRelease);
            else {if(S.DualStep==5)S.DualDirection=-1;S.DualStep+=S.DualDirection;Next(RightMove);}
        }break;
    }
    case RightRelease:case LeftRelease:
    {
        const int32 I=S.Leg==RightRelease?1:0;
        if(!Select(I))break;
        Pulse(EKeys::F);
        if(Hands[I]->JawOpenFraction>.99)
        {
            S.OpenOrigin[I]=Hands[I]->ActualTipCm;
            S.OutwardAxis[I]=(Hands[I]->PivotCm-S.OpenOrigin[I]).GetSafeNormal();
            if(S.OutwardAxis[I].IsNearlyZero()){Fail(TEXT("No physical trocar axis for withdrawal"));return;}
            S.WithdrawalMm[I]=25;
            S.ClearAttemptNative=P.NativeSeconds;
            Next(I==1?ClearRight:ClearLeft);
        }
        break;
    }
    case ClearRight:case ClearLeft:
    {
        const int32 I=S.Leg==ClearRight?1:0;
        if(!Select(I))break;
        // G on the ordinary product controller retracts along the actual shaft
        // towards its trocar. The registered release exercise withdraws 25 mm.
        // Moving world Z instead caused one open jaw to press into the organ.
        const double TravelMm=10.*FVector::DotProduct(Hands[I]->ActualTipCm-S.OpenOrigin[I],S.OutwardAxis[I]);
        if(TravelMm+.02<S.WithdrawalMm[I])
        {
            SetTestKey(EKeys::LeftControl,true);SetTestKey(EKeys::G,true);break;
        }
        StopTestMotion();
        if(!Clear(I))
        {
            if(P.NativeSeconds-S.ClearAttemptNative<.25)break;
            if(S.WithdrawalMm[I]>=35){Fail(TEXT("Opened tool remained in contact after 35 mm axial withdrawal"));return;}
            S.WithdrawalMm[I]+=2;S.ClearAttemptNative=P.NativeSeconds;break;
        }
        if(I==1 && S.WithdrawalMm[0]==0){Next(LeftRelease);break;}
        if(I==1){Next(ClearLeft);break;}
        S.ClearSamples=0;S.ClearNative=P.NativeSeconds;S.ClearState=P.StateId;
        Next(CompleteCycle);break;
    }
    case CompleteCycle:
        if(!Clear(0) || !Clear(1))
        {
            const int32 I=Clear(1)?0:1;
            if(S.WithdrawalMm[I]>=35){Fail(TEXT("Axially withdrawn open instruments could not maintain zero contact and force"));return;}
            S.WithdrawalMm[I]+=2;S.ClearAttemptNative=P.NativeSeconds;
            Next(I==1?ClearRight:ClearLeft);break;
        }
        if(P.StateId!=S.ClearState){++S.ClearSamples;S.ClearState=P.StateId;}
        if(S.ClearSamples<5 || P.NativeSeconds-S.ClearNative<.20)break;
        ++S.Cycles;
        if(S.EndWall-S.StartWall>=600. && S.Cycles>=2){FinishPhase11Endurance(FString(),true);return;}
        S.WithdrawalMm[0]=S.WithdrawalMm[1]=0;
        S.FreeOrigin=Hands[0]->ActualTipCm;S.Side=-S.Side;Next(FreeOut);break;
    }
}
