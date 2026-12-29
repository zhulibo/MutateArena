#include "VoxelSmokeVolume.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "RenderingThread.h"
#include "RHI.h"
#include "RHICommandList.h"
#include "TextureResource.h"
#include "UObject/ConstructorHelpers.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistryComponent.h"

TArray<TWeakObjectPtr<AVoxelSmokeVolume>> AVoxelSmokeVolume::ActiveSmokeVolumes;

namespace VoxelSmokeInternal
{
	struct FDijkstraNode
	{
		int32 Index = 0;
		float Dist = 0.f;

		bool operator<(const FDijkstraNode& Other) const
		{
			return Dist < Other.Dist;
		}
	};

	// 与坐标 + 种子绑定的确定性哈希 [0.90, 1.12]，保证监听房主与客机扩散形状严格一致
	float DeterministicJitter(int32 Seed, int32 X, int32 Y, int32 Z)
	{
		uint32 H = static_cast<uint32>(Seed) * 747796405u + static_cast<uint32>(X) * 2891336453u
			+ static_cast<uint32>(Y) * 1181783497u + static_cast<uint32>(Z) * 3266489917u;
		H = ((H >> ((H >> 28u) + 4u)) ^ H) * 277803737u;
		H = (H >> 22u) ^ H;
		const float Alpha = static_cast<float>(H & 0xFFFFu) / 65535.f;
		return FMath::Lerp(0.90f, 1.12f, Alpha);
	}

	bool RayIntersectAABB(const FVector& RayOrigin, const FVector& RayDir, const FVector& BoxMin, const FVector& BoxMax, float& OutTNear, float& OutTFar)
	{
		FVector TMin(-BIG_NUMBER);
		FVector TMax(BIG_NUMBER);

		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const float Dir = RayDir[Axis];
			if (FMath::Abs(Dir) < 1e-6f)
			{
				if (RayOrigin[Axis] < BoxMin[Axis] || RayOrigin[Axis] > BoxMax[Axis])
				{
					return false;
				}
			}
			else
			{
				const float InvD = 1.f / Dir;
				float T0 = (BoxMin[Axis] - RayOrigin[Axis]) * InvD;
				float T1 = (BoxMax[Axis] - RayOrigin[Axis]) * InvD;
				if (T0 > T1) Swap(T0, T1);
				TMin[Axis] = T0;
				TMax[Axis] = T1;
			}
		}

		OutTNear = FMath::Max3(TMin.X, TMin.Y, TMin.Z);
		OutTFar = FMath::Min3(TMax.X, TMax.Y, TMax.Z);
		return OutTFar >= OutTNear;
	}
}

AVoxelSmokeVolume::AVoxelSmokeVolume()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	// 化学交互盒：贴合激活体素 AABB，不阻挡 ECC_Visibility（视线遮挡改由体素精确查询）
	BoundsVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("BoundsVolume"));
	BoundsVolume->SetupAttachment(SceneRoot);
	BoundsVolume->SetUsingAbsoluteScale(true);
	BoundsVolume->SetCollisionObjectType(ECC::Chemistry);
	BoundsVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoundsVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoundsVolume->SetCollisionResponseToChannel(ECC::Chemistry, ECR_Overlap);
	BoundsVolume->SetCollisionResponseToChannel(ECC::Projectile, ECR_Overlap);
	BoundsVolume->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	BoundsVolume->SetGenerateOverlapEvents(true);
	BoundsVolume->SetBoxExtent(FVector(100.f));

	// Raymarching 代理盒（关闭碰撞与阴影）
	RenderProxyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RenderProxyMesh"));
	RenderProxyMesh->SetupAttachment(SceneRoot);
	RenderProxyMesh->SetUsingAbsoluteScale(true);
	RenderProxyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RenderProxyMesh->SetGenerateOverlapEvents(false);
	RenderProxyMesh->SetCastShadow(false);
	// 首帧纹理清零并完成初始上传后再开启可见性，彻底消除脏显存闪屏
	RenderProxyMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshFinder.Succeeded())
	{
		RenderProxyMesh->SetStaticMesh(CubeMeshFinder.Object);
	}

	ChemistryComp = CreateDefaultSubobject<UChemistryComponent>(TEXT("ChemistryComp"));
	ChemistryComp->ElementTags.AddTag(TAG_CHEM_ELEMENT_SMOKE);
}

void AVoxelSmokeVolume::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ThisClass, Duration, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ThisClass, SpawnServerTime, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ThisClass, RandomSeed, COND_InitialOnly);
}

