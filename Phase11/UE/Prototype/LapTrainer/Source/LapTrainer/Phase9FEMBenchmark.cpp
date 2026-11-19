// Measurement-only opt-in extension of the existing PlayerController test.
// No direct native commands, tissue mutation, solver settings, or idle padding.
#include "TrainingScene.h"
#include "SimulationBridge.h"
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
    struct FFEMSegment
    {
        FString Name;
        bool bStarted=false,bDone=false,bFinishing=false;
        int32 Tool=0,Level=1,Legs=0,Polls=0,ChangedStates=0,CoordinateStep=1,Direction=1,SwitchPhase=0,SwitchTarget=-1;
        uint64 SwitchFrame=0;
        double StartedWall=0,EndedWall=0,StartedNative=0,EndedNative=0,LastProgressWall=0;
        uint64 Simulation=0,PreviousState=0,PreviousPoll=0;
        FVector Base[2]{},PreviousTip[2]{};
        double PathMm[2]{},PeakTipOffsetMm[2]{},PeakForceN[2]{};
        double AxisPathMm[2][3]{},PeakAxisOffsetMm[2][3]{};
        bool bAllRequiredGrasps=true,bAllHealthy=true;
    };
    struct FFEMState
    {
        FFEMSegment Single,Dual;
        bool bFinished=false;
        FString Buffer;
        double LastFlush=0;
        FFEMState(){Single.Name=TEXT("single_grasp_active_traction");Dual.Name=TEXT("dual_grasp_active_traction");}
    };
    TMap<const ATrainingScene*,FFEMState> States;
    TSharedPtr<FJsonValue> Vector(const FVector& V)
    {
        return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{
            MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z)});
    }
    bool Enabled()
    {return FParse::Param(FCommandLine::Get(),TEXT("LapFEMLongTraction"));}
    FString LongMode()
    {FString Mode(TEXT("both"));FParse::Value(FCommandLine::Get(),TEXT("LapFEMLongMode="),Mode);return Mode;}
    bool Flush(FFEMState& State,const FString& Directory)
    {
        if(State.Buffer.IsEmpty())return true;
        const bool Ok=FFileHelper::SaveStringToFile(State.Buffer,*FPaths::Combine(Directory,TEXT("fem-long-traction-polls.jsonl")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append|FILEWRITE_AllowRead);
        if(Ok){State.Buffer.Empty();State.LastFlush=FPlatformTime::Seconds();}
        return Ok;
    }
    TSharedRef<FJsonObject> SegmentRecord(const FFEMSegment& Segment)
    {
        auto O=MakeShared<FJsonObject>();
        O->SetStringField(TEXT("name"),Segment.Name);O->SetBoolField(TEXT("started"),Segment.bStarted);O->SetBoolField(TEXT("completed"),Segment.bDone);
        O->SetNumberField(TEXT("start_wall_s"),Segment.StartedWall);O->SetNumberField(TEXT("end_wall_s"),Segment.EndedWall);
        O->SetNumberField(TEXT("start_native_s"),Segment.StartedNative);O->SetNumberField(TEXT("end_native_s"),Segment.EndedNative);
        const double Wall=Segment.EndedWall-Segment.StartedWall,Native=Segment.EndedNative-Segment.StartedNative;
        O->SetNumberField(TEXT("wall_s"),Wall);O->SetNumberField(TEXT("native_s"),Native);O->SetNumberField(TEXT("simulation_to_wall_ratio"),Wall>0?Native/Wall:0);
        O->SetNumberField(TEXT("simulation_id"),Segment.Simulation);O->SetNumberField(TEXT("polls"),Segment.Polls);
        O->SetNumberField(TEXT("changed_states"),Segment.ChangedStates);O->SetNumberField(TEXT("completed_legs"),Segment.Legs);
        O->SetBoolField(TEXT("all_required_grasps"),Segment.bAllRequiredGrasps);O->SetBoolField(TEXT("all_healthy"),Segment.bAllHealthy);
        TArray<TSharedPtr<FJsonValue>> Paths,Offsets,Forces,Bases,AxisPaths,AxisOffsets;
        for(int32 I=0;I<2;++I)
        {
            Paths.Add(MakeShared<FJsonValueNumber>(Segment.PathMm[I]));Offsets.Add(MakeShared<FJsonValueNumber>(Segment.PeakTipOffsetMm[I]));Forces.Add(MakeShared<FJsonValueNumber>(Segment.PeakForceN[I]));
            Bases.Add(Vector(Segment.Base[I]));AxisPaths.Add(Vector(FVector(Segment.AxisPathMm[I][0],Segment.AxisPathMm[I][1],Segment.AxisPathMm[I][2])));
            AxisOffsets.Add(Vector(FVector(Segment.PeakAxisOffsetMm[I][0],Segment.PeakAxisOffsetMm[I][1],Segment.PeakAxisOffsetMm[I][2])));
        }
        O->SetArrayField(TEXT("actual_tip_path_mm"),Paths);O->SetArrayField(TEXT("peak_tip_offset_mm"),Offsets);O->SetArrayField(TEXT("peak_force_n"),Forces);
        O->SetArrayField(TEXT("baseline_tips_cm"),Bases);O->SetArrayField(TEXT("actual_tip_axis_path_mm"),AxisPaths);O->SetArrayField(TEXT("peak_abs_axis_offset_mm"),AxisOffsets);
        return O;
    }
}

