#include "ScreenEffectComponent.h"

#include "RHI.h"
#include "TimerManager.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/GameplayTags.h"

namespace
{
	// 使用 BatchId 最高位区分是否允许同批次血滴紧挨融合成片（如手雷核心块），避免修改头文件签名
	constexpr uint32 TightMergeBatchFlag = 0x80000000u;
}

UScreenEffectComponent::UScreenEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// ClientNotifyHurt 需要组件复制
	SetIsReplicatedByDefault(true);
	MaxActiveDrops = 15;
}

// OnASCInit 可能早于 BeginPlay 绑定标签回调，在注册时缓存 Owner
void UScreenEffectComponent::OnRegister()
{
	Super::OnRegister();

	BaseChar = Cast<ABaseCharacter>(GetOwner());
}

void UScreenEffectComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateHurtEffect(DeltaTime);
}

void UScreenEffectComponent::NotifyHurt(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag)
{
	if (BaseChar->IsLocallyControlled())
	{
		ApplyHurtEffect(TakenDamage, SourceLocation, DamageTag);
	}
	else
	{
		ClientNotifyHurt(TakenDamage, SourceLocation, DamageTag);
	}
}

void UScreenEffectComponent::ClientNotifyHurt_Implementation(float TakenDamage, FVector_NetQuantize SourceLocation, FGameplayTag DamageTag)
{
	ApplyHurtEffect(TakenDamage, SourceLocation, DamageTag);
}

bool UScreenEffectComponent::EnsureHurtResources()
{
	if (!MID_Hurt)
	{
		if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MI_Hurt)
		{
			MID_Hurt = UMaterialInstanceDynamic::Create(AssetSubsystem->CharacterCommonAsset->MI_Hurt, this);
		}
	}

	if (!DropDataTexture)
	{
		// 32x3 RGBA32F 内存参数缓冲（非美术贴图），每行 512 字节对齐 D3D12 行距
		DropDataTexture = UTexture2D::CreateTransient(MaxDropBufferSlots, DropBufferRows, PF_A32B32G32R32F);
		DropDataTexture->SRGB = false;
		DropDataTexture->Filter = TF_Nearest;
		DropDataTexture->AddressX = TA_Clamp;
		DropDataTexture->AddressY = TA_Clamp;
		DropDataTexture->NeverStream = true;
		DropDataTexture->UpdateResource();
	}

	return MID_Hurt != nullptr && DropDataTexture != nullptr;
}

void UScreenEffectComponent::PurgeExpiredDrops()
{
	ActiveDrops.RemoveAllSwap([this](const FScreenBloodDrop& Drop)
	{
		return HurtElapsedTime >= (Drop.SpawnTime + Drop.LifeDuration);
	}, EAllowShrinking::No);
}

void UScreenEffectComponent::UploadDropDataToGPU()
{
	// 按生命创建顺序排序，保证后生成的高优先级近战血痕在 Shader 混合时覆盖在旧血滴上方
	ActiveDrops.Sort([](const FScreenBloodDrop& A, const FScreenBloodDrop& B)
	{
		return A.SpawnTime < B.SpawnTime;
	});

	FLinearColor* UploadData = new FLinearColor[MaxDropBufferSlots * DropBufferRows]();
	const int32 Count = FMath::Min(ActiveDrops.Num(), MaxDropBufferSlots);

	for (int32 i = 0; i < Count; ++i)
	{
		const FScreenBloodDrop& Drop = ActiveDrops[i];
		// Row 0: (PosX, PosY, Radius, Seed)
		UploadData[i] = FLinearColor(Drop.PosUV.X, Drop.PosUV.Y, Drop.Radius, Drop.Seed);
		// Row 1: (ColorR, ColorG, ColorB, SpawnTime)
		UploadData[MaxDropBufferSlots + i] = FLinearColor(Drop.LinearColor.R, Drop.LinearColor.G, Drop.LinearColor.B, Drop.SpawnTime);
		// Row 2: (Stretch, AngleRad, WarpAmp, LifeDuration)
		UploadData[MaxDropBufferSlots * 2 + i] = FLinearColor(Drop.Stretch, Drop.AngleRad, Drop.WarpAmp, Drop.LifeDuration);
	}

	static const FUpdateTextureRegion2D FullRegion(0, 0, 0, 0, MaxDropBufferSlots, DropBufferRows);
	DropDataTexture->UpdateTextureRegions(
		0,
		1,
		&FullRegion,
		MaxDropBufferSlots * sizeof(FLinearColor),
		sizeof(FLinearColor),
		reinterpret_cast<uint8*>(UploadData),
		[](uint8* SrcData, const FUpdateTextureRegion2D*)
		{
			delete[] reinterpret_cast<FLinearColor*>(SrcData);
		}
	);

	MID_Hurt->SetTextureParameterValue(FName("DropDataTex"), DropDataTexture);
	MID_Hurt->SetScalarParameterValue(FName("ActiveDropCount"), static_cast<float>(Count));
	MID_Hurt->SetScalarParameterValue(FName("CurrentTime"), HurtElapsedTime);
}