void AVoxelSmokeVolume::InitSmokeParams(float InDuration, float InSpawnServerTime, int32 InRandomSeed)
{
	if (InDuration > 0.f)
	{
		Duration = InDuration;
	}
	SpawnServerTime = InSpawnServerTime;
	RandomSeed = InRandomSeed;
}

void AVoxelSmokeVolume::BeginPlay()
{
	Super::BeginPlay();

	ActiveSmokeVolumes.AddUnique(this);

	EffectiveDuration = Duration;
	LocalStartTime = GetWorld()->GetTimeSeconds();
	GridSizeWorld = FVector(GridDim.X, GridDim.Y, GridDim.Z) * VoxelSize;
	GridMinWorld = GetActorLocation() - FVector(GridDim.X * 0.5f, GridDim.Y * 0.5f, GridDim.Z * VerticalOriginRatio) * VoxelSize;

	const int32 TotalVoxels = GridDim.X * GridDim.Y * GridDim.Z;
	BlockedState.Init(0, TotalVoxels);
	ArrivalTime.Init(BIG_NUMBER, TotalVoxels);
	BaseTargetDensity.Init(0.f, TotalVoxels);
	CurrentDensity.Init(0.f, TotalVoxels);
	CarveAmount.Init(0.f, TotalVoxels);
	CarveHealRate.Init(0.5f, TotalVoxels);

	BuildExpansionField();
	CreateDensityAtlas();

	if (SmokeMaterial && RenderProxyMesh)
	{
		SmokeMID = UMaterialInstanceDynamic::Create(SmokeMaterial, this);
		if (SmokeMID)
		{
			SmokeMID->SetTextureParameterValue(FName("DensityAtlas"), DensityAtlas);
			SmokeMID->SetVectorParameterValue(FName("GridMin"), FLinearColor(GridMinWorld.X, GridMinWorld.Y, GridMinWorld.Z, 0.f));
			SmokeMID->SetVectorParameterValue(FName("GridSize"), FLinearColor(GridSizeWorld.X, GridSizeWorld.Y, GridSizeWorld.Z, 0.f));
			SmokeMID->SetVectorParameterValue(FName("GridDim"), FLinearColor(static_cast<float>(GridDim.X), static_cast<float>(GridDim.Y), static_cast<float>(GridDim.Z), 0.f));
			SmokeMID->SetVectorParameterValue(FName("AtlasTiles"), FLinearColor(static_cast<float>(AtlasTiles.X), static_cast<float>(AtlasTiles.Y), 0.f, 0.f));
			const FVector SunDir = FindSunDirection();
			SmokeMID->SetVectorParameterValue(FName("LightDir"), FLinearColor(SunDir.X, SunDir.Y, SunDir.Z, 0.f));
			SmokeMID->SetVectorParameterValue(FName("SmokeColor"), SmokeColor);
			SmokeMID->SetScalarParameterValue(FName("NoiseScale"), NoiseScale);
			SmokeMID->SetScalarParameterValue(FName("DensityMul"), DensityMul);
			RenderProxyMesh->SetMaterial(0, SmokeMID);
		}
	}
	else
	{
		// 未配置 Raymarching 材质时自动开启调试体素绘制，便于直接验证扩散/不穿墙/挖洞
		bDebugDrawVoxels = true;
		if (RenderProxyMesh)
		{
			RenderProxyMesh->SetVisibility(false);
		}
	}

	if (ChemistryComp)
	{
		ChemistryComp->BindVolume(BoundsVolume);
		ChemistryComp->OnReaction.AddDynamic(this, &ThisClass::OnChemistryReaction);
		ChemistryComp->EvaluateCurrentOverlaps();
	}

	if (HasAuthority())
	{
		SetLifeSpan(Duration + 0.5f);
	}

	// 按当前已流逝时间立即计算并同步上传首帧密度，然后再显示代理网格（兼容 JIP 快进且零脏帧闪屏）
	UpdateVoxels(0.f, GetElapsedTime());
	UploadDensityAtlas();
	bDensityDirty = false;
	if (SmokeMaterial && RenderProxyMesh)
	{
		RenderProxyMesh->SetVisibility(true);
	}
	bIsInitialized = true;
}

void AVoxelSmokeVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActiveSmokeVolumes.RemoveSingleSwap(this);
	Super::EndPlay(EndPlayReason);
}

