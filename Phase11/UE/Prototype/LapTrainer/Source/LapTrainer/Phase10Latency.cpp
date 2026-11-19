// Opt-in observation of the ordinary scene. Never changes input, geometry or materials.
#include "TrainingScene.h"
#include "SimulationBridge.h"
#include "Async/Async.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Rendering/SlateRenderer.h"
#include "RHIGPUReadback.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/SWindow.h"
#include <atomic>

namespace
{
TSharedPtr<FJsonValue> LV(const FVector& V)
{ return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z)}); }
FString LJ(const TSharedRef<FJsonObject>& O)
{ FString S;FJsonSerializer::Serialize(O,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));return S; }

struct FPhase10MotionResponse
{
    uint64 Id=0,Command=0;
    int32 Tool=0;
    double TargetWall=0,BridgeWall=0,TargetDeltaMm=0,ActualDeltaMm=0;
    FVector Baseline=FVector::ZeroVector,Direction=FVector::ZeroVector;
};
struct FPhase10MissingRegion
{
    FString Role;
    double SelectionWall=0;
    int32 Hud=0,Outside=0,Projection=0;
};
TSharedRef<FJsonObject> EventJson(const FPhase10MotionResponse& E,const TCHAR* Status)
{
    auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("schema"),TEXT("endoforge.phase10.admitted-motion-target.v1"));O->SetStringField(TEXT("status"),Status);
    O->SetNumberField(TEXT("event_id"),E.Id);O->SetNumberField(TEXT("tool"),E.Tool);O->SetNumberField(TEXT("command_seq"),E.Command);
    O->SetNumberField(TEXT("target_queued_wall_s"),E.TargetWall);O->SetNumberField(TEXT("target_delta_mm"),E.TargetDeltaMm);
    O->SetField(TEXT("input_direction"),LV(E.Direction));O->SetField(TEXT("baseline_actual_tip_cm"),LV(E.Baseline));
    O->SetStringField(TEXT("input_origin"),TEXT("ordinary_PlayerController_admitted_target_encoded_into_transport_queue; not hardware input time"));
    O->SetBoolField(TEXT("contact_or_grasp_at_target"),true);return O;
}
struct FLatencySnapshot
{
    uint64 GameFrame=0,State=0,Step=0,Applied=0,Queued=0,Simulation=0;
    uint32 SceneFrame=0;
    uint32 RoiGeneration=0;
    double GeometryWall=0,SubmitWall=0,BridgeWall=0,TipDeltaMm=0,JawDeltaMm=0,TissueDeltaMm=0;
    FString Solver;
    bool CameraChanged=false;
    FVector Tips[2]{},Targets[2]{};
    bool Contact[2]{},Grasp[2]{},Hold[2]{};
    FIntPoint ViewportSize=FIntPoint::ZeroValue;
    TArray<FIntRect> Regions;
    TArray<FString> RegionNames;
    TArray<FVector> RegionAnchors;
    TArray<FString> RegionRoles;
    TArray<uint32> RegionGenerations;
    TArray<FPhase10MissingRegion> MissingRegions;
    TArray<FPhase10MotionResponse> Responses;
};
TSharedRef<FJsonObject> SnapshotJson(const FLatencySnapshot& S)
{
    auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("schema"),TEXT("endoforge.phase10.scene-submission.v1"));
    O->SetStringField(TEXT("physics_solver"),S.Solver);O->SetNumberField(TEXT("game_frame"),S.GameFrame);
    O->SetNumberField(TEXT("roi_generation"),S.RoiGeneration);O->SetBoolField(TEXT("camera_changed"),S.CameraChanged);
    O->SetNumberField(TEXT("scene_frame"),S.SceneFrame);O->SetNumberField(TEXT("state_id"),S.State);O->SetNumberField(TEXT("step_index"),S.Step);
    O->SetNumberField(TEXT("simulation_id"),S.Simulation);O->SetNumberField(TEXT("accepted_command_seq"),S.Applied);O->SetNumberField(TEXT("queued_command_seq"),S.Queued);
    O->SetNumberField(TEXT("bridge_accepted_wall_s"),S.BridgeWall);O->SetNumberField(TEXT("game_thread_geometry_updated_wall_s"),S.GeometryWall);
    O->SetNumberField(TEXT("scene_proxy_submission_wall_s"),S.SubmitWall);
    O->SetStringField(TEXT("submission_endpoint"),TEXT("BeginRenderViewFamily after ordinary SendAllEndOfFrameUpdates; before rendering this main-view family"));
    O->SetStringField(TEXT("clock"),TEXT("FPlatformTime::Seconds; one process QPC-derived monotonic clock"));
    TArray<TSharedPtr<FJsonValue>> Missing;
    for(const auto& R:S.MissingRegions)
    {
        auto M=MakeShared<FJsonObject>();M->SetStringField(TEXT("role"),R.Role);M->SetStringField(TEXT("reason"),TEXT("No real geometry anchor/crop clears HUD and viewport bounds"));
        M->SetNumberField(TEXT("selection_wall_s"),R.SelectionWall);M->SetNumberField(TEXT("observed_at_scene_submission_wall_s"),S.SubmitWall);
        M->SetNumberField(TEXT("hud_rejected_candidates"),R.Hud);M->SetNumberField(TEXT("outside_viewport_candidates"),R.Outside);M->SetNumberField(TEXT("projection_failures"),R.Projection);Missing.Add(MakeShared<FJsonValueObject>(M));
    }
    O->SetArrayField(TEXT("missing_regions"),Missing);
    O->SetNumberField(TEXT("tip_change_mm"),S.TipDeltaMm);O->SetNumberField(TEXT("jaw_center_change_mm"),S.JawDeltaMm);O->SetNumberField(TEXT("tissue_display_change_mm"),S.TissueDeltaMm);
    O->SetBoolField(TEXT("actual_geometry_changed"),FMath::Max3(S.TipDeltaMm,S.JawDeltaMm,S.TissueDeltaMm)>=.01);
    TArray<TSharedPtr<FJsonValue>> Tools;
    for(int32 I=0;I<2;++I)
    {
        auto T=MakeShared<FJsonObject>();T->SetNumberField(TEXT("tool"),I);T->SetField(TEXT("actual_tip_cm"),LV(S.Tips[I]));
        T->SetField(TEXT("admitted_target_cm"),LV(S.Targets[I]));T->SetBoolField(TEXT("contact"),S.Contact[I]);T->SetBoolField(TEXT("grasping"),S.Grasp[I]);
        T->SetBoolField(TEXT("hold_tip"),S.Hold[I]);Tools.Add(MakeShared<FJsonValueObject>(T));
    }
    O->SetArrayField(TEXT("tools"),Tools);TArray<TSharedPtr<FJsonValue>> Events;
    for(const auto& E:S.Responses)
    {
        auto V=MakeShared<FJsonObject>();V->SetNumberField(TEXT("event_id"),E.Id);V->SetNumberField(TEXT("tool"),E.Tool);
        V->SetNumberField(TEXT("command_seq"),E.Command);V->SetStringField(TEXT("input_origin"),TEXT("ordinary_PlayerController_admitted_target_queue; original InputKey time is separate LAP_FEM_INPUT log"));
        V->SetField(TEXT("input_direction"),LV(E.Direction));V->SetNumberField(TEXT("target_queued_wall_s"),E.TargetWall);
        V->SetNumberField(TEXT("first_bridge_changed_tip_wall_s"),E.BridgeWall);V->SetNumberField(TEXT("first_scene_proxy_submission_wall_s"),S.SubmitWall);
        V->SetNumberField(TEXT("target_delta_mm"),E.TargetDeltaMm);V->SetNumberField(TEXT("actual_tip_delta_mm"),E.ActualDeltaMm);
        V->SetNumberField(TEXT("queue_to_bridge_ms"),(E.BridgeWall-E.TargetWall)*1000);V->SetNumberField(TEXT("queue_to_scene_submission_ms"),(S.SubmitWall-E.TargetWall)*1000);
        V->SetBoolField(TEXT("contact_or_grasp_at_target"),true);V->SetBoolField(TEXT("actual_tip_changed"),true);Events.Add(MakeShared<FJsonValueObject>(V));
    }
    O->SetArrayField(TEXT("first_meaningful_motion_responses"),Events);return O;
}
bool Intersects(const FIntRect& A,const FIntRect& B)
{ return A.Min.X<B.Max.X&&A.Max.X>B.Min.X&&A.Min.Y<B.Max.Y&&A.Max.Y>B.Min.Y; }
}