FLinearColor UScreenEffectComponent::GenerateRandomizedBloodColor() const
{
	// 在 HSV 空间基于角色自定义血液颜色微扰：小幅偏转色相与饱和度，拉开明度以模拟鲜亮动脉血与暗浓静脉血差异
	FLinearColor HSV = FLinearColor(BaseChar->BloodColor).LinearRGBToHSV();
	HSV.R = FMath::Fmod(HSV.R + FMath::FRandRange(-8.f, 8.f) + 360.f, 360.f);
	HSV.G = FMath::Clamp(HSV.G * FMath::FRandRange(0.88f, 1.08f), 0.2f, 1.f);
	HSV.B = FMath::Clamp(HSV.B * FMath::FRandRange(0.62f, 1.32f), 0.12f, 1.f);
	return HSV.HSVToLinearRGB();
}

float UScreenEffectComponent::GetViewportAspectRatio() const
{
	if (const APlayerController* PC = Cast<APlayerController>(BaseChar->GetController()))
	{
		int32 SizeX = 0;
		int32 SizeY = 0;
		PC->GetViewportSize(SizeX, SizeY);
		if (SizeY > 0)
		{
			return static_cast<float>(SizeX) / static_cast<float>(SizeY);
		}
	}
	return 1.7778f;
}

void UScreenEffectComponent::ComputeDirectionalPolar(const FVector& SourceLocation, float& OutAzimuthRad, float& OutRadialRatio) const
{
	const FVector CamLoc = BaseChar->Camera->GetComponentLocation();
	const FRotator CamRot = BaseChar->Camera->GetComponentRotation();
	const FVector ToSource = SourceLocation - CamLoc;
	const float Distance = ToSource.Size();

	// 转换到相机局部空间：+X 正前 -> 屏幕正上(0 rad)，+Y 正右 -> 屏幕正右(+PI/2)，-Y 正左 -> 屏幕正左(-PI/2)
	const FVector LocalDir = CamRot.UnrotateVector(ToSource.GetSafeNormal());
	OutAzimuthRad = FMath::Atan2(LocalDir.Y, LocalDir.X);

	// 敌人越近越靠内圈（保留中心准星净空区），越远越靠近甚至略微溢出屏幕外边缘（1.06）
	const float DistAlpha = FMath::GetMappedRangeValueClamped(FVector2D(80.f, 2800.f), FVector2D(0.f, 1.f), Distance);
	OutRadialRatio = FMath::Lerp(0.68f, 1.06f, FMath::Sqrt(DistAlpha));
}

FVector2D UScreenEffectComponent::PolarToScreenUV(float AngleRad, float RadialRatio)
{
	const FVector2D UnitDir(FMath::Sin(AngleRad), -FMath::Cos(AngleRad));
	const float MaxAxis = FMath::Max(FMath::Abs(UnitDir.X), FMath::Abs(UnitDir.Y));
	const float RectScale = (MaxAxis > KINDA_SMALL_NUMBER) ? (1.f / MaxAxis) : 1.f;
	// 内圈近似圆形环绕准星，外圈过渡贴合矩形屏幕四边与四角
	const float ShapeScale = FMath::Lerp(1.f, RectScale, RadialRatio * 0.65f);
	return FVector2D(0.5f, 0.5f) + UnitDir * (RadialRatio * 0.5f * ShapeScale);
}

