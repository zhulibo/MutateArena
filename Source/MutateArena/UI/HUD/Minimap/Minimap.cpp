#include "Minimap.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Rendering/DrawElements.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Characters/Components/MinimapComponent.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/System/GameplayTags.h"

namespace
{
	// 根据小地图相机倾角、臂长与 FOV 计算中心到小地图四角在水平面上的最大世界距离
	float CalcMaxCornerWorldDist()
	{
		const FRotationMatrix CamMat(FRotator(MinimapConstants::Pitch, 0.f, 0.f));
		const FVector CamForward = CamMat.GetUnitAxis(EAxis::X);
		const FVector CamRight = CamMat.GetUnitAxis(EAxis::Y);
		const FVector CamUp = CamMat.GetUnitAxis(EAxis::Z);
		const FVector CamLoc = -CamForward * MinimapConstants::ArmLength;
		const float TanHalfFOV = FMath::Tan(FMath::DegreesToRadians(MinimapConstants::FOV * 0.5f));

		float MaxDistSq = 0.f;
		// 左右对称，仅需计算上下两个角落射线与玩家所在水平面（Z = 0）的交点
		for (const float SignZ : {-1.f, 1.f})
		{
			const FVector RayDir = CamForward + CamRight * TanHalfFOV + CamUp * (SignZ * TanHalfFOV);
			if (RayDir.Z < -KINDA_SMALL_NUMBER)
			{
				const float T = -CamLoc.Z / RayDir.Z;
				const FVector HitPoint = CamLoc + RayDir * T;
				MaxDistSq = FMath::Max(MaxDistSq, HitPoint.SizeSquared2D());
			}
		}
		return FMath::Sqrt(MaxDistSq);
	}
}

void UMinimap::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (MinimapSizeBox)
	{
		MinimapSizeBox->SetWidthOverride(MinimapConstants::UISize);
		MinimapSizeBox->SetHeightOverride(MinimapConstants::UISize);
	}
}

void UMinimap::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!UMinimapComponent::IsMinimapEnabled(GetWorld()))
	{
		return;
	}

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.AddUObject(this, &UMinimap::UpdateTeammateList);
		UISubsystem->OnLocalTeamChange.AddWeakLambda(this, [this](ETeam Team)
		{
			UpdateTeammateList();
		});
	}

	TryBindEnvironmentManager();
}

void UMinimap::NativeConstruct()
{
	Super::NativeConstruct();

	if (!UMinimapComponent::IsMinimapEnabled(GetWorld()))
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	TryBindEnvironmentManager();
	UpdateTeammateList();
	bForceRefreshIcons = true;
}

void UMinimap::NativeDestruct()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.RemoveAll(this);
		UISubsystem->OnLocalTeamChange.RemoveAll(this);
	}

	if (AEnvironmentManager* EnvManager = CachedEnvManager.Get())
	{
		EnvManager->OnActiveEnvironmentsChanged.RemoveAll(this);
	}
	CachedEnvManager.Reset();
	DiffFloorDrawList.Reset();
	SameFloorDrawList.Reset();

	Super::NativeDestruct();
}

void UMinimap::TryBindEnvironmentManager()
{
	if (CachedEnvManager.IsValid())
	{
		return;
	}

	if (!CachedGameState.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			CachedGameState = World->GetGameState<ABaseGameState>();
		}
	}

	ABaseGameState* BaseGameState = CachedGameState.Get();
	if (BaseGameState && BaseGameState->EnvironmentManager)
	{
		CachedEnvManager = BaseGameState->EnvironmentManager;
		BaseGameState->EnvironmentManager->OnActiveEnvironmentsChanged.AddUObject(this, &UMinimap::OnEnvironmentsChanged);
		OnEnvironmentsChanged();
	}
}

void UMinimap::OnEnvironmentsChanged()
{
	bIsFogActive = CachedEnvManager.IsValid() && CachedEnvManager->IsEnvironmentActive(TAG_STATE_ENV_FOG);
	bForceRefreshIcons = true;
}