struct FPhase10LatencyCapture : TSharedFromThis<FPhase10LatencyCapture,ESPMode::ThreadSafe>
{
    struct FSlot
    {
        bool Pending=false;
        uint64 Capture=0,Attempt=0,RenderFrame=0;
        double CallbackWall=0,EnqueueWall=0;
        FLatencySnapshot Snapshot;
        TArray<FIntRect> Regions;
        TArray<TUniquePtr<FRHIGPUTextureReadback>> Readers;
        FString PixelFormat;
    };
    FString Directory,Solver;
    FViewport* Viewport=nullptr;
    SWindow* Window=nullptr;
    FCriticalSection SnapshotMutex,IoMutex;
    FLatencySnapshot Latest,Rendered;
    TMap<uint32,FLatencySnapshot> Families;
    TArray<FSlot> Slots;
    TArray<FPhase10MotionResponse> PendingEvents;
    FVector PreviousTips[2]{},PreviousTargets[2]{};
    TArray<FVector> PreviousTissue,PreviousJaws;
    TArray<FIntRect> FrozenRegions;
    TArray<FString> FrozenRegionNames;
    TArray<FVector> FrozenRegionAnchors;
    TArray<FString> FrozenRegionRoles;
    TArray<uint32> FrozenRegionGenerations;
    TArray<FPhase10MissingRegion> FrozenMissingRegions;
    FIntRect PreviousGroupRects[3]{};
    FString PreviousGroupNames[3];
    uint32 GroupGenerations[3]{};
    bool GroupPresent[3]{};
    FVector2D FrozenJawPixels[2]{};
    FTransform FrozenCamera=FTransform::Identity;
    FIntPoint FrozenViewport=FIntPoint::ZeroValue;
    bool FrozenHelp=false;
    uint32 RoiGeneration=0;
    bool HasPrevious=false;
    uint64 NextEvent=0,NextCapture=0,NextAttempt=0;
    double Started=0,LastCapture=0,MaximumSeconds=180;
    std::atomic<bool> Stopping{false},Closed{false},SummaryWritten{false};
    std::atomic<int32> PendingWrites{0};
    std::atomic<uint64> Enqueued{0},ReadbackReady{0},Written{0},RingDrops{0},WriterDrops{0},IoFailures{0},StopDrops{0},UnresolvedEvents{0},HudRejected{0},NoValidRegionFrames{0};