bool ATrainingScene::UpdatePhase9FEMLongTraction()
{
    if(!Enabled() || !bPhase9 || !bPhase5Test)return false;
    auto& State=States.FindOrAdd(this);
    const bool Dual=Phase5Stage==7;
    if(Phase5Stage!=4 && !Dual)return false;
    const FString Mode=LongMode();
    if((Mode==TEXT("dual")&&!Dual)||(Mode==TEXT("single")&&Dual))return false;
    auto& Segment=Dual?State.Dual:State.Single;
    if(Segment.bDone)return false;
    const auto& Observation=Bridge->GetPhase7ProgressionObservation();
    const double Now=FPlatformTime::Seconds();
    if(!Segment.bStarted)
    {
        Segment.bStarted=true;Segment.Tool=Dual?1:0;
        Segment.StartedWall=Observation.WallSeconds;Segment.StartedNative=Observation.NativeSeconds;
        Segment.LastProgressWall=Now;Segment.Simulation=Observation.SimulationId;
        for(int32 I=0;I<2;++I)Segment.PreviousTip[I]=Segment.Base[I]=ActualTips[I];
        UE_LOG(LogTemp,Display,TEXT("LAP_FEM_LONG_START phase=%s wall_s=%.9f native_s=%.9f simulation=%llu"),
            *Segment.Name,Segment.StartedWall,Segment.StartedNative,static_cast<unsigned long long>(Segment.Simulation));
    }
    if(Observation.PollId!=Segment.PreviousPoll)
    {
        Segment.PreviousPoll=Observation.PollId;++Segment.Polls;
        Segment.EndedWall=Observation.WallSeconds;Segment.EndedNative=Observation.NativeSeconds;
        if(Observation.StateId!=Segment.PreviousState)
        {++Segment.ChangedStates;Segment.PreviousState=Observation.StateId;}
        auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("phase"),Segment.Name);
        Row->SetNumberField(TEXT("wall_s"),Observation.WallSeconds);Row->SetNumberField(TEXT("native_s"),Observation.NativeSeconds);
        Row->SetNumberField(TEXT("poll_id"),Observation.PollId);Row->SetNumberField(TEXT("state_id"),Observation.StateId);
        Row->SetNumberField(TEXT("simulation_id"),Observation.SimulationId);Row->SetNumberField(TEXT("active_tool"),ActiveTool);
        Row->SetNumberField(TEXT("desired_tool"),Segment.Tool);Row->SetNumberField(TEXT("coordinate_step"),Segment.CoordinateStep);
        Row->SetNumberField(TEXT("coordinate_direction"),Segment.Direction);Row->SetNumberField(TEXT("switch_phase"),Segment.SwitchPhase);
        Row->SetNumberField(TEXT("applied_command_seq"),Bridge->GetAppliedCommandSequence());
        Row->SetNumberField(TEXT("queued_command_seq"),Bridge->GetQueuedCommandSequence());
        Row->SetBoolField(TEXT("healthy"),Bridge->IsHealthy());Row->SetNumberField(TEXT("safety_stops"),Bridge->GetSafetyStopCount());
        Row->SetNumberField(TEXT("step_ms"),Bridge->GetPhysicsStepMs());
        TArray<TSharedPtr<FJsonValue>> Tools;
        for(int32 I=0;I<2;++I)
        {
            const auto* Tool=Bridge->GetToolState(I);auto T=MakeShared<FJsonObject>();
            if(!Tool){Segment.bAllHealthy=false;continue;}
            for(int32 Axis=0;Axis<3;++Axis)
            {
                Segment.AxisPathMm[I][Axis]+=FMath::Abs(ActualTips[I][Axis]-Segment.PreviousTip[I][Axis])*10;
                Segment.PeakAxisOffsetMm[I][Axis]=FMath::Max(Segment.PeakAxisOffsetMm[I][Axis],FMath::Abs(ActualTips[I][Axis]-Segment.Base[I][Axis])*10);
            }
            Segment.PathMm[I]+=FVector::Distance(ActualTips[I],Segment.PreviousTip[I])*10;
            Segment.PreviousTip[I]=ActualTips[I];
            Segment.PeakTipOffsetMm[I]=FMath::Max(Segment.PeakTipOffsetMm[I],FVector::Distance(ActualTips[I],Segment.Base[I])*10);
            Segment.PeakForceN[I]=FMath::Max(Segment.PeakForceN[I],double(FMath::Abs(Tool->ForceNewton)));
            if(I==0||Dual)Segment.bAllRequiredGrasps&=Tool->bGrasping;
            T->SetField(TEXT("tip_cm"),Vector(ActualTips[I]));T->SetBoolField(TEXT("grasping"),Tool->bGrasping);
            T->SetNumberField(TEXT("force_n"),Tool->ForceNewton);T->SetNumberField(TEXT("contact_force_n"),Tool->ContactForceNewton);
            T->SetNumberField(TEXT("contact_count"),Tool->ContactCount);T->SetNumberField(TEXT("penetration_mm"),Tool->PenetrationMm);
            T->SetBoolField(TEXT("motion_blocked"),Tool->bMotionBlocked);Tools.Add(MakeShared<FJsonValueObject>(T));
        }
        Segment.bAllHealthy&=Bridge->IsHealthy()&&Bridge->GetSafetyStopCount()==0&&Observation.SimulationId==Segment.Simulation;
        Row->SetArrayField(TEXT("tools"),Tools);FString Text;
        FJsonSerializer::Serialize(Row,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));State.Buffer+=Text+TEXT("\n");
        if(State.Buffer.Len()>64*1024 || Now-State.LastFlush>=1)
            if(!Flush(State,Phase5Directory)){FinishPhase5Test(TEXT("FEM benchmark poll trace write failed"));return true;}
    }
    if(!Segment.bAllRequiredGrasps || !Segment.bAllHealthy)
    {FinishPhase5Test(TEXT("FEM long traction lost required physical grasp or healthy simulation"));return true;}
    if(Dual)
    {
        for(int32 I=0;I<2;++I)
        {
            const FVector Delta=ActualTips[I]-Segment.Base[I];
            if(FMath::Abs(Delta.X)>.005 || FMath::Abs(Delta.Y)>.005 || Delta.Z<-.005 || Delta.Z>.105)
            {FinishPhase5Test(TEXT("FEM dual test input escaped declared 0..1 mm Z / 0.05 mm lateral envelope"));return true;}
        }
        const double RelativeZ=(ActualTips[0]-Segment.Base[0]).Z-(ActualTips[1]-Segment.Base[1]).Z;
        if(FMath::Abs(RelativeZ)>.025)
        {FinishPhase5Test(TEXT("FEM dual test input exceeded one alternating 0.2 mm coordination step"));return true;}
    }
    // PlayerController consumes these injected edges on its next input tick.
    // Send C once, release on the following tick, and wait for that release to
    // traverse the pipeline. Repressing while waiting can otherwise switch twice.
    if(Segment.SwitchPhase==1)
    {StopTestMotion();SetTestKey(EKeys::C,false);Segment.SwitchPhase=2;Segment.SwitchFrame=GFrameCounter;return true;}
    if(Segment.SwitchPhase==2)
    {
        StopTestMotion();
        if(GFrameCounter<=Segment.SwitchFrame+1)return true;
        if(ActiveTool!=Segment.SwitchTarget)
        {
            if(GFrameCounter>Segment.SwitchFrame+8)FinishPhase5Test(TEXT("FEM test C edge failed to select the intended tool"));
            return true;
        }
        Segment.SwitchPhase=0;return true;
    }
    if(ActiveTool!=Segment.Tool)
    {
        StopTestMotion();SetTestKey(EKeys::C,true);Segment.SwitchPhase=1;
        Segment.SwitchTarget=Segment.Tool;Segment.SwitchFrame=GFrameCounter;return true;
    }
    auto Complete=[&]()
    {
        Segment.bDone=true;StopTestMotion();Flush(State,Phase5Directory);
        UE_LOG(LogTemp,Display,TEXT("LAP_FEM_LONG_END phase=%s wall_s=%.9f native_s=%.9f legs=%d path_left_mm=%.9f path_right_mm=%.9f"),
            *Segment.Name,Segment.EndedWall-Segment.StartedWall,Segment.EndedNative-Segment.StartedNative,Segment.Legs,Segment.PathMm[0],Segment.PathMm[1]);
        FinishPhase9FEMLongTraction();
    };
    if(Segment.bFinishing){Complete();return true;}
    const double OffsetCm=Dual?Segment.CoordinateStep*.02:Segment.Level*.1;
    const FVector Target=Segment.Base[Segment.Tool]+FVector(0,0,OffsetCm);
    if(DriveTestTo(Target))
    {
        ++Segment.Legs;Segment.LastProgressWall=Now;
        // End only at an acknowledged, actually reached leg, never by waiting.
        if(Segment.EndedWall-Segment.StartedWall>=60 && (!Dual || (Segment.Tool==0&&Segment.CoordinateStep==0)))
        {
            // Finish dual only when both tools have actually returned to their
            // original dual-grasp baseline. Restore right selection via the
            // same acknowledged C path before the original short trial resumes.
            if(Dual){Segment.bFinishing=true;Segment.Tool=1;}
            else Complete();
            return true;
        }
        if(Dual)
        {
            if(Segment.Tool==1)Segment.Tool=0;
            else
            {
                Segment.Tool=1;
                if(Segment.CoordinateStep==5)Segment.Direction=-1;
                if(Segment.CoordinateStep==0)Segment.Direction=1;
                Segment.CoordinateStep+=Segment.Direction;
            }
        }
        else Segment.Level=3-Segment.Level;
    }
    if(Now-Segment.LastProgressWall>8)
        FinishPhase5Test(TEXT("FEM long traction failed to finish its actual finite-motion leg within 8 seconds"));
    return true;
}