bool UScreenEffectComponent::TryCommitBloodDrop(FScreenBloodDrop& Candidate, float Aspect, bool bIgnoreOverlap, uint32 AllowMergeBatchId)
{
	// 允许血滴中心略微溢出屏幕边缘，使远距血迹自然挂在屏边并保留可见部分
	const float OverflowX = (Candidate.Radius * 0.65f) / Aspect;
	const float OverflowY = Candidate.Radius * 0.65f;
	Candidate.PosUV.X = FMath::Clamp(Candidate.PosUV.X, -OverflowX, 1.f + OverflowX);
	Candidate.PosUV.Y = FMath::Clamp(Candidate.PosUV.Y, -OverflowY, 1.f + OverflowY);

	if (!bIgnoreOverlap)
	{
		int32 ClosestIdx = INDEX_NONE;
		float MinVisualDist = TNumericLimits<float>::Max();
		int32 RegionCount = 0;
		int32 OldestInRegionIdx = INDEX_NONE;
		float ShortestRegionRemain = TNumericLimits<float>::Max();
		const float RegionRadius = 0.28f;

		const bool bTightSameBatch = (AllowMergeBatchId & TightMergeBatchFlag) != 0u;
		const uint32 TargetBatchId = AllowMergeBatchId & ~TightMergeBatchFlag;

		for (int32 i = 0; i < ActiveDrops.Num(); ++i)
		{
			const FScreenBloodDrop& Existing = ActiveDrops[i];
			const FVector2D MetricDelta((Candidate.PosUV.X - Existing.PosUV.X) * Aspect, Candidate.PosUV.Y - Existing.PosUV.Y);
			const float VisualDist = MetricDelta.Size();
			if (VisualDist < RegionRadius)
			{
				++RegionCount;
				if (TargetBatchId == 0 || Existing.BatchId != TargetBatchId)
				{
					const float Remain = (Existing.SpawnTime + Existing.LifeDuration) - HurtElapsedTime;
					if (Remain < ShortestRegionRemain)
					{
						ShortestRegionRemain = Remain;
						OldestInRegionIdx = i;
					}
				}
			}

			// 携带 TightMergeBatchFlag 时允许紧挨融合成片（手雷），否则保持适度间距（允许伴生瓣自然桥接但不重合）
			if (TargetBatchId != 0 && Existing.BatchId == TargetBatchId)
			{
				const float SameBatchMinDist = bTightSameBatch
					? (Existing.Radius + Candidate.Radius) * 0.52f
					: FMath::Max((Existing.Radius + Candidate.Radius) * 0.85f, 0.022f);
				if (VisualDist < SameBatchMinDist)
				{
					return false;
				}
				continue;
			}

			const float TooCloseThreshold = FMath::Max((Existing.Radius + Candidate.Radius) * 1.15f, 0.038f);

			if (VisualDist < TooCloseThreshold && VisualDist < MinVisualDist)
			{
				MinVisualDist = VisualDist;
				ClosestIdx = i;
			}
		}

		if (ClosestIdx != INDEX_NONE)
		{
			FScreenBloodDrop& Existing = ActiveDrops[ClosestIdx];
			// 原地翻新保留原有 Seed/Stretch/AngleRad 防止大血渍换形状闪烁；SpawnTime 回拨 0.28s 对齐血渍渐显完态
			Existing.LinearColor = Candidate.LinearColor;
			Existing.SpawnTime = HurtElapsedTime - 0.28f;
			Existing.BatchId = Candidate.BatchId;
			if (Candidate.Radius < Existing.Radius * 0.82f)
			{
				Existing.Radius = Candidate.Radius;
				Existing.LifeDuration = Candidate.LifeDuration;
				Existing.WarpAmp = Candidate.WarpAmp;
				Existing.bHighPriority = false;
			}
			else
			{
				Existing.Radius = FMath::Max(Existing.Radius, Candidate.Radius);
				Existing.LifeDuration = FMath::Max(Existing.LifeDuration, Candidate.LifeDuration);
			}
			return true;
		}

		// 同片区达到上限时，仅替换已进入老化期的旧暗血滴，防止新鲜血渍硬切闪烁
		if (RegionCount >= 5)
		{
			if (OldestInRegionIdx != INDEX_NONE)
			{
				const FScreenBloodDrop& Oldest = ActiveDrops[OldestInRegionIdx];
				if ((HurtElapsedTime - Oldest.SpawnTime) >= Oldest.LifeDuration * 0.45f)
				{
					ActiveDrops[OldestInRegionIdx] = Candidate;
					return true;
				}
			}
			return false;
		}
	}

	const int32 ClampedMaxDrops = FMath::Clamp(MaxActiveDrops, 1, MaxDropBufferSlots);
	if (ActiveDrops.Num() < ClampedMaxDrops)
	{
		ActiveDrops.Add(Candidate);
		return true;
	}

	// 达到全局数量上限时，覆盖剩余寿命最短的槽位
	int32 EvictIdx = 0;
	float ShortestRemain = TNumericLimits<float>::Max();
	for (int32 i = 0; i < ActiveDrops.Num(); ++i)
	{
		const float Remain = (ActiveDrops[i].SpawnTime + ActiveDrops[i].LifeDuration) - HurtElapsedTime;
		if (Remain < ShortestRemain)
		{
			ShortestRemain = Remain;
			EvictIdx = i;
		}
	}
	ActiveDrops[EvictIdx] = Candidate;
	return true;
}