void AVoxelSmokeVolume::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsInitialized) return;

	const float Elapsed = GetElapsedTime();
	UpdateVoxels(DeltaTime, Elapsed);

	// 展开阶段周期性评估重叠，让蔓延到达火堆时立刻触发精准灭火
	if (HasAuthority() && ChemistryComp && Elapsed <= ExpandDuration + 0.4f && Elapsed >= NextExpandOverlapEvalTime)
	{
		NextExpandOverlapEvalTime = Elapsed + 0.2f;
		ChemistryComp->EvaluateCurrentOverlaps();
	}

	if (bDensityDirty)
	{
		UploadDensityAtlas();
		bDensityDirty = false;
	}

	if (bDebugDrawVoxels && GetWorld())
	{
		const FVector HalfExtent(VoxelSize * 0.45f);
		for (const int32 Index : ActiveVoxelIndices)
		{
			const float Density = GetEffectiveDensityAtIndex(Index);
			if (Density <= 0.12f) continue;

			const int32 Z = Index / (GridDim.X * GridDim.Y);
			const int32 Rem = Index % (GridDim.X * GridDim.Y);
			const int32 Y = Rem / GridDim.X;
			const int32 X = Rem % GridDim.X;
			const FVector Center = VoxelCoordToWorldCenter(X, Y, Z);
			const FColor DebugCol = FLinearColor::LerpUsingHSV(FLinearColor(0.25f, 0.25f, 0.28f), SmokeColor, Density).ToFColor(true);
			DrawDebugBox(GetWorld(), Center, HalfExtent * Density, DebugCol, false, -1.f, 0, 1.5f);
		}
	}
}

FVector AVoxelSmokeVolume::VoxelCoordToWorldCenter(int32 X, int32 Y, int32 Z) const
{
	return GridMinWorld + FVector((X + 0.5f) * VoxelSize, (Y + 0.5f) * VoxelSize, (Z + 0.5f) * VoxelSize);
}

FIntVector AVoxelSmokeVolume::WorldPosToVoxelCoord(const FVector& WorldPos) const
{
	const FVector Local = (WorldPos - GridMinWorld) / VoxelSize;
	return FIntVector(
		FMath::Clamp(FMath::FloorToInt(Local.X), 0, GridDim.X - 1),
		FMath::Clamp(FMath::FloorToInt(Local.Y), 0, GridDim.Y - 1),
		FMath::Clamp(FMath::FloorToInt(Local.Z), 0, GridDim.Z - 1)
	);
}

bool AVoxelSmokeVolume::IsVoxelBlocked(int32 X, int32 Y, int32 Z)
{
	if (!IsValidCoord(X, Y, Z)) return true;

	const int32 Index = GetVoxelIndex(X, Y, Z);
	if (BlockedState[Index] != 0)
	{
		return BlockedState[Index] == 2;
	}

	// 懒检测静态几何障碍（不检测 Pawn/Dynamic，仅用 WorldStatic 保证联机确定性）
	const FVector Center = VoxelCoordToWorldCenter(X, Y, Z);
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	if (GetOwner())
	{
		QueryParams.AddIgnoredActor(GetOwner());
	}
	const FCollisionObjectQueryParams ObjParams(ECC_WorldStatic);
	// 水平方向保持严格防穿墙，垂直方向收窄检测盒并略微上移，避免贴地那一层体素被地面误判为实心
	const FVector TestCenter = Center + FVector(0.f, 0.f, VoxelSize * 0.15f);
	const FCollisionShape BoxShape = FCollisionShape::MakeBox(FVector(VoxelSize * 0.42f, VoxelSize * 0.42f, VoxelSize * 0.20f));

	const bool bBlocked = GetWorld()->OverlapAnyTestByObjectType(TestCenter, FQuat::Identity, ObjParams, BoxShape, QueryParams);
	BlockedState[Index] = bBlocked ? 2 : 1;
	return bBlocked;
}

