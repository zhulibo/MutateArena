#include "Minimap.h"
#include "MinimapIcon.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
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

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.AddUObject(this, &UMinimap::UpdateTeammateIcons);
		UISubsystem->OnLocalTeamChange.AddWeakLambda(this, [this](ETeam Team)
		{
			UpdateTeammateIcons();
		});
	}
}

void UMinimap::NativeConstruct()
{
	Super::NativeConstruct();
}

void UMinimap::NativeDestruct()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.RemoveAll(this);
		UISubsystem->OnLocalTeamChange.RemoveAll(this);
	}

	Super::NativeDestruct();
}

void UMinimap::UpdateTeammateIcons()
{
	ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	ABasePlayerState* LocalPS = GetOwningPlayerState<ABasePlayerState>();
	if (!BaseGameState || !LocalPS || !IconWidgetClass || !IconContainer) return;

	// 初始化本地玩家图标
	if (!LocalPlayerIcon)
	{
		LocalPlayerIcon = CreateWidget<UMinimapIcon>(GetWorld(), IconWidgetClass);
		if (LocalPlayerIcon)
		{
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(IconContainer->AddChild(LocalPlayerIcon)))
			{
				CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f));
				CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
				CanvasSlot->SetSize(FVector2D(MinimapConstants::IconSize, MinimapConstants::IconSize));
				CanvasSlot->SetPosition(FVector2D(0.f, 0.f));
			}
			LocalPlayerIcon->UpdateIconAppearance(true, Colors::Blue);
			LocalPlayerIcon->SetRenderTransformAngle(0.f);
			LocalPlayerIcon->SetRenderOpacity(1.0f);
		}
	}

	// 获取并更新队友列表
	TArray<ABasePlayerState*> TeammateStates;
	BaseGameState->GetPlayerStates(LocalPS->Team, TeammateStates);
	TSet<ABasePlayerState*> CurrentTeammates;

	for (ABasePlayerState* PS : TeammateStates)
	{
		if (!PS || PS == LocalPS) continue;

		CurrentTeammates.Add(PS);

		// 添加新队友的图标
		if (!TeammateIconMap.Contains(PS))
		{
			if (UMinimapIcon* NewIcon = CreateWidget<UMinimapIcon>(GetWorld(), IconWidgetClass))
			{
				if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(IconContainer->AddChild(NewIcon)))
				{
					CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f));
					CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
					CanvasSlot->SetSize(FVector2D(MinimapConstants::IconSize, MinimapConstants::IconSize));
					CanvasSlot->SetPosition(FVector2D(0.f, 0.f));
				}
				TeammateIconMap.Add(PS, NewIcon);
			}
		}
	}

	// 移除已不在队伍中的玩家图标
	for (auto It = TeammateIconMap.CreateIterator(); It; ++It)
	{
		if (!CurrentTeammates.Contains(It.Key()))
		{
			if (UMinimapIcon* IconToRemove = It.Value())
			{
				IconToRemove->RemoveFromParent();
			}
			It.RemoveCurrent();
		}
	}
}