void UScreenEffectComponent::ApplyHurtEffect(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag)
{
	if (TakenDamage <= 0.f || !EnsureHurtResources()) return;

	PurgeExpiredDrops();
	if (ActiveDrops.IsEmpty())
	{
		HurtElapsedTime = 0.f;
	}

	const float Aspect = GetViewportAspectRatio();
	const uint32 BatchId = NextDropBatchId++;

	// 按人类/突变体各自的单发参考伤害区间映射基础血滴半径（整体保持小巧克制，避免遮挡视野）
	const float DmgAlpha = FMath::GetMappedRangeValueClamped(BaseChar->HurtDamageRange, FVector2D(0.f, 1.f), TakenDamage);
	const float CurvedDmg = FMath::Sqrt(DmgAlpha);
	const float BaseRadius = FMath::Lerp(0.010f, 0.024f, CurvedDmg);

	bool bModifiedAny = false;

	auto MakeBaseCandidate = [&](float Radius, float Stretch, float AngleRad, float WarpAmp, bool bHighPrio) -> FScreenBloodDrop
	{
		FScreenBloodDrop Drop;
		Drop.Radius = Radius;
		Drop.Seed = FMath::FRandRange(1.f, 999.f);
		Drop.LinearColor = GenerateRandomizedBloodColor();
		Drop.SpawnTime = HurtElapsedTime;
		Drop.Stretch = Stretch;
		Drop.AngleRad = AngleRad;
		Drop.WarpAmp = WarpAmp;
		// 小碎血点干涸更快，大血滴残留更久
		Drop.LifeDuration = FMath::GetMappedRangeValueClamped(FVector2D(0.008f, 0.026f), FVector2D(4.2f, 6.2f), Radius) * FMath::FRandRange(0.92f, 1.08f);
		Drop.BatchId = BatchId;
		Drop.bHighPriority = bHighPrio;
		return Drop;
	};

	// 1. 跌落伤害 / 酸液池伤害：底部边缘少量血滴（允许轻微溢出屏幕边缘）
	if (DamageTag == TAG_DAMAGE_FALL || DamageTag == TAG_DAMAGE_ACIDPOOL)
	{
		const int32 Count = FMath::RandRange(2, 4);
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = PI + FMath::DegreesToRadians(FMath::FRandRange(-40.f, 40.f));
			const float Radial = FMath::FRandRange(0.90f, 1.03f);
			const float SizeScale = (i == 0) ? FMath::FRandRange(0.85f, 1.05f) : FMath::FRandRange(0.55f, 0.78f);

			FScreenBloodDrop Drop = MakeBaseCandidate(BaseRadius * SizeScale, FMath::FRandRange(1.0f, 1.2f), FMath::FRandRange(0.f, PI), 0.18f, false);
			Drop.PosUV = PolarToScreenUV(Angle, Radial);
			bModifiedAny |= TryCommitBloodDrop(Drop, Aspect, false, BatchId);
		}
	}
	// 2. 酸雨伤害：顶部边缘少量血滴（允许轻微溢出屏幕边缘）
	else if (DamageTag == TAG_DAMAGE_ACIDRAIN)
	{
		const int32 Count = FMath::RandRange(1, 3);
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = FMath::DegreesToRadians(FMath::FRandRange(-45.f, 45.f));
			const float Radial = FMath::FRandRange(0.90f, 1.03f);
			const float SizeScale = FMath::FRandRange(0.58f, 0.92f);

			FScreenBloodDrop Drop = MakeBaseCandidate(BaseRadius * SizeScale, FMath::FRandRange(1.0f, 1.18f), FMath::FRandRange(0.f, PI), 0.15f, false);
			Drop.PosUV = PolarToScreenUV(Angle, Radial);
			bModifiedAny |= TryCommitBloodDrop(Drop, Aspect, false, BatchId);
		}
	}
	// 3. 突变体爪击：拉长弧线并指向屏幕中心（锚点受方位与远近驱动，长度和粗细随近战伤害变化），高优先级直接叠加
	else if (DamageTag == TAG_DAMAGE_MUTANT_ATTACK)
	{
		float BaseAngle = 0.f;
		float BaseRadial = 0.65f;
		ComputeDirectionalPolar(SourceLocation, BaseAngle, BaseRadial);

		const FVector2D AnchorUV = PolarToScreenUV(BaseAngle, BaseRadial);
		const FVector2D AnchorMetric(AnchorUV.X * Aspect, AnchorUV.Y);

		const float MeleeDmgAlpha = FMath::GetMappedRangeValueClamped(BaseChar->MeleeHurtDamageRange, FVector2D(0.f, 1.f), TakenDamage);
		const float CurvedMeleeDmg = FMath::Sqrt(MeleeDmgAlpha);
		const float MeleeBaseRadius = FMath::Lerp(0.010f, 0.023f, CurvedMeleeDmg);

		// 主方向指向屏幕中心（由受击边缘向屏幕中心点挥砍）并保留轻微倾角
		const FVector2D InwardDir(-FMath::Sin(BaseAngle), FMath::Cos(BaseAngle));
		const float CenterDirAngle = FMath::Atan2(InwardDir.Y, InwardDir.X) + FMath::FRandRange(-0.28f, 0.28f);
		const FVector2D CenterDir(FMath::Cos(CenterDirAngle), FMath::Sin(CenterDirAngle));
		const FVector2D ArcNormal(-CenterDir.Y, CenterDir.X);

		const float ArcSpan = FMath::Lerp(0.15f, 0.31f, CurvedMeleeDmg) * FMath::FRandRange(0.90f, 1.12f);
		const float ArcBulge = FMath::Lerp(0.018f, 0.044f, CurvedMeleeDmg) * (FMath::RandBool() ? 1.f : -1.f);
		const int32 Count = (CurvedMeleeDmg < 0.55f) ? 4 : 5;

		for (int32 i = 0; i < Count; ++i)
		{
			const float NormalizedT = (static_cast<float>(i) / static_cast<float>(Count - 1)) * 2.f - 1.f;
			const float JitterT = FMath::Clamp(NormalizedT + FMath::FRandRange(-0.14f, 0.14f), -1.15f, 1.15f);
			// 加入适度侧向错位与间距抖动，呈现大致沿弧线挥洒的断续飞溅而非死板连成一条香肠
			const float LateralJitter = FMath::FRandRange(-0.022f, 0.022f) * FMath::Lerp(1.0f, 0.55f, FMath::Abs(NormalizedT));
			const FVector2D MetricPos = AnchorMetric + CenterDir * ((JitterT + 0.1f) * ArcSpan * 0.5f) + ArcNormal * ((1.f - JitterT * JitterT) * ArcBulge + LateralJitter);

			const FVector2D LocalDeriv = CenterDir * (ArcSpan * 0.5f) - ArcNormal * (2.f * JitterT * ArcBulge);
			const float LocalAngle = FMath::Atan2(LocalDeriv.Y, LocalDeriv.X) + FMath::FRandRange(-0.38f, 0.38f);
			const float SizeScale = FMath::Lerp(0.92f, 0.38f, FMath::Abs(NormalizedT)) * FMath::FRandRange(0.68f, 1.20f);

			FScreenBloodDrop Drop = MakeBaseCandidate(MeleeBaseRadius * SizeScale, FMath::FRandRange(1.18f, 1.82f), LocalAngle, FMath::FRandRange(0.22f, 0.32f), true);
			Drop.PosUV = FVector2D(MetricPos.X / Aspect, MetricPos.Y);
			bModifiedAny |= TryCommitBloodDrop(Drop, Aspect, true);
		}
	}
	// 4. 刀伤/人类近战：大致成线性指向屏幕中心（带自然侧向散落与断续疏密），高优先级直接叠加
	else if (DamageTag == TAG_DAMAGE_MELEE)
	{
		float BaseAngle = 0.f;
		float BaseRadial = 0.65f;
		ComputeDirectionalPolar(SourceLocation, BaseAngle, BaseRadial);

		const FVector2D AnchorUV = PolarToScreenUV(BaseAngle, BaseRadial);
		const FVector2D AnchorMetric(AnchorUV.X * Aspect, AnchorUV.Y);

		const float MeleeDmgAlpha = FMath::GetMappedRangeValueClamped(BaseChar->MeleeHurtDamageRange, FVector2D(0.f, 1.f), TakenDamage);
		const float CurvedMeleeDmg = FMath::Sqrt(MeleeDmgAlpha);
		const float MeleeBaseRadius = FMath::Lerp(0.010f, 0.023f, CurvedMeleeDmg);

		// 主方向指向屏幕中心（外重内尖）并保留轻微倾角
		const FVector2D InwardDir(-FMath::Sin(BaseAngle), FMath::Cos(BaseAngle));
		const float CenterDirAngle = FMath::Atan2(InwardDir.Y, InwardDir.X) + FMath::FRandRange(-0.28f, 0.28f);
		const FVector2D CenterDir(FMath::Cos(CenterDirAngle), FMath::Sin(CenterDirAngle));
		const FVector2D SlashNormal(-CenterDir.Y, CenterDir.X);

		const float LineLength = FMath::Lerp(0.14f, 0.30f, CurvedMeleeDmg) * FMath::FRandRange(0.90f, 1.12f);
		const int32 Count = (CurvedMeleeDmg < 0.55f) ? 4 : 5;

		for (int32 i = 0; i < Count; ++i)
		{
			const float Alpha = static_cast<float>(i) / static_cast<float>(Count - 1);
			const float JitterAlpha = Alpha + FMath::FRandRange(-0.10f, 0.10f);
			// 允许垂直刀向适度左右散落，打破笔直生硬的一条线
			const float LateralJitter = FMath::FRandRange(-0.024f, 0.024f) * FMath::Lerp(1.0f, 0.45f, Alpha);
			const FVector2D MetricPos = AnchorMetric + CenterDir * ((JitterAlpha - 0.45f) * LineLength) + SlashNormal * LateralJitter;

			// 外端起刀总体偏重、指向中心的内端渐收，同时拉开相邻点大小变化
			const float SizeScale = FMath::Lerp(0.92f, 0.34f, Alpha) * FMath::FRandRange(0.68f, 1.22f);

			FScreenBloodDrop Drop = MakeBaseCandidate(MeleeBaseRadius * SizeScale, FMath::FRandRange(1.20f, 1.88f), CenterDirAngle + FMath::FRandRange(-0.35f, 0.35f), FMath::FRandRange(0.22f, 0.32f), true);
			Drop.PosUV = FVector2D(MetricPos.X / Aspect, MetricPos.Y);
			bModifiedAny |= TryCommitBloodDrop(Drop, Aspect, true);
		}
	}
	// 5. 手雷爆炸（高单次投掷伤害）：片状排布（紧邻核心子块经 Shader SDF 液态融合为片状血斑 + 外围碎滴）
	else if (DamageTag == TAG_DAMAGE_EQUIPMENT_THROWABLE && DmgAlpha >= 0.25f)
	{
		float BaseAngle = 0.f;
		float BaseRadial = 0.72f;
		ComputeDirectionalPolar(SourceLocation, BaseAngle, BaseRadial);

		const FVector2D AnchorUV = PolarToScreenUV(BaseAngle, BaseRadial);
		const FVector2D AnchorMetric(AnchorUV.X * Aspect, AnchorUV.Y);

		// 核心片状子块（允许同 BatchId 子块紧挨融合，但整体受旧血滴防重叠约束）
		const int32 CoreLobes = FMath::RandRange(2, 3);
		bool bCorePlaced = false;
		for (int32 i = 0; i < CoreLobes; ++i)
		{
			const float LobeAngle = FMath::FRandRange(0.f, TWO_PI);
			const float LobeDist = (i == 0) ? 0.f : FMath::FRandRange(BaseRadius * 0.55f, BaseRadius * 0.95f);
			const FVector2D MetricPos = AnchorMetric + FVector2D(FMath::Cos(LobeAngle), FMath::Sin(LobeAngle)) * LobeDist;
			const float LobeRadius = BaseRadius * FMath::FRandRange(1.02f, 1.25f);

			FScreenBloodDrop Lobe = MakeBaseCandidate(LobeRadius, FMath::FRandRange(1.15f, 1.38f), FMath::FRandRange(0.f, PI), FMath::FRandRange(0.28f, 0.36f), false);
			Lobe.PosUV = FVector2D(MetricPos.X / Aspect, MetricPos.Y);
			if (TryCommitBloodDrop(Lobe, Aspect, false, BatchId | TightMergeBatchFlag))
			{
				bCorePlaced = true;
				bModifiedAny = true;
			}
		}

		// 片状血斑外围伴生飞溅碎滴
		if (bCorePlaced)
		{
			const int32 SplashCount = FMath::RandRange(2, 3);
			for (int32 i = 0; i < SplashCount; ++i)
			{
				const float Angle = BaseAngle + FMath::DegreesToRadians(FMath::FRandRange(-28.f, 28.f));
				const float Radial = FMath::Clamp(BaseRadial + FMath::FRandRange(-0.08f, 0.08f), 0.58f, 0.95f);
				FScreenBloodDrop Splash = MakeBaseCandidate(BaseRadius * FMath::FRandRange(0.35f, 0.60f), FMath::FRandRange(1.0f, 1.22f), FMath::FRandRange(0.f, PI), 0.16f, false);
				Splash.PosUV = PolarToScreenUV(Angle, Radial);
				bModifiedAny |= TryCommitBloodDrop(Splash, Aspect, false);
			}
		}
	}
	// 6. 枪械子弹与其他常规伤害：围绕方位锚点的偏纵向椭圆簇散布 + 霰弹同帧多弹丸节流
	else
	{
		int32 MinCount = 3;
		int32 MaxCount = (DmgAlpha > 0.55f) ? 5 : 4;
		float SizeMul = 1.f;
		bool bIsBurstPellet = false;

		if (DamageTag == TAG_DAMAGE_EQUIPMENT_WEAPON)
		{
			const double NowWorldTime = GetWorld()->GetTimeSeconds();
			if (NowWorldTime - LastWeaponHurtWorldTime <= 0.05)
			{
				++WeaponBurstHitCount;
				if (WeaponBurstHitCount > 3)
				{
					return; // 同帧/极短窗口第 4 颗弹丸起节流跳过
				}
				bIsBurstPellet = true;
				MinCount = 1;
				MaxCount = 1;
				SizeMul = 0.80f;
			}
			else
			{
				LastWeaponHurtWorldTime = NowWorldTime;
				WeaponBurstHitCount = 1;
			}
		}

		float BaseAngle = 0.f;
		float BaseRadial = 0.78f;
		if (DamageTag == TAG_DAMAGE_BLEED)
		{
			BaseAngle = FMath::FRandRange(-PI, PI);
			BaseRadial = 0.92f;
			MinCount = 1;
			MaxCount = 2;
		}
		else
		{
			ComputeDirectionalPolar(SourceLocation, BaseAngle, BaseRadial);
		}

		const FVector2D AnchorUV = PolarToScreenUV(BaseAngle, BaseRadial);
		const FVector2D AnchorMetric(AnchorUV.X * Aspect, AnchorUV.Y);

		// 靠近屏幕外缘时适度收紧簇尺寸并微幅增大远距血滴补偿；以偏纵向椭圆散布，避免单枪形成横排
		const float EdgeTighten = FMath::Lerp(1.0f, 0.78f, FMath::GetMappedRangeValueClamped(FVector2D(0.75f, 1.04f), FVector2D(0.f, 1.f), BaseRadial));
		const float EdgeSizeBoost = FMath::Lerp(1.0f, 1.18f, FMath::GetMappedRangeValueClamped(FVector2D(0.82f, 1.04f), FVector2D(0.f, 1.f), BaseRadial));
		const float SpreadX = (bIsBurstPellet ? 0.072f : 0.058f) * EdgeTighten;
		const float SpreadY = (bIsBurstPellet ? 0.098f : 0.082f) * EdgeTighten;

		// 允许靠边簇自然挂接屏幕上下边，超出过深时再向内平移防压成一条横线
		const float SafeEdgeY = -0.045f;
		float MinY = AnchorMetric.Y - SpreadY;
		float MaxY = AnchorMetric.Y + SpreadY;
		if (MinY < SafeEdgeY)
		{
			MinY = SafeEdgeY;
			MaxY = FMath::Min(1.f - SafeEdgeY, MinY + SpreadY * 2.f);
		}
		else if (MaxY > 1.f - SafeEdgeY)
		{
			MaxY = 1.f - SafeEdgeY;
			MinY = FMath::Max(SafeEdgeY, MaxY - SpreadY * 2.f);
		}
		const float ClusterCenterY = 0.5f * (MinY + MaxY);
		const float EffectiveSpreadY = 0.5f * (MaxY - MinY);

		// 沿命中锚点指向屏幕中心建立主飞溅轴线，让伴生瓣与碎滴呈现自然甩溅层次
		const FVector2D ToCenter = (FVector2D(0.5f * Aspect, 0.5f) - AnchorMetric).GetSafeNormal();
		const float SplashAxisAngle = FMath::Atan2(ToCenter.Y, ToCenter.X) + FMath::FRandRange(-0.42f, 0.42f);

		const int32 SpawnCount = FMath::RandRange(MinCount, MaxCount);
		FVector2D PrimaryAnchorMetric(AnchorMetric.X, ClusterCenterY);
		float PrimaryRadius = BaseRadius * SizeMul * EdgeSizeBoost;

		for (int32 i = 0; i < SpawnCount; ++i)
		{
			float SizeScale = 0.55f;
			float Stretch = 1.15f;
			float Warp = 0.18f;
			float DropAngle = SplashAxisAngle;
			if (i == 0)
			{
				// 核心主斑：略微不规则压扁而非强拉长，避免形成规则椭圆花瓣
				SizeScale = FMath::FRandRange(1.00f, 1.24f);
				Stretch = FMath::FRandRange(1.04f, 1.26f);
				Warp = FMath::FRandRange(0.26f, 0.38f);
				DropAngle = SplashAxisAngle + FMath::FRandRange(-0.42f, 0.42f);
			}
			else if (i == 1)
			{
				// 紧邻伴生瓣：紧贴主斑形成有机连通溅块
				SizeScale = FMath::FRandRange(0.65f, 0.90f);
				Stretch = FMath::FRandRange(1.10f, 1.42f);
				Warp = FMath::FRandRange(0.24f, 0.36f);
				DropAngle = SplashAxisAngle + FMath::FRandRange(-0.35f, 0.35f);
			}
			else if (i == 2)
			{
				// 高速长尾甩溅条痕
				SizeScale = FMath::FRandRange(0.40f, 0.62f);
				Stretch = FMath::FRandRange(1.55f, 2.25f);
				Warp = FMath::FRandRange(0.18f, 0.28f);
				DropAngle = SplashAxisAngle + FMath::FRandRange(-0.32f, 0.32f);
			}
			else
			{
				// 外围高速微碎溅点，拉大主次尺寸对比与甩溅变化
				SizeScale = FMath::FRandRange(0.28f, 0.50f);
				Stretch = FMath::FRandRange(1.05f, 1.45f);
				Warp = FMath::FRandRange(0.14f, 0.24f);
				DropAngle = SplashAxisAngle + FMath::FRandRange(-0.38f, 0.38f);
			}

			const float DropRadius = BaseRadius * SizeMul * EdgeSizeBoost * SizeScale;

			for (int32 Attempt = 0; Attempt < 4; ++Attempt)
			{
				FVector2D MetricPos;
				if (i == 0)
				{
					MetricPos = FVector2D(
						AnchorMetric.X + FMath::FRandRange(-SpreadX * 0.22f, SpreadX * 0.22f),
						ClusterCenterY + FMath::FRandRange(-EffectiveSpreadY * 0.22f, EffectiveSpreadY * 0.22f)
					);
				}
				else if (i == 1)
				{
					const float CompanionAngle = SplashAxisAngle + FMath::FRandRange(-1.8f, 1.8f);
					const float CompanionDist = FMath::FRandRange(0.85f, 1.45f) * (PrimaryRadius + DropRadius);
					MetricPos = PrimaryAnchorMetric + FVector2D(FMath::Cos(CompanionAngle) * 0.85f, FMath::Sin(CompanionAngle) * 1.12f) * CompanionDist;
				}
				else
				{
					const float RandAngle = SplashAxisAngle + FMath::FRandRange(-2.1f, 2.1f);
					const float RandDist = FMath::FRandRange(0.45f, 1.05f);
					MetricPos = FVector2D(
						AnchorMetric.X + FMath::Cos(RandAngle) * RandDist * SpreadX,
						ClusterCenterY + FMath::Sin(RandAngle) * RandDist * EffectiveSpreadY
					);
				}

				FScreenBloodDrop Drop = MakeBaseCandidate(DropRadius, Stretch, DropAngle, Warp, false);
				Drop.PosUV = FVector2D(MetricPos.X / Aspect, MetricPos.Y);

				if (TryCommitBloodDrop(Drop, Aspect, false, BatchId))
				{
					if (i == 0)
					{
						PrimaryAnchorMetric = MetricPos;
						PrimaryRadius = DropRadius;
					}
					bModifiedAny = true;
					break;
				}
			}
		}
	}

	if (bModifiedAny)
	{
		UploadDropDataToGPU();
	}
}