void AVoxelSmokeVolume::BuildExpansionField()
{
	ActiveVoxelIndices.Reset();
	if (!GetWorld()) return;

	auto IsInteriorCoord = [this](int32 X, int32 Y, int32 Z) -> bool
	{
		return X > 0 && X < GridDim.X - 1 && Y > 0 && Y < GridDim.Y - 1 && Z > 0 && Z < GridDim.Z - 1;
	};

	FIntVector SeedCoord = WorldPosToVoxelCoord(GetActorLocation());
	if (GridDim.X >= 3 && GridDim.Y >= 3 && GridDim.Z >= 3)
	{
		SeedCoord.X = FMath::Clamp(SeedCoord.X, 1, GridDim.X - 2);
		SeedCoord.Y = FMath::Clamp(SeedCoord.Y, 1, GridDim.Y - 2);
		SeedCoord.Z = FMath::Clamp(SeedCoord.Z, 1, GridDim.Z - 2);
	}
	if (IsVoxelBlocked(SeedCoord.X, SeedCoord.Y, SeedCoord.Z))
	{
		// 起烟点贴墙或嵌在地面里时，向周围 26 邻域寻找最近的空体素作为种子
		bool bFoundOpen = false;
		for (int32 Radius = 1; Radius <= 2 && !bFoundOpen; ++Radius)
		{
			for (int32 dz = 0; dz <= Radius && !bFoundOpen; ++dz)
			{
				for (int32 dy = -Radius; dy <= Radius && !bFoundOpen; ++dy)
				{
					for (int32 dx = -Radius; dx <= Radius && !bFoundOpen; ++dx)
					{
						if (dx == 0 && dy == 0 && dz == 0) continue;
						const int32 nx = SeedCoord.X + dx;
						const int32 ny = SeedCoord.Y + dy;
						const int32 nz = SeedCoord.Z + dz;
						if (IsInteriorCoord(nx, ny, nz) && !IsVoxelBlocked(nx, ny, nz))
						{
							SeedCoord = FIntVector(nx, ny, nz);
							bFoundOpen = true;
						}
					}
				}
			}
		}
	}

	const int32 TotalVoxels = GridDim.X * GridDim.Y * GridDim.Z;
	TArray<float> BestDist;
	BestDist.Init(BIG_NUMBER, TotalVoxels);
	TArray<uint8> Visited;
	Visited.Init(0, TotalVoxels);

	TArray<VoxelSmokeInternal::FDijkstraNode> OpenHeap;
	const int32 SeedIdx = GetVoxelIndex(SeedCoord.X, SeedCoord.Y, SeedCoord.Z);
	BestDist[SeedIdx] = 0.f;
	OpenHeap.HeapPush({SeedIdx, 0.f});

	float MaxCost = 0.001f;
	FVector TightMin(BIG_NUMBER);
	FVector TightMax(-BIG_NUMBER);

	while (OpenHeap.Num() > 0 && ActiveVoxelIndices.Num() < MaxVoxelBudget)
	{
		VoxelSmokeInternal::FDijkstraNode Current;
		OpenHeap.HeapPop(Current, EAllowShrinking::No);

		if (Visited[Current.Index]) continue;
		Visited[Current.Index] = 1;

		const int32 CZ = Current.Index / (GridDim.X * GridDim.Y);
		const int32 Rem = Current.Index % (GridDim.X * GridDim.Y);
		const int32 CY = Rem / GridDim.X;
		const int32 CX = Rem % GridDim.X;

		ActiveVoxelIndices.Add(Current.Index);
		MaxCost = FMath::Max(MaxCost, Current.Dist);

		const FVector VoxelCenter = VoxelCoordToWorldCenter(CX, CY, CZ);
		TightMin = TightMin.ComponentMin(VoxelCenter - FVector(VoxelSize * 0.5f));
		TightMax = TightMax.ComponentMax(VoxelCenter + FVector(VoxelSize * 0.5f));

		for (int32 dz = -1; dz <= 1; ++dz)
		{
			for (int32 dy = -1; dy <= 1; ++dy)
			{
				for (int32 dx = -1; dx <= 1; ++dx)
				{
					if (dx == 0 && dy == 0 && dz == 0) continue;
					const int32 NX = CX + dx;
					const int32 NY = CY + dy;
					const int32 NZ = CZ + dz;
					// 禁止激活最外圈 1 格边界，确保网格外表面恒为零密度安全壳
					if (!IsInteriorCoord(NX, NY, NZ)) continue;

					const int32 NIdx = GetVoxelIndex(NX, NY, NZ);
					if (Visited[NIdx] || IsVoxelBlocked(NX, NY, NZ)) continue;

					// 欧氏步长 * 重力偏置（下淌快、上升慢） * 确定性随机扰动
					const float Euclid = FMath::Sqrt(static_cast<float>(dx * dx + dy * dy + dz * dz));
					const float GravityBias = (dz < 0) ? DownwardCostMultiplier : ((dz > 0) ? UpwardCostMultiplier : 1.0f);
					const float Jitter = VoxelSmokeInternal::DeterministicJitter(RandomSeed, NX, NY, NZ);
					const float NewDist = Current.Dist + Euclid * GravityBias * Jitter;

					if (NewDist < BestDist[NIdx])
					{
						BestDist[NIdx] = NewDist;
						OpenHeap.HeapPush({NIdx, NewDist});
					}
				}
			}
		}
	}

	// 计算每个激活体素的到达时间与基础目标密度
	for (const int32 Index : ActiveVoxelIndices)
	{
		const float NormDist = FMath::Clamp(BestDist[Index] / MaxCost, 0.f, 1.f);
		ArrivalTime[Index] = NormDist * ExpandDuration;
		BaseTargetDensity[Index] = FMath::Clamp(1.0f - FMath::Pow(NormDist, 2.2f) * 0.35f, 0.55f, 1.0f);
	}

	// 外扩 1 格余量给边缘 FBM 侵蚀噪声，避免渲染硬切边
	if (ActiveVoxelIndices.Num() > 0)
	{
		const FVector PaddedMin = (TightMin - FVector(VoxelSize)).ComponentMax(GridMinWorld);
		const FVector PaddedMax = (TightMax + FVector(VoxelSize)).ComponentMin(GridMinWorld + GridSizeWorld);
		const FVector BoxCenter = (PaddedMin + PaddedMax) * 0.5f;
		const FVector BoxExtent = (PaddedMax - PaddedMin) * 0.5f;

		if (BoundsVolume)
		{
			BoundsVolume->SetWorldLocation(BoxCenter);
			BoundsVolume->SetBoxExtent(BoxExtent);
		}
		if (RenderProxyMesh)
		{
			RenderProxyMesh->SetWorldLocation(BoxCenter);
			// /Engine/BasicShapes/Cube 边长 100cm
			RenderProxyMesh->SetWorldScale3D((BoxExtent * 2.f) / 100.f);
		}
	}
}