void ATrainingScene::FinishPhase9FEMLongTraction(const FString& Failure)
{
    if(!Enabled())return;
    auto* State=States.Find(this);if(!State)return;
    if(!Failure.IsEmpty() && Bridge)
    {
        FFEMSegment& Segment=State->Dual.bStarted&&!State->Dual.bDone?State->Dual:State->Single;
        const auto& Observation=Bridge->GetPhase7ProgressionObservation();
        Segment.EndedWall=Observation.WallSeconds;Segment.EndedNative=Observation.NativeSeconds;
        for(int32 I=0;I<2;++I)
            if(I==0||Segment.Name.StartsWith(TEXT("dual")))
                Segment.bAllRequiredGrasps&=Bridge->GetToolState(I)&&Bridge->GetToolState(I)->bGrasping;
        Segment.bAllHealthy&=Bridge->IsHealthy()&&Bridge->GetSafetyStopCount()==0;
    }
    Flush(*State,Phase5Directory);
    auto Root=MakeShared<FJsonObject>();Root->SetStringField(TEXT("schema"),TEXT("endoforge.phase9.fem-long-traction.v1"));
    Root->SetStringField(TEXT("scope"),TEXT("Opt-in existing PlayerController Ctrl+wheel finite pulses. Run single and dual in separate fresh processes using LapFEMLongMode. Single: actual +1..+2 mm Z. Dual: alternating 0.2 mm right/left coordinated steps from the original dual-grasp baseline 0->1->0 mm, repeatedly for >=60 same-boundary wall seconds. C down/up/acknowledged selection pipeline is completed before motion. Every no-new-state poll remains in wall time. No idle padding, resets within segment, native command injection, friction changes or solver changes."));
    const FString Mode=LongMode();Root->SetStringField(TEXT("requested_mode"),Mode);
    Root->SetBoolField(TEXT("passed"),Failure.IsEmpty()&&(Mode==TEXT("dual")||State->Single.bDone)&&(Mode==TEXT("single")||State->Dual.bDone));
    Root->SetStringField(TEXT("failure"),Failure);Root->SetObjectField(TEXT("single"),SegmentRecord(State->Single));Root->SetObjectField(TEXT("dual"),SegmentRecord(State->Dual));
    FString Text;FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Text));
    if(!FFileHelper::SaveStringToFile(Text,*FPaths::Combine(Phase5Directory,TEXT("fem-long-traction.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        Phase5Failures.AddUnique(TEXT("FEM benchmark summary write failed"));
}