void UScreenEffectComponent::UpdateHurtEffect(float DeltaSeconds)
{
	if (!BaseChar->IsLocallyControlled()) return;

	// 低血量褪色（<= 20% 血量时逐渐失色，最大 40%）
	const float MaxHP = BaseChar->GetMaxHealth();
	const float HealthRatio = MaxHP > 0.f ? (BaseChar->GetHealth() / MaxHP) : 1.f;
	float DesaturationIntensity = 0.f;
	if (HealthRatio <= 0.2f)
	{
		const float BaseRatio = FMath::Clamp(1.0f - (HealthRatio / 0.2f), 0.0f, 1.0f);
		DesaturationIntensity = BaseRatio * 0.4f;
	}

	if (ActiveDrops.IsEmpty() && DesaturationIntensity <= 0.f)
	{
		if (MID_Hurt)
		{
			BaseChar->Camera->AddOrUpdateBlendable(MID_Hurt, 0.f);
		}
		return;
	}

	if (!EnsureHurtResources()) return;

	if (!ActiveDrops.IsEmpty())
	{
		// 角色死亡后冻结时间推进，使屏幕血滴保持定格不消散
		if (!BaseChar->bIsDead)
		{
			HurtElapsedTime += DeltaSeconds;
		}

		bool bAnyAlive = false;
		for (const FScreenBloodDrop& Drop : ActiveDrops)
		{
			if (HurtElapsedTime < (Drop.SpawnTime + Drop.LifeDuration))
			{
				bAnyAlive = true;
				break;
			}
		}

		if (!bAnyAlive)
		{
			ActiveDrops.Empty();
			MID_Hurt->SetScalarParameterValue(FName("ActiveDropCount"), 0.f);
		}
		else
		{
			MID_Hurt->SetScalarParameterValue(FName("CurrentTime"), HurtElapsedTime);
		}
	}

	// 开镜瞄准时平滑扩大屏幕中心准星净空区
	const float TargetAimBoost = BaseChar->IsAimingDownSights() ? 1.f : 0.f;
	CurrentAimSafeBoost = FMath::FInterpTo(CurrentAimSafeBoost, TargetAimBoost, DeltaSeconds, 10.f);

	MID_Hurt->SetScalarParameterValue(FName("AimSafeBoost"), CurrentAimSafeBoost);
	MID_Hurt->SetScalarParameterValue(FName("DesaturationIntensity"), DesaturationIntensity);

	if (ActiveDrops.IsEmpty() && DesaturationIntensity <= 0.f)
	{
		BaseChar->Camera->AddOrUpdateBlendable(MID_Hurt, 0.f);
	}
	else
	{
		BaseChar->Camera->AddOrUpdateBlendable(MID_Hurt, 1.f);
	}
}