void UMinimap::UpdateTeammateList()
{
	if (!CachedGameState.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			CachedGameState = World->GetGameState<ABaseGameState>();
		}
	}

	ABaseGameState* BaseGameState = CachedGameState.Get();
	ABasePlayerState* LocalPS = GetOwningPlayerState<ABasePlayerState>();
	if (!BaseGameState || !LocalPS) return;

	TArray<ABasePlayerState*> TeammateStates;
	BaseGameState->GetPlayerStates(LocalPS->Team, TeammateStates);

	CachedTeammates.Reset();
	CachedTeammates.Reserve(TeammateStates.Num());
	for (ABasePlayerState* PS : TeammateStates)
	{
		if (!IsValid(PS) || PS == LocalPS) continue;

		FMinimapTeammateCache& Entry = CachedTeammates.AddDefaulted_GetRef();
		Entry.PlayerState = PS;
		APawn* Pawn = PS->GetPawn();
		Entry.LastPawn = Pawn;
		if (ABaseCharacter* BaseChar = Cast<ABaseCharacter>(Pawn))
		{
			Entry.CachedChar = BaseChar;
			Entry.CachedHumanChar = Cast<AHumanCharacter>(BaseChar);
		}
	}

	bForceRefreshIcons = true;
}

void UMinimap::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!UMinimapComponent::IsMinimapEnabled(GetWorld()))
	{
		return;
	}

	constexpr float UpdateInterval = 1.f / MinimapConstants::IconUpdateFPS;
	IconUpdateAccumulator += InDeltaTime;
	if (!bForceRefreshIcons && IconUpdateAccumulator < UpdateInterval)
	{
		return;
	}
	IconUpdateAccumulator = bForceRefreshIcons ? 0.f : FMath::Fmod(IconUpdateAccumulator, UpdateInterval);
	bForceRefreshIcons = false;
	RefreshIconData();
}