    void MaybeSummary()
    {
        if(!Closed.load()||PendingWrites.load()!=0||SummaryWritten.exchange(true))return;
        auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("schema"),TEXT("endoforge.phase10.async-backbuffer-capture.v1"));
        O->SetStringField(TEXT("physics_solver"),Solver);O->SetBoolField(TEXT("measurement_only"),true);
        O->SetNumberField(TEXT("frames_enqueued"),Enqueued.load());O->SetNumberField(TEXT("frames_readback_ready"),ReadbackReady.load());O->SetNumberField(TEXT("frames_written"),Written.load());
        O->SetNumberField(TEXT("gpu_ring_drops"),RingDrops.load());O->SetNumberField(TEXT("writer_queue_drops"),WriterDrops.load());O->SetNumberField(TEXT("io_failures"),IoFailures.load());
        O->SetNumberField(TEXT("main_present_attempts"),NextAttempt);O->SetNumberField(TEXT("main_present_frames_without_valid_roi"),NoValidRegionFrames.load());
        O->SetNumberField(TEXT("readbacks_pending_at_stop"),StopDrops.load());O->SetNumberField(TEXT("unresolved_target_events_at_stop"),UnresolvedEvents.load());O->SetNumberField(TEXT("hud_rejected_regions"),HudRejected.load());
        O->SetNumberField(TEXT("ring_slots"),4);O->SetNumberField(TEXT("maximum_capture_frames"),24000);O->SetStringField(TEXT("capture_cadence"),TEXT("Every main-window ready-to-present callback; no CPU timestamp throttle, which would discard bunched presents"));O->SetNumberField(TEXT("roi_side_pixels_at_source_viewport"),96);
        O->SetStringField(TEXT("visual_endpoint"),TEXT("Actual main-window final backbuffer ROI pixels at Slate ready-to-present callback; callback/enqueue and later nonblocking GPU-fence-ready times are distinct. OS compositor/monitor scanout/photon time are unmeasured."));
        O->SetStringField(TEXT("scope"),TEXT("Frozen anatomy/tool ROIs exclude known HUD rectangles. No overlay marker, extra scene camera, synchronous ReadPixels, per-frame flush or GPU wait. Pixel changes alone are not input latency: pair original input/target events, meaningful changed geometry and actual pixel comparison. Missing/dropped samples remain missing."));
        const FString Text=LJ(O);if(!FFileHelper::SaveStringToFile(Text,*FPaths::Combine(Directory,TEXT("capture-summary.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))++IoFailures;
    }
    void WriteAsync(FString Row,FString File,TArray<uint8> Bytes={})
    {
        if(PendingWrites.fetch_add(1)>=16){--PendingWrites;++WriterDrops;UE_LOG(LogTemp,Warning,TEXT("LAP_LATENCY_DROP writer_queue file=%s record=%s"),*File,*Row);return;}
        auto Self=AsShared();
        Async(EAsyncExecution::ThreadPool,[Self,Row=MoveTemp(Row),File=MoveTemp(File),Bytes=MoveTemp(Bytes)]() mutable
        {
            bool Ok=true;
            {
                FScopeLock Lock(&Self->IoMutex);
                if(!Bytes.IsEmpty())Ok=FFileHelper::SaveArrayToFile(Bytes,*FPaths::Combine(Self->Directory,File));
                const FString Index=Bytes.IsEmpty()?(File.IsEmpty()?FString(TEXT("scene-submissions.jsonl")):File):FString(TEXT("backbuffer-frames.jsonl"));
                Ok=FFileHelper::SaveStringToFile(Row+TEXT("\n"),*FPaths::Combine(Self->Directory,Index),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append|FILEWRITE_AllowRead)&&Ok;
            }
            if(!Ok)++Self->IoFailures;else if(!Bytes.IsEmpty())++Self->Written;
            --Self->PendingWrites;Self->MaybeSummary();
        });
    }
    void Missing(const TCHAR* Reason,const FLatencySnapshot& S,uint64 Attempt,double Wall,uint64 Capture=MAX_uint64)
    {
        auto O=SnapshotJson(S);O->SetStringField(TEXT("schema"),TEXT("endoforge.phase10.missing-backbuffer-roi-frame.v1"));O->SetBoolField(TEXT("visual_pixels_available"),false);
        O->SetStringField(TEXT("reason"),Reason);O->SetNumberField(TEXT("capture_attempt_id"),Attempt);O->SetNumberField(TEXT("observed_missing_wall_s"),Wall);
        if(Capture!=MAX_uint64)O->SetNumberField(TEXT("capture_id"),Capture);WriteAsync(LJ(O),TEXT("backbuffer-missing.jsonl"));
    }
    void DrainReady(const TCHAR* PollSite=TEXT("main_backbuffer"))
    {
        for(auto& Slot:Slots)
        {
            if(!Slot.Pending)continue;
            bool Ready=true;for(const auto& Reader:Slot.Readers)Ready&=Reader->IsReady();if(!Ready)continue;
            const double ReadyWall=FPlatformTime::Seconds();TArray<uint8> Bytes;TArray<TSharedPtr<FJsonValue>> Regions;
            bool Valid=true;
            for(int32 I=0;I<Slot.Readers.Num();++I)
            {
                const auto& Rect=Slot.Regions[I];int32 Pitch=0,Height=0;const auto* Data=static_cast<const uint8*>(Slot.Readers[I]->Lock(Pitch,&Height));
                const int32 Offset=Bytes.Num(),RowBytes=Rect.Width()*4;
                if(!Data||Pitch<Rect.Width()||Height<Rect.Height())Valid=false;
                if(Valid)
                {
                    Bytes.AddUninitialized(RowBytes*Rect.Height());
                    for(int32 Y=0;Y<Rect.Height();++Y)FMemory::Memcpy(Bytes.GetData()+Offset+Y*RowBytes,Data+Y*Pitch*4,RowBytes);
                }
                Slot.Readers[I]->Unlock();
                auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("name"),Slot.Snapshot.RegionNames[I]);
                R->SetStringField(TEXT("role"),Slot.Snapshot.RegionRoles[I]);R->SetNumberField(TEXT("roi_generation"),Slot.Snapshot.RegionGenerations[I]);
                R->SetField(TEXT("reference_world_anchor_cm"),LV(Slot.Snapshot.RegionAnchors[I]));
                R->SetNumberField(TEXT("x"),Rect.Min.X);R->SetNumberField(TEXT("y"),Rect.Min.Y);R->SetNumberField(TEXT("width"),Rect.Width());R->SetNumberField(TEXT("height"),Rect.Height());
                R->SetNumberField(TEXT("byte_offset"),Offset);R->SetNumberField(TEXT("row_bytes"),RowBytes);R->SetBoolField(TEXT("excludes_hud"),true);Regions.Add(MakeShared<FJsonValueObject>(R));
            }
            Slot.Pending=false;++ReadbackReady;
            if(!Valid){++IoFailures;Missing(TEXT("GPU staging layout invalid"),Slot.Snapshot,Slot.Attempt,ReadyWall,Slot.Capture);continue;}
            auto O=SnapshotJson(Slot.Snapshot);O->SetStringField(TEXT("schema"),TEXT("endoforge.phase10.main-backbuffer-roi-frame.v1"));
            O->SetNumberField(TEXT("capture_id"),Slot.Capture);O->SetNumberField(TEXT("capture_attempt_id"),Slot.Attempt);O->SetNumberField(TEXT("render_frame_counter"),Slot.RenderFrame);
            O->SetNumberField(TEXT("backbuffer_ready_to_present_wall_s"),Slot.CallbackWall);O->SetNumberField(TEXT("gpu_copy_enqueued_wall_s"),Slot.EnqueueWall);
            O->SetNumberField(TEXT("gpu_readback_observed_ready_wall_s"),ReadyWall);O->SetStringField(TEXT("native_pixel_format"),Slot.PixelFormat);
            O->SetStringField(TEXT("gpu_ready_poll_site"),PollSite);
            O->SetStringField(TEXT("pixel_layout"),TEXT("native 4-byte pixels; ROIs concatenated, top-left rows tightly packed; decode using native_pixel_format"));
            O->SetArrayField(TEXT("regions"),Regions);const FString File=FString::Printf(TEXT("frames/frame-%08llu.raw"),Slot.Capture);
            O->SetStringField(TEXT("file"),File);O->SetNumberField(TEXT("bytes"),Bytes.Num());WriteAsync(LJ(O),File,MoveTemp(Bytes));
        }
    }
    void Backbuffer(SWindow& InWindow,const FTextureRHIRef& Backbuffer)
    {
        if(&InWindow!=Window||Stopping.load()||!Backbuffer.IsValid())return;
        DrainReady();const double Now=FPlatformTime::Seconds();
        if(Now-Started>MaximumSeconds||NextCapture>=24000||Rendered.SubmitWall<=0)return;
        const uint64 Attempt=NextAttempt++;
        if(Rendered.Regions.IsEmpty()){++NoValidRegionFrames;Missing(TEXT("No HUD-free visible geometry ROI"),Rendered,Attempt,Now);return;}
        if(GPixelFormats[Backbuffer->GetFormat()].BlockBytes!=4){++IoFailures;Missing(TEXT("Unsupported backbuffer pixel format"),Rendered,Attempt,Now);return;}
        if(Slots.IsEmpty())Slots.SetNum(4);
        FSlot* Free=nullptr;for(auto& Slot:Slots)if(!Slot.Pending){Free=&Slot;break;}
        if(!Free){++RingDrops;Missing(TEXT("All nonblocking GPU readback slots occupied"),Rendered,Attempt,Now);return;}
        const FIntPoint Size=Backbuffer->GetSizeXY(),SourceSize=Rendered.ViewportSize;
        if(SourceSize.X<=0||SourceSize.Y<=0)return;
        TArray<FIntRect> Rects;
        for(const auto& R:Rendered.Regions)
        {
            FIntRect Rect(FIntPoint(FMath::FloorToInt(double(R.Min.X)*Size.X/SourceSize.X),FMath::FloorToInt(double(R.Min.Y)*Size.Y/SourceSize.Y)),
                          FIntPoint(FMath::FloorToInt(double(R.Max.X)*Size.X/SourceSize.X),FMath::FloorToInt(double(R.Max.Y)*Size.Y/SourceSize.Y)));
            if(Rect.Min.X<0||Rect.Min.Y<0||Rect.Max.X>Size.X||Rect.Max.Y>Size.Y||Rect.IsEmpty()){++IoFailures;Missing(TEXT("ROI outside actual backbuffer bounds"),Rendered,Attempt,Now);return;}Rects.Add(Rect);
        }
        if(!Free->Readers.IsEmpty()&&Free->Regions!=Rects)Free->Readers.Reset();
        if(Free->Readers.IsEmpty())for(int32 I=0;I<Rects.Num();++I)Free->Readers.Add(MakeUnique<FRHIGPUTextureReadback>(FName(*FString::Printf(TEXT("Phase10Latency%d"),I))));
        Free->Snapshot=Rendered;Free->Regions=Rects;Free->Capture=NextCapture++;Free->Attempt=Attempt;Free->RenderFrame=GFrameCounterRenderThread;
        Free->CallbackWall=Now;Free->PixelFormat=GPixelFormats[Backbuffer->GetFormat()].Name;Free->Pending=true;
        auto& Cmd=FRHICommandListExecutor::GetImmediateCommandList();
        Cmd.Transition(FRHITransitionInfo(Backbuffer,ERHIAccess::Unknown,ERHIAccess::CopySrc));
        for(int32 I=0;I<Rects.Num();++I)Free->Readers[I]->EnqueueCopy(Cmd,Backbuffer,FIntVector(Rects[I].Min.X,Rects[I].Min.Y,0),0,FIntVector(Rects[I].Width(),Rects[I].Height(),1));
        Cmd.Transition(FRHITransitionInfo(Backbuffer,ERHIAccess::CopySrc,ERHIAccess::Present));
        Free->EnqueueWall=FPlatformTime::Seconds();
        LastCapture=Now;++Enqueued;
    }
};

namespace
{
class FPhase10LatencyViewExtension final : public FSceneViewExtensionBase
{
    TSharedRef<FPhase10LatencyCapture,ESPMode::ThreadSafe> State;
public:
    FPhase10LatencyViewExtension(const FAutoRegister& AutoRegister,TSharedRef<FPhase10LatencyCapture,ESPMode::ThreadSafe> InState):FSceneViewExtensionBase(AutoRegister),State(InState){}
    virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override
    { return !State->Stopping.load()&&Context.Viewport==State->Viewport; }
    virtual void BeginRenderViewFamily(FSceneViewFamily& Family) override
    {
        if(State->Stopping.load()||Family.RenderTarget!=State->Viewport)return;
        FLatencySnapshot S;
        {FScopeLock Lock(&State->SnapshotMutex);S=State->Latest;S.SubmitWall=FPlatformTime::Seconds();S.SceneFrame=Family.FrameNumber;State->Families.Add(Family.FrameNumber,S);}
        State->WriteAsync(LJ(SnapshotJson(S)),FString());
    }
    virtual void PreRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder,FSceneViewFamily& Family) override
    {
        // Poll the same hardware fences for prior frames even when a newly
        // presented frame has not yet arrived. No wait or estimated timestamp.
        if(!State->Stopping.load() && Family.RenderTarget==State->Viewport)
            State->DrainReady(TEXT("main_view_begin"));
    }
    virtual void PostRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder,FSceneViewFamily& Family) override
    {
        if(State->Stopping.load())return;
        if(Family.RenderTarget==State->Viewport)State->DrainReady(TEXT("main_view_end"));
        FScopeLock Lock(&State->SnapshotMutex);
        if(const auto* S=State->Families.Find(Family.FrameNumber)){State->Rendered=*S;State->Families.Remove(Family.FrameNumber);}
    }
};
}

