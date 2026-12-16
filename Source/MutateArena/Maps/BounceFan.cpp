#include "BounceFan.h"

#include "MetaSoundSource.h"
#include "Components/DynamicMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GeometryScript/MeshBooleanFunctions.h"
#include "GeometryScript/MeshPrimitiveFunctions.h"
#include "Materials/MaterialInterface.h"
#include "UDynamicMesh.h"
#include "Components/CapsuleComponent.h"
#include "Components/ArrowComponent.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"

ABounceFan::ABounceFan()
{
    PrimaryActorTick.bCanEverTick = true;

    DefaultRootComp = CreateDefaultSubobject<USceneComponent>(TEXT("DefaultRootComp"));
    RootComponent = DefaultRootComp;

    FanMesh = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("FanMesh"));
    FanMesh->SetupAttachment(RootComponent);
    FanMesh->bEnableComplexCollision = true;
    FanMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    FanMesh->CollisionType = ECollisionTraceFlag::CTF_UseComplexAsSimple;

    FanBladeMesh = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("FanBladeMesh"));
    FanBladeMesh->SetupAttachment(RootComponent);
    FanBladeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    LaunchDirectionArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("LaunchDirectionArrow"));
    LaunchDirectionArrow->SetupAttachment(RootComponent);
    LaunchDirectionArrow->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
    LaunchDirectionArrow->SetRelativeLocation(FVector(0.f, 0.f, 10.f));
    LaunchDirectionArrow->ArrowColor = FColor::Cyan;
    
    NS_Wind = CreateDefaultSubobject<UNiagaraComponent>(TEXT("NS_Wind"));
    NS_Wind->SetupAttachment(LaunchDirectionArrow);

    TriggerCapsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("TriggerCapsule"));
    TriggerCapsule->SetupAttachment(RootComponent);
    
    // 初始化循环音效组件
    FanLoopAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("FanLoopAudioComp"));
    FanLoopAudioComp->SetupAttachment(RootComponent);
    // 禁用自动激活，我们可以在资源加载好之后手动播放
    FanLoopAudioComp->bAutoActivate = false;
}

void ABounceFan::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Generate();
}

void ABounceFan::BeginPlay()
{
    Super::BeginPlay();

    Generate();
    
    SetReplicateMovement(true);

    TriggerCapsule->OnComponentBeginOverlap.AddDynamic(this, &ABounceFan::OnOverlapBegin);
    
   
    if (FanLoopSound)
    {
        FanLoopAudioComp->SetSound(FanLoopSound);
        FanLoopAudioComp->Play();
    }
}

void ABounceFan::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (FanBladeMesh && BladeSpinSpeed != 0.f)
    {
        FanBladeMesh->AddLocalRotation(FRotator(0.f, BladeSpinSpeed * DeltaTime, 0.f));
    }
}

void ABounceFan::Generate()
{
    if (!FanMesh || !FanBladeMesh) return;
    UDynamicMesh* FrameMesh = FanMesh->GetDynamicMesh();
    UDynamicMesh* BladeMesh = FanBladeMesh->GetDynamicMesh();
    if (!FrameMesh || !BladeMesh) return;

    if (FrameMaterial) FanMesh->SetMaterial(0, FrameMaterial);
    if (BladeMaterial) FanBladeMesh->SetMaterial(0, BladeMaterial);

    FGeometryScriptPrimitiveOptions PrimOptions;
    FGeometryScriptMeshBooleanOptions BoolOptions;
    BoolOptions.bFillHoles = true;

    const float InnerRadius = OuterRadius - FrameThickness;

    // 1. 生成外框圆环外壳与顶/底米字形防护支架
    FrameMesh->Reset();

    UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendCylinder(
        FrameMesh, PrimOptions, FTransform::Identity,
        OuterRadius, Height, RadialSteps, 1, true
    );

    UDynamicMesh* ToolMesh = NewObject<UDynamicMesh>();
    const float SafeOverlap = 5.f;
    UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendCylinder(
        ToolMesh, PrimOptions, FTransform(FVector(0.f, 0.f, -SafeOverlap)),
        InnerRadius, Height + SafeOverlap * 2.f, RadialSteps, 1, true
    );

    UGeometryScriptLibrary_MeshBooleanFunctions::ApplyMeshBoolean(
        FrameMesh, FTransform::Identity, ToolMesh, FTransform::Identity,
        EGeometryScriptBooleanOperation::Subtract, BoolOptions
    );
    ToolMesh->ConditionalBeginDestroy();

    // 两端嵌入外环壁内避免缝隙，底部微内缩避免与中心柱底面共面闪烁
    const float BarLength = OuterRadius * 2.f - FrameThickness;
    const float BottomZ = 0.5f;
    const float TopZ = Height - GrilleBarHeight;

    for (int32 i = 0; i < 4; ++i)
    {
        const FRotator BarRot(0.f, 45.f * i, 0.f);
        UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
            FrameMesh, PrimOptions, FTransform(BarRot, FVector(0.f, 0.f, BottomZ)),
            BarLength, GrilleBarWidth, GrilleBarHeight, 1, 1, 1
        );
        UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
            FrameMesh, PrimOptions, FTransform(BarRot, FVector(0.f, 0.f, TopZ)),
            BarLength, GrilleBarWidth, GrilleBarHeight, 1, 1, 1
        );
    }

    FanMesh->NotifyMeshUpdated();

    // 2. 生成中心轴与倾斜扇叶
    BladeMesh->Reset();

    // 中心柱略高于顶部米字支架以盖住交叉中心
    const float HubHeight = Height + 1.f;
    UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendCylinder(
        BladeMesh, PrimOptions, FTransform::Identity,
        HubRadius, HubHeight, RadialSteps, 1, true
    );

    const float BladeStartR = HubRadius * 0.7f;
    const float BladeEndR = InnerRadius - 3.f;
    const float BladeLength = BladeEndR - BladeStartR;
    const float BladeMidR = (BladeStartR + BladeEndR) * 0.5f;

    if (BladeCount > 0)
    {
        for (int32 i = 0; i < BladeCount; ++i)
        {
            const float YawDeg = (360.f / BladeCount) * i;
            // AppendBox 默认 Z 从 0 开始，先归中再绕径向 X 轴倾斜，最后旋转到对应扇叶角度并抬到风扇中层
            const FTransform CenterZ(FVector(0.f, 0.f, -BladeThickness * 0.5f));
            const FTransform PitchAndOffset(FRotator(0.f, 0.f, BladePitchAngle), FVector(BladeMidR, 0.f, 0.f));
            const FTransform YawAndHeight(FRotator(0.f, YawDeg, 0.f), FVector(0.f, 0.f, Height * 0.5f));
            const FTransform BladeTransform = CenterZ * PitchAndOffset * YawAndHeight;

            UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
                BladeMesh, PrimOptions, BladeTransform,
                BladeLength, BladeWidth, BladeThickness, 1, 1, 1
            );
        }
    }

    FanBladeMesh->NotifyMeshUpdated();
}

void ABounceFan::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    if (OtherActor && OtherActor != this)
    {
        if (ACharacter* OverlappedCharacter = Cast<ACharacter>(OtherActor))
        {
            if (OverlappedCharacter->IsLocallyControlled() || HasAuthority())
            {
                FVector LaunchDirection = LaunchDirectionArrow->GetForwardVector();
                FVector FinalLaunchVelocity = LaunchDirection * LaunchSpeed;
                OverlappedCharacter->LaunchCharacter(FinalLaunchVelocity, bXYOverride, bZOverride);
            }
        }
    }
}