void AVoxelSmokeVolume::CreateDensityAtlas()
{
	AtlasWidth = GridDim.X * AtlasTiles.X;
	AtlasHeight = GridDim.Y * AtlasTiles.Y;
	DensityPixels.Init(0, AtlasWidth * AtlasHeight);

	DensityAtlas = UTexture2D::CreateTransient(AtlasWidth, AtlasHeight, PF_G8);
	if (DensityAtlas)
	{
		DensityAtlas->SRGB = false;
		DensityAtlas->Filter = TF_Bilinear;
		DensityAtlas->AddressX = TA_Clamp;
		DensityAtlas->AddressY = TA_Clamp;
		DensityAtlas->MipGenSettings = TMGS_NoMipmaps;
		DensityAtlas->NeverStream = true;

		// 显存初始清零，避免 CreateTransient 未初始化脏数据导致首帧随机烟雾闪屏
		if (FTexturePlatformData* PlatformData = DensityAtlas->GetPlatformData())
		{
			if (PlatformData->Mips.Num() > 0)
			{
				void* MipData = PlatformData->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
				if (MipData)
				{
					FMemory::Memzero(MipData, AtlasWidth * AtlasHeight);
				}
				PlatformData->Mips[0].BulkData.Unlock();
			}
		}

		DensityAtlas->UpdateResource();
	}
}

void AVoxelSmokeVolume::UploadDensityAtlas()
{
	if (!DensityAtlas || DensityPixels.Num() != AtlasWidth * AtlasHeight) return;

	FTextureResource* TextureResource = DensityAtlas->GetResource();
	if (!TextureResource) return;

	const uint32 Width = static_cast<uint32>(AtlasWidth);
	const uint32 Height = static_cast<uint32>(AtlasHeight);
	TArray<uint8> CopyPixels = DensityPixels;

	ENQUEUE_RENDER_COMMAND(UpdateVoxelSmokeAtlas)(
		[TextureResource, Width, Height, CopyPixels = MoveTemp(CopyPixels)](FRHICommandListImmediate& RHICmdList)
		{
			if (TextureResource && TextureResource->TextureRHI.IsValid())
			{
				const FUpdateTextureRegion2D Region(0, 0, 0, 0, Width, Height);
				RHICmdList.UpdateTexture2D(TextureResource->TextureRHI, 0, Region, Width, CopyPixels.GetData());
			}
		}
	);
}