void UScreenEffectComponent::ApplyFlashbangEffect(float InRadius, float InMaxFlashTime, float InMaxCapTime, float InFlashTime, float InDistance, float InAngle)
{
	if (!MID_Flashbang)
	{
		if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MI_Flashbang)
		{
			MID_Flashbang = UMaterialInstanceDynamic::Create(AssetSubsystem->CharacterCommonAsset->MI_Flashbang, this);
		}
	}

	if (!MID_Flashbang) return;

	// 更新材质参数
	MID_Flashbang->SetScalarParameterValue(FName("Radius"), InRadius);
	MID_Flashbang->SetScalarParameterValue(FName("MaxFlashTime"), InMaxFlashTime);
	MID_Flashbang->SetScalarParameterValue(FName("MaxCapTime"), InMaxCapTime);
	MID_Flashbang->SetScalarParameterValue(FName("FlashTime"), InFlashTime);
	MID_Flashbang->SetScalarParameterValue(FName("Distance"), InDistance);
	MID_Flashbang->SetScalarParameterValue(FName("Angle"), InAngle);

	// 权重设为 1.0f，激活后处理渲染
	BaseChar->Camera->AddOrUpdateBlendable(MID_Flashbang, 1.f);

	// 修复多重闪光弹覆盖 Bug 的核心计算逻辑
	float CurrentTime = GetWorld()->GetTimeSeconds();
	float TotalDuration = InMaxFlashTime + InMaxCapTime; // 取相加适当延长时间，避免效果为执行完就关掉了后处理材质
	float ProposedEndTime = CurrentTime + TotalDuration; // 计算这颗新闪光弹理论上的结束时间

	// 只有当新闪光弹的结束时间 > 当前记录的结束时间时，才去刷新定时器
	if (ProposedEndTime > FlashbangEndTime)
	{
		FlashbangEndTime = ProposedEndTime;

		// 重新设定定时器，剩余等待时间 = 绝对结束时间 - 当前时间
		GetWorld()->GetTimerManager().SetTimer(
			TimerHandle_FlashbangEnd,
			this,
			&ThisClass::ClearFlashbangEffect,
			FlashbangEndTime - CurrentTime,
			false
		);
	}
}

void UScreenEffectComponent::ClearFlashbangEffect()
{
	if (MID_Flashbang)
	{
		BaseChar->Camera->AddOrUpdateBlendable(MID_Flashbang, 0.f);
	}

	FlashbangEndTime = 0.f;
}

void UScreenEffectComponent::OnEnhancedVisionTagChanged(FGameplayTag GameplayTag, int NewCount)
{
	if (!BaseChar->IsLocallyControlled()) return;

	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MPC_EnhancedVision)
	{
		if (UMaterialParameterCollectionInstance* MPCI = GetWorld()->GetParameterCollectionInstance(AssetSubsystem->CharacterCommonAsset->MPC_EnhancedVision))
		{
			MPCI->SetScalarParameterValue(TEXT("OpacityMul"), NewCount > 0 ? 0.9f : 1.0f);
		}
	}
}
