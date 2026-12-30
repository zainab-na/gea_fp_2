#include "ServiceNode.h"
#include "InputKeyEventArgs.h"
#include "Components/InputComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TimelineComponent.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Sound/SoundNodeRandom.h"
#include "Sound/SoundNodeLooping.h"
#include "Sound/SoundNodeModulator.h"
#include "EdGraph/EdGraphNode.h"
#include "NiagaraSystem.h"
#include "NiagaraScript.h"
#include "UnrealClient.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSpriteRendererProperties.h"
IMPLEMENT_MODULE(FDefaultModuleImpl,ServiceWorks)

AServiceNode::AServiceNode(){
 PrimaryActorTick.bCanEverTick=false;
 SetRootComponent(CreateDefaultSubobject<USceneComponent>("Mount"));
 Range=CreateDefaultSubobject<UBoxComponent>("Reach");
 Range->SetupAttachment(RootComponent);
 Range->SetCollisionProfileName("Trigger");
 Range->SetBoxExtent(FVector(145,155,122));
 Range->SetRelativeLocation(FVector(0,-68,-32));
 Ramp=CreateDefaultSubobject<UTimelineComponent>("SignalTimeline");
 auto Box=[this](FName Name,FVector Loc,FVector Size,const TCHAR* Finish){
  auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);
  C->SetupAttachment(RootComponent);
  C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
  C->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,Finish));
  C->SetRelativeLocation(Loc);
  C->SetRelativeScale3D(Size/100.);
  C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  C->SetGenerateOverlapEvents(false);
  return C;
 };
 const TCHAR* iron=TEXT("/Game/materials/Service/MI_Metal_Old.MI_Metal_Old");
 const TCHAR* yellow=TEXT("/Game/materials/Service/MI_Hazard.MI_Hazard");
 Box("Column",{0,23,26},{36,25,310},iron);
 Box("Housing",{0,4,0},{80,19,99},TEXT("/Game/materials/Service/MI_Metal_Rusted.MI_Metal_Rusted"));
 Box("Bezel",{0,-7,12},{68,5,42},iron);
 Display=Box("Display",{0,-10,15},{53,2,12},TEXT("/Game/materials/Service/MI_Indicator.MI_Indicator"));
 Box("SignalDivider",{16,-11.5,15},{1,1,12},iron);
 Box("StatusDivider",{21,-11.5,15},{1,1,12},iron);
 for(int i=0;i<4;i++){
  Box(*FString::Printf(TEXT("Vent%d"),i),{0,-10.2,5.-i*3.},{49,2,1},iron);
  Box(*FString::Printf(TEXT("Fastener%d"),i),{i%2?35.:-35.,-6,i<2?43.:-43.},{3.5,4,3.5},yellow);
 }
 Box("Caution",{-9,-6,43},{38,2,2.5},yellow);
 Box("Stripe",{-22,-7,-28},{8,4,25},yellow);
 Box("StripeB",{-9,-7,-28},{8,4,25},yellow);
 Stop=Box("Contact",{32,-9,-27},{5,8,17},iron);
 Striker=Box("Relay",{12,-9,-27},{9,7,11},yellow);
 Stop->SetCollisionProfileName("BlockAllDynamic");
 Stop->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
}
void AServiceNode::BeginPlay(){
 Super::BeginPlay();
 Home=Striker->GetComponentTransform();
 Striker->SetEnableGravity(false);
 Striker->SetNotifyRigidBodyCollision(true);
 Striker->OnComponentHit.AddDynamic(this,&AServiceNode::Contact);
 ScreenMID=Display->CreateDynamicMaterialInstance(0);
 Curve=NewObject<UCurveFloat>(this);
 auto& Track=Curve->FloatCurve;
 auto Start=Track.AddKey(0,0); auto End=Track.AddKey(.72f,1);
 Track.SetKeyInterpMode(Start,RCIM_Cubic); Track.SetKeyInterpMode(End,RCIM_Cubic);
 FOnTimelineFloat Update;Update.BindUFunction(this,GET_FUNCTION_NAME_CHECKED(AServiceNode,SetGlow));
 Ramp->AddInterpFloat(Curve,Update);
 Ramp->SetTimelineLength(.72f);
 SetGlow(0);
 if(auto* PC=UGameplayStatics::GetPlayerController(this,0)){
  EnableInput(PC);
  if(InputComponent) InputComponent->BindKey(EKeys::E,IE_Pressed,this,&AServiceNode::TogglePanel).bConsumeInput=false;
 }
 GetWorldTimerManager().SetTimer(StepTimer,this,&AServiceNode::SampleSteps,.055f,true);
#if WITH_EDITOR
 if(FParse::Param(FCommandLine::Get(),TEXT("ServiceCheck"))){
  auto Later=[this](float T,TFunction<void()> Fn){
   FTimerHandle Id;GetWorldTimerManager().SetTimer(Id,FTimerDelegate::CreateWeakLambda(this,[Fn](){Fn();}),T,false);
  };
  auto Key=[this](FKey K,EInputEvent Event){
   if(auto* PC=UGameplayStatics::GetPlayerController(this,0)) PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),K,Event,Event==IE_Pressed?1.f:0.f,false,FPlatformTime::Cycles64()));
  };
  Later(3.72f,[this](){if(auto* PC=UGameplayStatics::GetPlayerController(this,0))PC->SetControlRotation({0,121,0});});
  Later(5.15f,[](){FScreenshotRequest::RequestScreenshot(TEXT("ServicePanel"),false,true);});
  Later(6.4f,[this](){if(auto* PC=UGameplayStatics::GetPlayerController(this,0))PC->SetControlRotation({0,179.6f,0});});
  Later(8.f,[this](){if(auto* PC=UGameplayStatics::GetPlayerController(this,0))PC->ConsoleCommand(TEXT("stat niagara"));});
  Later(10.65f,[](){FScreenshotRequest::RequestScreenshot(TEXT("DustStats"),true,true);});
  Later(21.f,[](){FPlatformMisc::RequestExit(false);});
  Later(.59f,[](){FScreenshotRequest::RequestScreenshot(TEXT("Entry"),false,true);});
  if(FParse::Param(FCommandLine::Get(),TEXT("ServiceViews"))){
   auto View=[this](FString Mode){if(auto* PC=UGameplayStatics::GetPlayerController(this,0))PC->ConsoleCommand(Mode);};
   Later(10.9f,[View](){View(TEXT("stat niagara"));View(TEXT("viewmode shadercomplexity"));});
   Later(13.3f,[](){FScreenshotRequest::RequestScreenshot(TEXT("SurfaceCost"),false,true);});
   Later(13.5f,[View](){View(TEXT("viewmode quadoverdraw"));});
   Later(16.55f,[](){FScreenshotRequest::RequestScreenshot(TEXT("Coverage"),false,true);});
   Later(16.75f,[View](){View(TEXT("viewmode lit"));});
  }
  Later(.65f,[Key](){Key(EKeys::W,IE_Pressed);});
  Later(3.35f,[Key](){Key(EKeys::W,IE_Released);});
  for(float T:{4.f,5.4f}){
   Later(T,[Key](){Key(EKeys::E,IE_Pressed);});
   Later(T+.12f,[Key](){Key(EKeys::E,IE_Released);});
  }
  for(float T:{.55f,3.9f,4.36f,4.94f,5.76f,6.35f,10.f,13.f,15.7f,16.7f,19.8f})Later(T,[this,T](){
   if(auto* P=UGameplayStatics::GetPlayerCharacter(this,0)){
    UE_LOG(LogTemp,Display,TEXT("ServiceCheck t=%.2f at=%s reach=%d active=%d ramp=%.3f light=%.8f"),T,*P->GetActorLocation().ToString(),Nearby,Active,Level,ScreenMID?ScreenMID->K2_GetScalarParameterValue("Emissive Intensity"):0.f);
   }
  });
  Later(6.45f,[Key](){Key(EKeys::W,IE_Pressed);});
  Later(16.03f,[Key](){Key(EKeys::W,IE_Released);});
  Later(17.f,[Key](){Key(EKeys::S,IE_Pressed);});
  Later(20.f,[Key](){Key(EKeys::S,IE_Released);});
 }