void AVoxelSmokeVolume::UpdateVoxels(float DeltaTime, float ElapsedTime)
{
	const float FadeStart = FMath::Max(0.f, EffectiveDuration - FadeOutDuration);
	float GlobalFade = 1.f;
	if (ElapsedTime > FadeStart)
	{
		GlobalFade = FMath::Clamp(1.f - (ElapsedTime - FadeStart) / FMath::Max(0.1f, FadeOutDuration), 0.f, 1.f);
	}

	bool bAnyChanged = false;
	const int32 PlaneSize = GridDim.X * GridDim.Y;

	for (const int32 Index : ActiveVoxelIndices)
	{
		// 随时间平滑愈合挖洞（子弹洞 ~1.1s 闭合，手雷洞 ~3.5s 回填）
		if (CarveAmount[Index] > 0.f && DeltaTime > 0.f)
		{
			CarveAmount[Index] = FMath::Max(0.f, CarveAmount[Index] - CarveHealRate[Index] * DeltaTime);
			bAnyChanged = true;
		}

		float Desired = 0.f;
		if (ElapsedTime >= ArrivalTime[Index])
		{
			const float LocalGrow = FMath::Clamp((ElapsedTime - ArrivalTime[Index]) / 0.35f, 0.f, 1.f);
			Desired = BaseTargetDensity[Index] * LocalGrow * GlobalFade;
		}

		if (!FMath::IsNearlyEqual(CurrentDensity[Index], Desired, 0.004f))
		{
			CurrentDensity[Index] = Desired;
			bAnyChanged = true;
		}

		const float FinalD = FMath::Clamp(CurrentDensity[Index] - CarveAmount[Index], 0.f, 1.f);
		const uint8 PixelVal = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FinalD * 255.f), 0, 255));

		const int32 Z = Index / PlaneSize;
		const int32 Rem = Index % PlaneSize;
		const int32 Y = Rem / GridDim.X;
		const int32 X = Rem % GridDim.X;

		const int32 TileX = Z % AtlasTiles.X;
		const int32 TileY = Z / AtlasTiles.X;
		const int32 AtlasX = TileX * GridDim.X + X;
		const int32 AtlasY = TileY * GridDim.Y + Y;
		const int32 PixelIdx = AtlasY * AtlasWidth + AtlasX;

		if (DensityPixels[PixelIdx] != PixelVal)
		{
			DensityPixels[PixelIdx] = PixelVal;
			bAnyChanged = true;
		}
	}

	if (bAnyChanged)
	{
		bDensityDirty = true;
	}
}

void AVoxelSmokeVolume::OnChemistryReaction(const FChemistryReactionContext& Context)
{
	if (Context.ReactionTag.MatchesTag(TAG_CHEM_REACTION_DISPERSE))
	{
		if (HasAuthority())
		{
			const float CarveRadius = Context.Radius > 0.f ? Context.Radius * BlastCarveRadiusScale : 300.f;
			MulticastCarveSphere(Context.Origin, CarveRadius, 1.0f, BlastCarveHealRate);

			// 剩余寿命较短且在烟雾核心爆炸时，提前加速消散
			const float Remaining = EffectiveDuration - GetElapsedTime();
			const float DistSq = FVector::DistSquared(Context.Origin, GetActorLocation());
			if (Remaining < BlastEarlyDissipateRemainingTime && DistSq < FMath::Square(BlastEarlyDissipateCoreRadius))
			{
				EffectiveDuration = FMath::Min(EffectiveDuration, GetElapsedTime() + 1.2f);
				SetLifeSpan(1.4f);
			}
		}
		return;
	}

	if (Context.ReactionTag.MatchesTag(TAG_CHEM_REACTION_PIERCE))
	{
		const float HoleRadius = Context.Radius > 0.f ? FMath::Max(BulletHoleMinRadius, Context.Radius * BulletHoleRadiusMultiplier) : BulletHoleMinRadius;
		CarveRay(Context.Origin, Context.Direction, HoleRadius, 1.0f, BulletCarveHealRate);
	}
}

void AVoxelSmokeVolume::MulticastCarveSphere_Implementation(const FVector& WorldCenter, float Radius, float Strength, float HealRate)
{
	CarveSphereInternal(WorldCenter, Radius, Strength, HealRate);
}