void UMinimap::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	APlayerController* PC = GetOwningPlayer();
	ABasePlayerState* LocalPS = GetOwningPlayerState<ABasePlayerState>();
	if (!PC || !LocalPS) return;

	APawn* LocalPawn = PC->GetPawn();

	// 获取本地玩家状态
	bool bIsLocalAlive = false;
	bool bIsLocalImmune = false;

	if (ABaseCharacter* LocalChar = Cast<ABaseCharacter>(LocalPawn))
	{
		bIsLocalAlive = !LocalChar->bIsDead;
		if (AHumanCharacter* HumanChar = Cast<AHumanCharacter>(LocalChar))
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

	// 更新本地玩家图标UI
	if (LocalPlayerIcon)
	{
		if (bIsLocalAlive)
		{
			LocalPlayerIcon->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			const FLinearColor LocalColor = bIsLocalImmune ? Colors::Yellow : Colors::Blue;
			LocalPlayerIcon->UpdateIconAppearance(true, LocalColor);
		}
		else
		{
			LocalPlayerIcon->SetVisibility(ESlateVisibility::Hidden);
		}
	}

	// 雾天隐藏其他玩家图标，仅保留本地玩家自身图标
	if (ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>())
	{
		if (BaseGameState->EnvironmentManager && BaseGameState->EnvironmentManager->IsEnvironmentActive(TAG_STATE_ENV_FOG))
		{
			for (const auto& Pair : TeammateIconMap)
			{
				if (Pair.Value)
				{
					Pair.Value->SetVisibility(ESlateVisibility::Hidden);
				}
			}
			return;
		}
	}

	// 小地图数学计算常量
	constexpr float UIMapHalfSize = MinimapConstants::UISize * 0.5f;
	static const float MaxWorldDistSq = FMath::Square(CalcMaxCornerWorldDist() * MinimapConstants::EdgeClampRadiusScale);
	const float TanHalfFOV = FMath::Tan(FMath::DegreesToRadians(MinimapConstants::FOV * 0.5f));

	// 按小地图相机倾角与臂长构建透视投影基向量和相机世界坐标
	const FRotationMatrix MinimapCamMat(FRotator(MinimapConstants::Pitch, SelfRot.Yaw, 0.f));
	const FVector CamForward = MinimapCamMat.GetUnitAxis(EAxis::X);
	const FVector CamRight = MinimapCamMat.GetUnitAxis(EAxis::Y);
	const FVector CamUp = MinimapCamMat.GetUnitAxis(EAxis::Z);
	const FVector CamLoc = SelfLoc - CamForward * MinimapConstants::ArmLength;

	// 遍历更新队友图标
	for (auto It = TeammateIconMap.CreateIterator(); It; ++It)
	{
		ABasePlayerState* PS = It.Key();
		UMinimapIcon* Icon = It.Value();
		if (!PS || !Icon) continue;

		APawn* TeammatePawn = PS->GetPawn();

		// 队友状态检测
		bool bIsTeammateAlive = false;
		bool bIsTeammateImmune = false;

		if (ABaseCharacter* TeammateChar = Cast<ABaseCharacter>(TeammatePawn))
		{
			bIsTeammateAlive = !TeammateChar->bIsDead;
			if (AHumanCharacter* HumanTeammate = Cast<AHumanCharacter>(TeammateChar))
			{
				bIsTeammateImmune = HumanTeammate->IsImmune();
			}
		}

		if (!TeammatePawn || !bIsTeammateAlive)
		{
			Icon->SetVisibility(ESlateVisibility::Hidden);
			continue;
		}

		// 距离与相对位置计算（先按中心到最远角的水平世界距离倍率剔除，再做相机透视投影）
		const FVector TeammateLoc = TeammatePawn->GetActorLocation();
		if (FVector::DistSquared2D(TeammateLoc, SelfLoc) > MaxWorldDistSq)
		{
			Icon->SetVisibility(ESlateVisibility::Hidden);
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

		Icon->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		// 更新颜色与外观
		const FLinearColor TargetColor = bIsTeammateImmune ? Colors::Yellow : ((PS->Team == LocalPS->Team) ? Colors::Blue : Colors::Red);
		Icon->UpdateIconAppearance(bSameFloor, TargetColor);

		// 限制在小地图边框内
		const float MaxAbsPos = FMath::Max(FMath::Abs(UIPos.X), FMath::Abs(UIPos.Y));
		if (MaxAbsPos > UIMapHalfSize)
		{
			UIPos *= (UIMapHalfSize / MaxAbsPos);
			Icon->SetRenderOpacity(0.5f);
		}
		else
		{
			Icon->SetRenderOpacity(1.0f);
		}

		// 应用坐标和旋转
		Icon->SetRenderTranslation(UIPos);
		Icon->SetRenderTransformAngle(TeammatePawn->GetActorRotation().Yaw - SelfRot.Yaw);
	}
}