void ATrainingScene::UpdatePhase10Latency()
{
    if(!bPhase9||!bPhase6StartupReady||!Bridge||!Bridge->IsHealthy()||!FParse::Param(FCommandLine::Get(),TEXT("LapLatencyTrace")))return;
    auto* Viewport=GetWorld()->GetGameViewport();auto* PC=UGameplayStatics::GetPlayerController(this,0);
    if(!Viewport||!Viewport->Viewport||!PC||!FSlateApplication::IsInitialized())return;
    if(!Phase10Latency.IsValid())
    {
        Phase10Latency=MakeShared<FPhase10LatencyCapture,ESPMode::ThreadSafe>();auto& S=*Phase10Latency;
        S.Directory=FPaths::Combine(Phase5Directory,TEXT("latency"));S.Solver=Bridge->GetPhysicsSolver();S.Viewport=Viewport->Viewport;S.Window=Viewport->GetWindow().Get();S.Started=FPlatformTime::Seconds();
        double Seconds=180;if(FParse::Value(FCommandLine::Get(),TEXT("LapLatencySeconds="),Seconds))S.MaximumSeconds=FMath::Clamp(Seconds,1.,600.);
        IFileManager::Get().MakeDirectory(*FPaths::Combine(S.Directory,TEXT("frames")),true);
        Phase10LatencyViewExtension=FSceneViewExtensions::NewExtension<FPhase10LatencyViewExtension>(Phase10Latency.ToSharedRef());
        auto Shared=Phase10Latency.ToSharedRef();Phase10LatencyBackbufferHandle=FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddLambda([Shared](SWindow& W,const FTextureRHIRef& B){Shared->Backbuffer(W,B);});
        UE_LOG(LogTemp,Display,TEXT("LAP_LATENCY enabled solver=%s directory=%s opt_in=1 async_roi_readback=1 synchronous_video_suppressed=1"),*S.Solver,*S.Directory);
    }
    auto& S=*Phase10Latency;if(S.Stopping.load())return;FLatencySnapshot N;
    N.GameFrame=GFrameCounter;N.State=Bridge->GetStateId();N.Step=Bridge->GetStepIndex();N.Applied=Bridge->GetAppliedCommandSequence();N.Queued=Bridge->GetQueuedCommandSequence();N.Simulation=Bridge->GetSimulationId();
    N.GeometryWall=FPlatformTime::Seconds();N.BridgeWall=Bridge->GetLastAcceptedStateWallSeconds();N.Solver=Bridge->GetPhysicsSolver();N.ViewportSize=Viewport->Viewport->GetSizeXY();
    const auto& Commands=Bridge->GetLastQueuedCommands();TArray<FVector> JawCenters;
    for(int32 I=0;I<2;++I)
    {
        const auto* T=Bridge->GetToolState(I);if(!T||!Commands.IsValidIndex(I))return;
        N.Tips[I]=ActualTips[I];N.Targets[I]=Commands[I].TipCm;N.Contact[I]=T->ContactCount>0;N.Grasp[I]=T->bGrasping;N.Hold[I]=Commands[I].bHoldTip;
        if(S.HasPrevious)
        {
            N.TipDeltaMm=FMath::Max(N.TipDeltaMm,FVector::Distance(N.Tips[I],S.PreviousTips[I])*10);
            const FVector TargetDelta=N.Targets[I]-S.PreviousTargets[I];const double Mm=TargetDelta.Size()*10;
            if(!N.Hold[I]&&Mm>=.01&&(N.Contact[I]||N.Grasp[I]))
            {
                FPhase10MotionResponse E;E.Id=++S.NextEvent;E.Command=N.Queued;E.Tool=I;E.TargetWall=Bridge->GetLastQueuedCommandWallSeconds();E.Baseline=N.Tips[I];E.Direction=TargetDelta.GetSafeNormal();E.TargetDeltaMm=Mm;
                S.PendingEvents.Add(E);
                UE_LOG(LogTemp,Display,TEXT("LAP_LATENCY_TARGET event=%llu command=%llu tool=%d time_s=%.9f target_delta_mm=%.6f direction=%.9f,%.9f,%.9f contact_or_grasp=1"),E.Id,E.Command,E.Tool,E.TargetWall,E.TargetDeltaMm,E.Direction.X,E.Direction.Y,E.Direction.Z);
                S.WriteAsync(LJ(EventJson(E,TEXT("queued"))),TEXT("target-events.jsonl"));
            }
        }
        for(int32 J=0;J<2;++J)if(ToolJaws.IsValidIndex(I*2+J))JawCenters.Add(ToolJaws[I*2+J]->GetComponentLocation());
    }
    if(S.PreviousJaws.Num()==JawCenters.Num())for(int32 I=0;I<JawCenters.Num();++I)N.JawDeltaMm=FMath::Max(N.JawDeltaMm,FVector::Distance(JawCenters[I],S.PreviousJaws[I])*10);
    if(S.PreviousTissue.Num()==TissueRenderData.Positions.Num())for(int32 I=0;I<TissueRenderData.Positions.Num();++I)N.TissueDeltaMm=FMath::Max(N.TissueDeltaMm,FVector::Distance(TissueRenderData.Positions[I],S.PreviousTissue[I])*10);
    for(int32 I=S.PendingEvents.Num()-1;I>=0;--I)
    {
        auto E=S.PendingEvents[I];E.ActualDeltaMm=FVector::Distance(N.Tips[E.Tool],E.Baseline)*10;
        if(N.Applied>=E.Command&&E.ActualDeltaMm>=.01)
        {E.BridgeWall=N.BridgeWall;N.Responses.Add(E);S.PendingEvents.RemoveAt(I);}
        else if(N.GeometryWall-E.TargetWall>2||S.PendingEvents.Num()>512)
        {++S.UnresolvedEvents;S.WriteAsync(LJ(EventJson(E,TEXT("no_changed_tip_with_ack_within_2s_or_pending_limit"))),TEXT("unresolved-target-events.jsonl"));S.PendingEvents.RemoveAt(I);}
    }
    if(!S.FrozenRegions.IsEmpty())
    {
        const bool CameraChanged=!Camera->GetComponentTransform().Equals(S.FrozenCamera,.00001)||N.ViewportSize!=S.FrozenViewport;
        bool Reanchor=CameraChanged||bShowHelp!=S.FrozenHelp;
        if(JawCenters.Num()==4)for(int32 I=0;I<2;++I)
        {
            FVector2D Pixel;if(!PC->ProjectWorldLocationToScreen((JawCenters[I*2]+JawCenters[I*2+1])*.5,Pixel))Reanchor=true;
            else if(FMath::Abs(Pixel.X-S.FrozenJawPixels[I].X)>24||FMath::Abs(Pixel.Y-S.FrozenJawPixels[I].Y)>24)Reanchor=true;
        }
        if(Reanchor){S.FrozenRegions.Reset();N.CameraChanged=CameraChanged;}
    }
    if(S.FrozenRegions.IsEmpty()&&JawCenters.Num()==4)
    {
        const float U=FMath::Clamp(N.ViewportSize.X/1440.f,.7f,1.6f),M=25*U;const int32 H=static_cast<int32>((bShowHelp?190:61)*U);
        const FIntRect Hud[]={FIntRect(M,M,M+430*U,M+160*U),FIntRect(N.ViewportSize.X-M-290*U,M,N.ViewportSize.X-M,M+240*U),FIntRect(M,N.ViewportSize.Y-M-H,M+940*U,N.ViewportSize.Y-M)};
        struct FCandidate{FString Name;FVector World;};
        TArray<FIntRect> Regions;TArray<FString> Names,Roles;TArray<FVector> Anchors;TArray<uint32> Generations;TArray<FPhase10MissingRegion> Missing;
        auto Select=[&](int32 Group,const TCHAR* RegionRole,const TArray<FCandidate>& Candidates)
        {
            FPhase10MissingRegion Miss;Miss.Role=RegionRole;Miss.SelectionWall=N.GeometryWall;
            for(const int32 Half:{48,32,16})for(const auto& C:Candidates)
            {
                FVector2D Pixel;if(!PC->ProjectWorldLocationToScreen(C.World,Pixel)){++Miss.Projection;continue;}
                    FIntRect R(FMath::RoundToInt(Pixel.X)-Half,FMath::RoundToInt(Pixel.Y)-Half,FMath::RoundToInt(Pixel.X)+Half,FMath::RoundToInt(Pixel.Y)+Half);
                    if(R.Min.X<0||R.Min.Y<0||R.Max.X>N.ViewportSize.X||R.Max.Y>N.ViewportSize.Y){++Miss.Outside;continue;}
                    bool Valid=true;for(const auto& Box:Hud)if(Intersects(R,Box)){Valid=false;++S.HudRejected;++Miss.Hud;}
                    if(!Valid)continue;
                    if(!S.GroupPresent[Group]||S.PreviousGroupRects[Group]!=R||S.PreviousGroupNames[Group]!=C.Name||N.CameraChanged)++S.GroupGenerations[Group];
                    S.GroupPresent[Group]=true;S.PreviousGroupRects[Group]=R;S.PreviousGroupNames[Group]=C.Name;
                    Regions.Add(R);Names.Add(C.Name);Roles.Add(RegionRole);Generations.Add(S.GroupGenerations[Group]);Anchors.Add(C.World);return;
            }
            S.GroupPresent[Group]=false;Missing.Add(Miss);
        };
        for(int32 I=0;I<2;++I)
        {
            const FString Side=I==0?TEXT("left_"):TEXT("right_");const FVector Jaw=(JawCenters[I*2]+JawCenters[I*2+1])*.5;
            const FVector Joint=HeadRoots[I]->GetComponentLocation();const FVector Axis=(GetPivot(I)-ActualTips[I]).GetSafeNormal();
            Select(I,I==0?TEXT("left_tool"):TEXT("right_tool"),{{Side+TEXT("jaw"),Jaw},{Side+TEXT("distal_tip"),ActualTips[I]},{Side+TEXT("tool_joint"),Joint},
                    {Side+TEXT("tool_collar"),Collars[I]->GetComponentLocation()},{Side+TEXT("tool_shaft"),Joint+Axis*.6}});
            PC->ProjectWorldLocationToScreen(Jaw,S.FrozenJawPixels[I]);
        }
        if(!TissueRenderData.Positions.IsEmpty())
        {
            FVector Center=FVector::ZeroVector;int32 Extremes[]={0,0,0,0};const FVector Right=Camera->GetRightVector(),Up=Camera->GetUpVector();
            for(int32 I=0;I<TissueRenderData.Positions.Num();++I)
            {
                const FVector P=TissueRenderData.Positions[I];Center+=P;
                if(FVector::DotProduct(P,Right)<FVector::DotProduct(TissueRenderData.Positions[Extremes[0]],Right))Extremes[0]=I;
                if(FVector::DotProduct(P,Right)>FVector::DotProduct(TissueRenderData.Positions[Extremes[1]],Right))Extremes[1]=I;
                if(FVector::DotProduct(P,Up)>FVector::DotProduct(TissueRenderData.Positions[Extremes[2]],Up))Extremes[2]=I;
                if(FVector::DotProduct(P,Up)<FVector::DotProduct(TissueRenderData.Positions[Extremes[3]],Up))Extremes[3]=I;
            }
            Center/=TissueRenderData.Positions.Num();const FTransform Transform=TissueMesh->GetComponentTransform();
            Select(2,TEXT("tissue"),{{TEXT("tissue_left_silhouette"),Transform.TransformPosition(TissueRenderData.Positions[Extremes[0]])},
                    {TEXT("tissue_right_silhouette"),Transform.TransformPosition(TissueRenderData.Positions[Extremes[1]])},
                    {TEXT("tissue_upper_silhouette"),Transform.TransformPosition(TissueRenderData.Positions[Extremes[2]])},
                    {TEXT("tissue_lower_silhouette"),Transform.TransformPosition(TissueRenderData.Positions[Extremes[3]])},
                    {TEXT("tissue_center"),Transform.TransformPosition(Center)}});
        }
        S.FrozenMissingRegions=Missing;
        if(!Regions.IsEmpty()){S.FrozenRegions=Regions;S.FrozenRegionNames=Names;S.FrozenRegionAnchors=Anchors;S.FrozenRegionRoles=Roles;S.FrozenRegionGenerations=Generations;S.FrozenCamera=Camera->GetComponentTransform();S.FrozenViewport=N.ViewportSize;S.FrozenHelp=bShowHelp;++S.RoiGeneration;}
    }
    N.Regions=S.FrozenRegions;
    N.RegionNames=S.FrozenRegionNames;N.RegionAnchors=S.FrozenRegionAnchors;
    N.RegionRoles=S.FrozenRegionRoles;N.RegionGenerations=S.FrozenRegionGenerations;N.MissingRegions=S.FrozenMissingRegions;
    N.RoiGeneration=S.RoiGeneration;
    for(int32 I=0;I<2;++I){S.PreviousTips[I]=N.Tips[I];S.PreviousTargets[I]=N.Targets[I];}
    S.PreviousJaws=MoveTemp(JawCenters);S.PreviousTissue=TissueRenderData.Positions;S.HasPrevious=true;
    {FScopeLock Lock(&S.SnapshotMutex);S.Latest=MoveTemp(N);}
}