void AVoxelSmokeVolume::CarveSphereInternal(const FVector& WorldCenter, float Radius, float Strength, float HealRate)
{
	if (Radius <= 0.f) return;

	const float RadiusSq = Radius * Radius;
	const int32 PlaneSize = GridDim.X * GridDim.Y;

	for (const int32 Index : ActiveVoxelIndices)
	{
		const int32 Z = Index / PlaneSize;
		const int32 Rem = Index % PlaneSize;
		const int32 Y = Rem / GridDim.X;
		const int32 X = Rem % GridDim.X;

		const FVector Center = VoxelCoordToWorldCenter(X, Y, Z);
		const float DistSq = FVector::DistSquared(Center, WorldCenter);
		if (DistSq > RadiusSq) continue;

		const float Falloff = 1.f - FMath::Clamp(FMath::Sqrt(DistSq) / Radius, 0.f, 1.f) * 0.35f;
		CarveAmount[Index] = FMath::Max(CarveAmount[Index], FMath::Clamp(Strength * Falloff, 0.f, 1.f));
		CarveHealRate[Index] = FMath::Min(CarveHealRate[Index], HealRate);
		bDensityDirty = true;
	}
}

void AVoxelSmokeVolume::CarveRay(const FVector& Origin, const FVector& Direction, float HoleRadius, float Strength, float HealRate)
{
	const FVector Dir = Direction.GetSafeNormal();
	if (Dir.IsNearlyZero()) return;

	float TNear = 0.f;
	float TFar = 0.f;
	if (!VoxelSmokeInternal::RayIntersectAABB(Origin, Dir, GridMinWorld, GridMinWorld + GridSizeWorld, TNear, TFar))
	{
		return;
	}

	const float TStart = FMath::Max(0.f, TNear);
	const float TEnd = TFar;
	if (TEnd <= TStart) return;

	const float Step = VoxelSize * 0.5f;
	const int32 HoleCellRadius = FMath::CeilToInt(HoleRadius / VoxelSize);
	const float HoleRadiusSq = HoleRadius * HoleRadius;

	for (float T = TStart; T <= TEnd; T += Step)
	{
		const FVector Pos = Origin + Dir * T;
		const FIntVector Coord = WorldPosToVoxelCoord(Pos);
		const int32 CheckIdx = GetVoxelIndex(Coord.X, Coord.Y, Coord.Z);

		// 撞到实心墙立刻停止，不会隔墙把墙后烟雾打洞
		if (BlockedState[CheckIdx] == 2)
		{
			break;
		}

		for (int32 dz = -HoleCellRadius; dz <= HoleCellRadius; ++dz)
		{
			for (int32 dy = -HoleCellRadius; dy <= HoleCellRadius; ++dy)
			{
				for (int32 dx = -HoleCellRadius; dx <= HoleCellRadius; ++dx)
				{
					const int32 NX = Coord.X + dx;
					const int32 NY = Coord.Y + dy;
					const int32 NZ = Coord.Z + dz;
					if (!IsValidCoord(NX, NY, NZ)) continue;

					const int32 NIdx = GetVoxelIndex(NX, NY, NZ);
					if (BaseTargetDensity[NIdx] <= 0.f) continue;

					const float DistSq = FVector::DistSquared(VoxelCoordToWorldCenter(NX, NY, NZ), Pos);
					if (DistSq > HoleRadiusSq) continue;

					CarveAmount[NIdx] = FMath::Max(CarveAmount[NIdx], Strength);
					CarveHealRate[NIdx] = HealRate;
					bDensityDirty = true;
				}
			}
		}
	}
}

float AVoxelSmokeVolume::GetEffectiveDensityAtIndex(int32 Index) const
{
	return FMath::Clamp(CurrentDensity[Index] - CarveAmount[Index], 0.f, 1.f);
}