#endif
 UE_LOG(LogTemp,Display,TEXT("Service online MID=%d"),ScreenMID!=nullptr);
}
void AServiceNode::NotifyActorBeginOverlap(AActor* O){
 Super::NotifyActorBeginOverlap(O);
 if(O && O==UGameplayStatics::GetPlayerPawn(this,0)){Nearby=true;SetGlow(Level);UE_LOG(LogTemp,Display,TEXT("Service in reach"));}
}
void AServiceNode::NotifyActorEndOverlap(AActor* O){
 Super::NotifyActorEndOverlap(O);
 if(O && O==UGameplayStatics::GetPlayerPawn(this,0)){Nearby=false;SetGlow(Level);}
}
void AServiceNode::SetGlow(float V){
 Level=V;
 if(!ScreenMID)return;
 ScreenMID->SetScalarParameterValue("Emissive Intensity",FMath::Lerp(Nearby?.0045f:.00065f,.046f,V));
 ScreenMID->SetVectorParameterValue("Signal Color",FMath::Lerp(FLinearColor(1,.29,.04),FLinearColor(.26,.94,.87),V));
}
void AServiceNode::TogglePanel(){
 if(!Nearby)return;
 Active=!Active;
 if(Active)Ramp->Play();else Ramp->Reverse();
 UGameplayStatics::PlaySoundAtLocation(this,Relay,GetActorLocation(),.58f);
 ResetRelay();
 Striker->SetCollisionProfileName("PhysicsActor");
 Striker->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
 Striker->SetSimulatePhysics(true);
 Striker->SetUseCCD(true);
 Striker->AddImpulse(GetActorForwardVector()*110.,NAME_None,true);
 GetWorldTimerManager().SetTimer(RelayTimer,this,&AServiceNode::ResetRelay,.36f,false);
 UE_LOG(LogTemp,Display,TEXT("Service active=%d"),Active);
}
void AServiceNode::ResetRelay(){
 Striker->SetSimulatePhysics(false);
 Striker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Striker->AttachToComponent(RootComponent,FAttachmentTransformRules::KeepWorldTransform);
 Striker->SetWorldTransform(Home,false,nullptr,ETeleportType::TeleportPhysics);
}
void AServiceNode::Contact(UPrimitiveComponent*,AActor*,UPrimitiveComponent* C,FVector J,const FHitResult& H){
 if(C==Stop && J.Size()>1){
  UGameplayStatics::PlaySoundAtLocation(this,Steel,H.ImpactPoint,FMath::Clamp(float(J.Size()*.002),.03f,.17f),1.25f);
  UE_LOG(LogTemp,Display,TEXT("Service relay impact %f"),J.Size());
 }
}
void AServiceNode::SampleSteps(){
 auto* P=UGameplayStatics::GetPlayerCharacter(this,0);
 if(!P)return;
 FVector Here=P->GetActorLocation();
 float Delta=FVector::Dist2D(Last,Here);Last=Here;
 if(Delta>100 || Delta<.5f || !P->GetCharacterMovement()->IsMovingOnGround()){Travel=0;return;}
 Travel+=Delta;if(Travel<Stride)return;
 Travel-=Stride;Stride=FMath::FRandRange(151.f,175.f);
 FCollisionQueryParams Q(SCENE_QUERY_STAT(ServiceFoot),false,P);Q.bReturnPhysicalMaterial=true;
 FHitResult H;
 if(GetWorld()->LineTraceSingleByChannel(H,Here,Here-FVector(0,0,145),ECC_Visibility,Q)){
  bool Metal=H.PhysMaterial.IsValid() && H.PhysMaterial->GetName().Contains("Steel");
  UGameplayStatics::PlaySoundAtLocation(this,Metal?Steel:Concrete,H.ImpactPoint,.42f);
  UE_LOG(LogTemp,Verbose,TEXT("Service step %s"),*GetNameSafe(H.PhysMaterial.Get()));
 }
}
AStairZone::AStairZone(){
 Zone=CreateDefaultSubobject<UBoxComponent>("Approach");
 SetRootComponent(Zone);Zone->SetBoxExtent({590,650,490});Zone->SetCollisionProfileName("Trigger");
 Motor=CreateDefaultSubobject<UAudioComponent>("Duct");
 Motor->SetupAttachment(Zone);Motor->bAutoActivate=false;
}
void AStairZone::NotifyActorBeginOverlap(AActor* O){
 Super::NotifyActorBeginOverlap(O);
 if(O && O==UGameplayStatics::GetPlayerPawn(this,0)){Motor->FadeIn(1.4f,.23f);UE_LOG(LogTemp,Display,TEXT("Stair fade in"));}
}
void AStairZone::NotifyActorEndOverlap(AActor* O){
 Super::NotifyActorEndOverlap(O);
 if(O && O==UGameplayStatics::GetPlayerPawn(this,0)){Motor->FadeOut(1.8f,0);UE_LOG(LogTemp,Display,TEXT("Stair fade out"));}
}
void AServiceNode::BuildCue(USoundCue* Cue,USoundWave* A,USoundWave* B,bool Loop){
#if WITH_EDITOR
 if(!Cue || !A || Cue->FirstNode)return;
 auto Position=[](USoundNode* N,int X,int Y){if(auto* G=N->GetGraphNode()){G->NodePosX=X;G->NodePosY=Y;}};
 auto Wave=[&](USoundWave* W,int Y){
  auto* N=Cue->ConstructSoundNode<USoundNodeWavePlayer>(USoundNodeWavePlayer::StaticClass(),false);
  N->SetSoundWave(W);N->bLooping=false;Position(N,-900,Y);return N;
 };
 USoundNode* Leaf=Wave(A,-100);
 if(B){
  auto* R=Cue->ConstructSoundNode<USoundNodeRandom>(USoundNodeRandom::StaticClass(),false);
  TArray<USoundNode*> Kids={Leaf,Wave(B,160)}; R->SetChildNodes(Kids);
  Position(R,-600,0);Leaf=R;
 }
 if(Loop){
  auto* L=Cue->ConstructSoundNode<USoundNodeLooping>(USoundNodeLooping::StaticClass(),false);
  L->bLoopIndefinitely=true;L->ChildNodes={Leaf};Position(L,-300,0);Cue->FirstNode=L;
 }else{
  auto* M=Cue->ConstructSoundNode<USoundNodeModulator>(USoundNodeModulator::StaticClass(),false);
  M->PitchMin=.93f;M->PitchMax=1.07f;M->VolumeMin=.84f;M->VolumeMax=1;
  M->ChildNodes={Leaf};Position(M,-300,0);Cue->FirstNode=M;
 }
 for(USoundNode* Node:Cue->AllNodes){
  if(auto* G=Node->GetGraphNode()){
   auto Count=[G](){int32 N=0;for(auto* Pin:G->Pins)if(Pin->Direction==EGPD_Input)++N;return N;};
   if(Count()!=Node->ChildNodes.Num())G->ReconstructNode();
   if(Count()!=Node->ChildNodes.Num()){
    UE_LOG(LogTemp,Error,TEXT("Pin mismatch %s %d %d"),*Node->GetName(),Count(),Node->ChildNodes.Num());
    Cue->FirstNode=nullptr;return;
   }
  }
 }
 Cue->LinkGraphNodesFromSoundNodes();Cue->PostEditChange();Cue->MarkPackageDirty();
#endif
}
FString AServiceNode::DustInfo(UNiagaraSystem* S){
 FString Result;
 if(S)for(auto& Handle:S->GetEmitterHandles()){
  auto* E=Handle.GetInstance().GetEmitterData();if(!E)continue;
  Result+=FString::Printf(TEXT("%s enabled=%d gpu=%d boundsMode=%d limit=%d "),*Handle.GetName().ToString(),Handle.GetIsEnabled(),E->SimTarget==ENiagaraSimTarget::GPUComputeSim,int(E->CalculateBoundsMode),E->MaxGPUParticlesSpawnPerFrame);
#if WITH_EDITOR
  TArray<UNiagaraScript*> Scripts;E->GetScripts(Scripts,false,true);
  Scripts.AddUnique(S->GetSystemSpawnScript());Scripts.AddUnique(S->GetSystemUpdateScript());
  bool Tune=IsRunningCommandlet() && FParse::Param(FCommandLine::Get(),TEXT("ServiceDustTune")) && S->GetPathName()==TEXT("/Game/particles/NS_GlowingDust.NS_GlowingDust");
  if(Tune)S->Modify();
  for(auto* Sc:Scripts){
   if(!Sc)continue;
   auto& Store=Sc->RapidIterationParameters;
   TArray<FNiagaraVariable> Vars;Store.GetParameters(Vars);
   for(auto& V:Vars){
    const FString Name=V.GetName().ToString();
    if(!Name.Contains(TEXT("Fountain.")) && !Name.Contains(TEXT("SpawnRate")))continue;
    if(Tune){
     auto Edit=[&](const FString& Id,auto Value){
      if(Name==TEXT("Constants.Fountain.")+Id && V.GetSizeInBytes()==sizeof(Value)){
       Sc->Modify();Store.SetParameterData(reinterpret_cast<const uint8*>(&Value),V,false);
      }
     };
     Edit("Drag.Drag",.64f);
     Edit("GravityForce.Gravity",FVector3f(0,0,-.85f));
     Edit("CurlNoiseForce.Noise Strength",4.5f);
     Edit("CurlNoiseForce.Noise Frequency",.031f);
     Edit("InitializeParticle.Lifetime Min",12.f);Edit("InitializeParticle.Lifetime Max",21.f);
     Edit("InitializeParticle.Uniform Sprite Size Min",.24f);Edit("InitializeParticle.Uniform Sprite Size Max",.82f);
     Edit("AddVelocity.Velocity",FVector3f(1.5f,.2f,-.75f));
     Edit("ShapeLocation001.Box Size",FVector3f(9000,2060,2000));
     Edit("SpawnRate.SpawnRate",62.f);Edit("SpawnRate.Spawn Rate",62.f);
    }
    const float* Ptr=reinterpret_cast<const float*>(Store.GetParameterData(V));
    if(!Ptr)continue;
    Result+=TEXT("\n")+Name+TEXT(" ");
    for(int32 i=0;i<V.GetSizeInBytes()/4 && i<4;i++)Result+=FString::SanitizeFloat(Ptr[i])+TEXT(" ");
   }
  }
  if(Tune){S->RequestCompile(true);S->WaitForCompilationComplete(false,false);S->MarkPackageDirty();}
#endif
  for(auto* R:E->GetRenderers())if(auto* Sprite=Cast<UNiagaraSpriteRendererProperties>(R))Result+=GetNameSafe(Sprite->Material);
 }
 return Result;
}