void UMinimap::RefreshIconData()
{
	DiffFloorDrawList.Reset();
	SameFloorDrawList.Reset();

	if (!CachedEnvManager.IsValid())
	{
		TryBindEnvironmentManager();
	}

	APlayerController* PC = GetOwningPlayer();
	ABasePlayerState* LocalPS = GetOwningPlayerState<ABasePlayerState>();
	if (!PC || !LocalPS) return;

	APawn* LocalPawn = PC->GetPawn();
	if (LocalPawn != CachedLocalPawn.Get())
	{
		CachedLocalPawn = LocalPawn;
		ABaseCharacter* LocalChar = Cast<ABaseCharacter>(LocalPawn);
		CachedLocalChar = LocalChar;
		CachedLocalHumanChar = Cast<AHumanCharacter>(LocalChar);
	}

	// 获取本地玩家状态
	bool bIsLocalAlive = false;
	bool bIsLocalImmune = false;
	if (ABaseCharacter* LocalChar = CachedLocalChar.Get())
	{
		bIsLocalAlive = !LocalChar->bIsDead;
		if (AHumanCharacter* HumanChar = CachedLocalHumanChar.Get())
		{
			bIsLocalImmune = HumanChar->IsImmune();
		}
	}

	// 确定小地图中心坐标和旋转
	FVector SelfLoc = FVector::ZeroVector;
	FRotator SelfRot = FRotator::ZeroRotator;

	if (bIsLocalAlive && LocalPawn)
	{
		// 存活跟随玩家
		SelfLoc = LocalPawn->GetActorLocation();
		SelfRot = LocalPawn->GetActorRotation();
	}
	else if (PC->PlayerCameraManager)
	{
		// 死亡跟随摄像机观战
		SelfLoc = PC->PlayerCameraManager->GetCameraLocation();
		SelfRot = PC->PlayerCameraManager->GetCameraRotation();
	}
	else
	{
		return; // 均无效则跳过此帧
	}

	// 雾天隐藏其他玩家图标，仅保留本地玩家自身图标
	if (!bIsFogActive)
	{
		// 小地图数学计算常量
		constexpr float UIMapHalfSize = MinimapConstants::UISize * 0.5f;
		static const float MaxWorldDistSq = FMath::Square(CalcMaxCornerWorldDist() * MinimapConstants::EdgeClampRadiusScale);
		static const float TanHalfFOV = FMath::Tan(FMath::DegreesToRadians(MinimapConstants::FOV * 0.5f));

		// 按小地图相机倾角与臂长构建透视投影基向量和相机世界坐标
		const FRotationMatrix MinimapCamMat(FRotator(MinimapConstants::Pitch, SelfRot.Yaw, 0.f));
		const FVector CamForward = MinimapCamMat.GetUnitAxis(EAxis::X);
		const FVector CamRight = MinimapCamMat.GetUnitAxis(EAxis::Y);
		const FVector CamUp = MinimapCamMat.GetUnitAxis(EAxis::Z);
		const FVector CamLoc = SelfLoc - CamForward * MinimapConstants::ArmLength;

		// 收集队友图标绘制数据
		for (FMinimapTeammateCache& Entry : CachedTeammates)
		{
			ABasePlayerState* PS = Entry.PlayerState.Get();
			if (!IsValid(PS)) continue;

			APawn* TeammatePawn = PS->GetPawn();
			if (TeammatePawn != Entry.LastPawn.Get())
			{
				Entry.LastPawn = TeammatePawn;
				ABaseCharacter* TeammateChar = Cast<ABaseCharacter>(TeammatePawn);
				Entry.CachedChar = TeammateChar;
				Entry.CachedHumanChar = Cast<AHumanCharacter>(TeammateChar);
			}

			ABaseCharacter* TeammateChar = Entry.CachedChar.Get();
			if (!TeammatePawn || !TeammateChar || TeammateChar->bIsDead)
			{
				continue;
			}

			// 距离与相对位置计算（先按中心到最远角的水平世界距离倍率剔除，再做相机透视投影）
			const FVector TeammateLoc = TeammatePawn->GetActorLocation();
			if (FVector::DistSquared2D(TeammateLoc, SelfLoc) > MaxWorldDistSq)
			{
				continue;
			}

			const bool bSameFloor = FMath::Abs(TeammateLoc.Z - SelfLoc.Z) <= MinimapConstants::SameFloorHeightDiff;

			FVector2D UIPos;
			const FVector CamToTarget = TeammateLoc - CamLoc;
			const float Depth = FVector::DotProduct(CamToTarget, CamForward);
			if (Depth <= 1.f)
			{
				// 处于有效距离内但落在相机背面时，按水平相对方向推到小地图外侧，由下方边框 Clamp 停靠边缘
				const FVector LocalRel = SelfRot.UnrotateVector(TeammateLoc - SelfLoc);
				FVector2D Dir2D(LocalRel.Y, -LocalRel.X);
				if (!Dir2D.Normalize())
				{
					Dir2D = FVector2D(0.f, 1.f);
				}
				UIPos = Dir2D * (UIMapHalfSize * 2.f);
			}
			else
			{
				// 透视投影到小地图 UI 空间（UMG 的 Y 轴向下，对 CamUp 取反）
				const float InvHalfExtent = 1.f / (Depth * TanHalfFOV);
				UIPos = FVector2D(
					FVector::DotProduct(CamToTarget, CamRight) * InvHalfExtent * UIMapHalfSize,
					-FVector::DotProduct(CamToTarget, CamUp) * InvHalfExtent * UIMapHalfSize
				);
			}

			// 限制在小地图边框内
			bool bClamped = false;
			const float MaxAbsPos = FMath::Max(FMath::Abs(UIPos.X), FMath::Abs(UIPos.Y));
			if (MaxAbsPos > UIMapHalfSize)
			{
				UIPos *= (UIMapHalfSize / MaxAbsPos);
				bClamped = true;
			}

			bool bIsTeammateImmune = false;
			if (AHumanCharacter* HumanTeammate = Entry.CachedHumanChar.Get())
			{
				bIsTeammateImmune = HumanTeammate->IsImmune();
			}

			FLinearColor Tint(bIsTeammateImmune ? Colors::Yellow : ((PS->Team == LocalPS->Team) ? Colors::Blue : Colors::Red));
			Tint.A = bClamped ? 0.5f : 1.0f;

			FMinimapIconDrawData DrawData;
			DrawData.OffsetFromCenter = FVector2f(static_cast<float>(UIPos.X), static_cast<float>(UIPos.Y));
			DrawData.AngleRadians = FMath::DegreesToRadians(TeammatePawn->GetActorRotation().Yaw - SelfRot.Yaw);
			DrawData.Tint = Tint;

			if (bSameFloor)
			{
				SameFloorDrawList.Add(DrawData);
			}
			else
			{
				DiffFloorDrawList.Add(DrawData);
			}
		}
	}

	// 本地玩家图标始终压入同层批次末尾，保证绘制在队友图标最上层
	if (bIsLocalAlive)
	{
		FLinearColor LocalTint(bIsLocalImmune ? Colors::Yellow : Colors::Blue);
		LocalTint.A = 1.0f;

		FMinimapIconDrawData LocalDrawData;
		LocalDrawData.OffsetFromCenter = FVector2f::ZeroVector;
		LocalDrawData.AngleRadians = 0.f;
		LocalDrawData.Tint = LocalTint;
		SameFloorDrawList.Add(LocalDrawData);
	}
}