float AVoxelSmokeVolume::SampleDensityAtWorldPoint(const FVector& WorldPos) const
{
	const FVector Local = (WorldPos - GridMinWorld) / VoxelSize - FVector(0.5f);
	if (Local.X < -0.5f || Local.Y < -0.5f || Local.Z < -0.5f
		|| Local.X > GridDim.X - 0.5f || Local.Y > GridDim.Y - 0.5f || Local.Z > GridDim.Z - 0.5f)
	{
		return 0.f;
	}

	const int32 X0 = FMath::Clamp(FMath::FloorToInt(Local.X), 0, GridDim.X - 1);
	const int32 Y0 = FMath::Clamp(FMath::FloorToInt(Local.Y), 0, GridDim.Y - 1);
	const int32 Z0 = FMath::Clamp(FMath::FloorToInt(Local.Z), 0, GridDim.Z - 1);
	const int32 X1 = FMath::Min(X0 + 1, GridDim.X - 1);
	const int32 Y1 = FMath::Min(Y0 + 1, GridDim.Y - 1);
	const int32 Z1 = FMath::Min(Z0 + 1, GridDim.Z - 1);

	const float FX = FMath::Clamp(Local.X - X0, 0.f, 1.f);
	const float FY = FMath::Clamp(Local.Y - Y0, 0.f, 1.f);
	const float FZ = FMath::Clamp(Local.Z - Z0, 0.f, 1.f);

	const float D000 = GetEffectiveDensityAtIndex(GetVoxelIndex(X0, Y0, Z0));
	const float D100 = GetEffectiveDensityAtIndex(GetVoxelIndex(X1, Y0, Z0));
	const float D010 = GetEffectiveDensityAtIndex(GetVoxelIndex(X0, Y1, Z0));
	const float D110 = GetEffectiveDensityAtIndex(GetVoxelIndex(X1, Y1, Z0));
	const float D001 = GetEffectiveDensityAtIndex(GetVoxelIndex(X0, Y0, Z1));
	const float D101 = GetEffectiveDensityAtIndex(GetVoxelIndex(X1, Y0, Z1));
	const float D011 = GetEffectiveDensityAtIndex(GetVoxelIndex(X0, Y1, Z1));
	const float D111 = GetEffectiveDensityAtIndex(GetVoxelIndex(X1, Y1, Z1));

	const float DX00 = FMath::Lerp(D000, D100, FX);
	const float DX10 = FMath::Lerp(D010, D110, FX);
	const float DX01 = FMath::Lerp(D001, D101, FX);
	const float DX11 = FMath::Lerp(D011, D111, FX);

	return FMath::Lerp(FMath::Lerp(DX00, DX10, FY), FMath::Lerp(DX01, DX11, FY), FZ);
}

bool AVoxelSmokeVolume::IsWorldPointInSmoke(const FVector& WorldPos, float DensityThreshold) const
{
	return SampleDensityAtWorldPoint(WorldPos) >= DensityThreshold;
}

bool AVoxelSmokeVolume::IsLineBlockedBySmoke(const UWorld* World, const FVector& Start, const FVector& End, float OpticalDepthThreshold)
{
	if (!World || ActiveSmokeVolumes.Num() == 0) return false;

	const FVector Delta = End - Start;
	const float LineLen = Delta.Size();
	if (LineLen < KINDA_SMALL_NUMBER) return false;
	const FVector RayDir = Delta / LineLen;

	float AccumOpticalDepth = 0.f;
	constexpr float StepDist = 30.f;

	for (const TWeakObjectPtr<AVoxelSmokeVolume>& WeakSmoke : ActiveSmokeVolumes)
	{
		const AVoxelSmokeVolume* Smoke = WeakSmoke.Get();
		if (!Smoke || Smoke->GetWorld() != World || !Smoke->bIsInitialized) continue;

		float TNear = 0.f;
		float TFar = 0.f;
		if (!VoxelSmokeInternal::RayIntersectAABB(Start, RayDir, Smoke->GridMinWorld, Smoke->GridMinWorld + Smoke->GridSizeWorld, TNear, TFar))
		{
			continue;
		}

		const float TStart = FMath::Max(0.f, TNear);
		const float TEnd = FMath::Min(LineLen, TFar);
		if (TEnd <= TStart) continue;

		for (float T = TStart; T <= TEnd; T += StepDist)
		{
			const float Density = Smoke->SampleDensityAtWorldPoint(Start + RayDir * T);
			if (Density > 0.05f)
			{
				AccumOpticalDepth += Density * (StepDist / 100.f);
				if (AccumOpticalDepth >= OpticalDepthThreshold)
				{
					return true;
				}
			}
		}
	}

	return false;
}

float AVoxelSmokeVolume::GetElapsedTime() const
{
	if (const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr)
	{
		if (SpawnServerTime > 0.f)
		{
			return FMath::Max(0.f, GS->GetServerWorldTimeSeconds() - SpawnServerTime);
		}
	}
	return FMath::Max(0.f, GetWorld() ? (GetWorld()->GetTimeSeconds() - LocalStartTime) : 0.f);
}

FVector AVoxelSmokeVolume::FindSunDirection() const
{
	if (GetWorld())
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
		{
			if (const ADirectionalLight* DirLight = *It)
			{
				return -DirLight->GetActorForwardVector().GetSafeNormal();
			}
		}
	}
	return FVector(0.4f, 0.3f, 0.85f).GetSafeNormal();
}