void ATrainingScene::StopPhase10Latency()
{
    if(!Phase10Latency.IsValid())return;auto Shared=Phase10Latency.ToSharedRef();Shared->Stopping=true;
    if(FSlateApplication::IsInitialized())FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(Phase10LatencyBackbufferHandle);
    Phase10LatencyBackbufferHandle.Reset();Phase10LatencyViewExtension.Reset();
    Shared->UnresolvedEvents+=Shared->PendingEvents.Num();
    for(const auto& E:Shared->PendingEvents)Shared->WriteAsync(LJ(EventJson(E,TEXT("capture_stopped_before_changed_tip_response"))),TEXT("unresolved-target-events.jsonl"));
    Shared->PendingEvents.Reset();
    ENQUEUE_RENDER_COMMAND(Phase10LatencyStop)([Shared](FRHICommandListImmediate& Cmd)
    {
        Shared->DrainReady(TEXT("capture_stop"));for(const auto& Slot:Shared->Slots)if(Slot.Pending){++Shared->StopDrops;Shared->Missing(TEXT("GPU readback still pending at capture stop"),Slot.Snapshot,Slot.Attempt,FPlatformTime::Seconds(),Slot.Capture);}
        Shared->Slots.Reset();Shared->Closed=true;Shared->MaybeSummary();
    });
    Phase10Latency.Reset();
}