int32 UMinimap::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const int32 MaxLayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (DiffFloorDrawList.IsEmpty() && SameFloorDrawList.IsEmpty())
	{
		return MaxLayerId;
	}

	const FSlateBrush* ShadowBrush = (IconShadowBrush.DrawAs != ESlateBrushDrawType::NoDrawType && IconShadowBrush.GetResourceObject() != nullptr)
		? &IconShadowBrush
		: nullptr;
	const FSlateBrush* SameBrush = (SameFloorIconBrush.DrawAs != ESlateBrushDrawType::NoDrawType && SameFloorIconBrush.GetResourceObject() != nullptr)
		? &SameFloorIconBrush
		: nullptr;
	const FSlateBrush* DiffBrush = (DiffFloorIconBrush.DrawAs != ESlateBrushDrawType::NoDrawType && DiffFloorIconBrush.GetResourceObject() != nullptr)
		? &DiffFloorIconBrush
		: SameBrush;

	if (!ShadowBrush && !SameBrush && !DiffBrush)
	{
		return MaxLayerId;
	}

	const FGeometry& MapGeometry = (MinimapImage && MinimapImage->GetPaintSpaceGeometry().GetLocalSize().X > KINDA_SMALL_NUMBER)
		? MinimapImage->GetPaintSpaceGeometry()
		: AllottedGeometry;

	const FVector2f MapCenter = FVector2f(MapGeometry.GetLocalSize()) * 0.5f;
	const FVector2f IconSizeVec(MinimapConstants::IconSize, MinimapConstants::IconSize);
	const FVector2f IconHalfSize = IconSizeVec * 0.5f;
	const FLinearColor WidgetTint = InWidgetStyle.GetColorAndOpacityTint();
	const ESlateDrawEffect DrawEffects = bParentEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;

	auto DrawShadowBatch = [&](const TArray<FMinimapIconDrawData>& List, int32 DrawLayerId)
	{
		if (!ShadowBrush || List.IsEmpty())
		{
			return;
		}

		for (const FMinimapIconDrawData& Item : List)
		{
			const FVector2f TopLeft = MapCenter + Item.OffsetFromCenter - IconHalfSize;
			const FPaintGeometry PaintGeom = MapGeometry.ToPaintGeometry(IconSizeVec, FSlateLayoutTransform(TopLeft));
			const FLinearColor ShadowTint = FLinearColor(0.9f, 0.9f, 0.9f, Item.Tint.A) * WidgetTint;
			FSlateDrawElement::MakeRotatedBox(
				OutDrawElements,
				DrawLayerId,
				PaintGeom,
				ShadowBrush,
				DrawEffects,
				Item.AngleRadians,
				TOptional<FVector2f>(),
				FSlateDrawElement::RelativeToElement,
				ShadowTint
			);
		}
	};

	auto DrawBatch = [&](const TArray<FMinimapIconDrawData>& List, const FSlateBrush* Brush, int32 DrawLayerId)
	{
		if (!Brush || List.IsEmpty())
		{
			return;
		}

		for (const FMinimapIconDrawData& Item : List)
		{
			const FVector2f TopLeft = MapCenter + Item.OffsetFromCenter - IconHalfSize;
			const FPaintGeometry PaintGeom = MapGeometry.ToPaintGeometry(IconSizeVec, FSlateLayoutTransform(TopLeft));
			FSlateDrawElement::MakeRotatedBox(
				OutDrawElements,
				DrawLayerId,
				PaintGeom,
				Brush,
				DrawEffects,
				Item.AngleRadians,
				TOptional<FVector2f>(), // 未指定旋转点时默认绕 LocalSize * 0.5f 中心旋转
				FSlateDrawElement::RelativeToElement,
				Item.Tint * WidgetTint
			);
		}
	};

	// 分三层绘制（严格 <= 3 个 DrawCall）：先阴影、再异层空心、最后同层实心与本地玩家图标
	DrawShadowBatch(DiffFloorDrawList, MaxLayerId + 1);
	DrawShadowBatch(SameFloorDrawList, MaxLayerId + 1);
	DrawBatch(DiffFloorDrawList, DiffBrush, MaxLayerId + 2);
	DrawBatch(SameFloorDrawList, SameBrush, MaxLayerId + 3);

	return MaxLayerId + 3;
}
