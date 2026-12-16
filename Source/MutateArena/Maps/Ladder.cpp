#include "Ladder.h"
#include "Components/BoxComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "GeometryScript/MeshPrimitiveFunctions.h"
#include "Materials/MaterialInterface.h"
#include "UDynamicMesh.h"
// 引入你的 Tag 宏定义文件（如果 TAG_LADDER 定义在这里）
#include "MutateArena/MutateArena.h"
#include "MutateArena/System/GameplayTags.h" 

ALadder::ALadder()
{
	PrimaryActorTick.bCanEverTick = false;
	
	RootAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("RootAnchor"));
	SetRootComponent(RootAnchor);
	
	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(RootComponent);
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	
	LadderMesh = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("LadderMesh"));
	LadderMesh->SetupAttachment(RootComponent);
	LadderMesh->bEnableComplexCollision = true;
	LadderMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	LadderMesh->CollisionType = ECollisionTraceFlag::CTF_UseComplexAsSimple;
	
	Tags.Add(ActorTags::Ladder); 
}

void ALadder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Generate();
}

void ALadder::BeginPlay()
{
	Super::BeginPlay();
	Generate();
}

void ALadder::Generate()
{
	if (!LadderMesh) return;
	UDynamicMesh* TargetMesh = LadderMesh->GetDynamicMesh();
	if (!TargetMesh) return;

	TargetMesh->Reset();
	FGeometryScriptPrimitiveOptions PrimOptions;

	const FVector ActorScale = GetActorScale3D();
	// 抵消 Actor 缩放，避免拉伸竖杆和横杠，同时保留 TriggerBox 随 Actor 缩放
	LadderMesh->SetRelativeScale3D(FVector(1.f / ActorScale.X, 1.f / ActorScale.Y, 1.f / ActorScale.Z));

	if (LadderMaterial)
	{
		LadderMesh->SetMaterial(0, LadderMaterial);
	}

	const float TotalWidth = BaseWidth * ActorScale.Y;
	const float TotalHeight = BaseHeight * ActorScale.Z;
	const float CenterX = RailDepth * 0.5f;

	// 左竖杆
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
		TargetMesh, PrimOptions, FTransform(FVector(CenterX, RailWidth * 0.5f, 0.f)),
		RailDepth, RailWidth, TotalHeight,
		1, 1, 1
	);

	// 右竖杆
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
		TargetMesh, PrimOptions, FTransform(FVector(CenterX, TotalWidth - RailWidth * 0.5f, 0.f)),
		RailDepth, RailWidth, TotalHeight,
		1, 1, 1
	);

	// 中间横杠：按当前高度均分数量
	const float RungWidth = TotalWidth - RailWidth * 2.f;
	const int32 RungCount = FMath::RoundToInt(TotalHeight / RungSpacing);
	if (RungCount > 0)
	{
		const float ActualSpacing = TotalHeight / RungCount;
		for (int32 i = 0; i < RungCount; ++i)
		{
			const float RungZ = (i + 0.5f) * ActualSpacing - RungHeight * 0.5f;
			UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendBox(
				TargetMesh, PrimOptions, FTransform(FVector(CenterX, TotalWidth * 0.5f, RungZ)),
				RungDepth, RungWidth, RungHeight,
				1, 1, 1
			);
		}
	}

	LadderMesh->NotifyMeshUpdated();
}
