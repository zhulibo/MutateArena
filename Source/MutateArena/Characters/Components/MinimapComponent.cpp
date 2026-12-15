#include "MinimapComponent.h"

#include "TimerManager.h"
#include "EngineUtils.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/App.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/GameStates/BaseGameState.h"

#if WITH_EDITOR
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#endif

UMinimapComponent::UMinimapComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UMinimapComponent::SetupCaptureComponents(USpringArmComponent* MinimapBoom, USceneCaptureComponent2D* MinimapCapture)
{
	MinimapBoom->SetRelativeRotation(FRotator(MinimapConstants::Pitch, 0.f, 0.f)); // 倾斜俯视视角
	MinimapBoom->TargetArmLength = MinimapConstants::ArmLength; // 透视投影下决定视野覆盖范围
	MinimapBoom->bDoCollisionTest = false; // 必须关闭，防止碰到天花板相机拉近
	MinimapBoom->bInheritPitch = false;
	MinimapBoom->bInheritRoll = false;
	MinimapBoom->bInheritYaw = true; // 如果设为 true，小地图会随着玩家视角旋转；如果设为 false，小地图固定上北下南

	MinimapCapture->ProjectionType = ECameraProjectionMode::Perspective; // 倾斜透视视角
	MinimapCapture->FOVAngle = MinimapConstants::FOV; // 视野角（视需求调整）
	MinimapCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR; // LDR 颜色直接给 UI 用最好
	MinimapCapture->bCaptureEveryFrame = false;
	MinimapCapture->bCaptureOnMovement = false;
	MinimapCapture->ShowFlags.SetLighting(true); // 使用真实光照渲染场景
	MinimapCapture->ShowFlags.SetDynamicShadows(true);
	MinimapCapture->ShowFlags.SetPostProcessing(true);
	MinimapCapture->ShowFlags.SetAtmosphere(true);
	MinimapCapture->ShowFlags.SetFog(true);
	MinimapCapture->ShowFlags.SetParticles(false);
	MinimapCapture->ShowFlags.SetSkeletalMeshes(false);
	MinimapCapture->ShowFlags.SetDecals(false); // 隐藏脚印、弹孔、血迹贴花
}

void UMinimapComponent::OnRegister()
{
	Super::OnRegister();

	BaseChar = Cast<ABaseCharacter>(GetOwner());
}

void UMinimapComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopCapture();

	Super::EndPlay(EndPlayReason);
}

void UMinimapComponent::StartCapture()
{
	// 显式同步小地图相机参数，防止蓝图中保存的旧覆盖值与 UI 投影公式不一致
	BaseChar->MinimapBoom->SetRelativeRotation(FRotator(MinimapConstants::Pitch, 0.f, 0.f));
	BaseChar->MinimapBoom->TargetArmLength = MinimapConstants::ArmLength;
	BaseChar->MinimapCapture->ProjectionType = ECameraProjectionMode::Perspective;
	BaseChar->MinimapCapture->FOVAngle = MinimapConstants::FOV;

	// TODO 每帧开启会导致骨骼网格体开启了Nanite的角色没有动画
	// BaseChar->MinimapCapture->bCaptureEveryFrame = true;

	BaseChar->MinimapCapture->bAlwaysPersistRenderingState = true; // 保留渲染状态（曝光/Lumen历史等）
	DeferredFrames = 0;
	AvgFrameTime = 0.0;
	GetWorld()->GetTimerManager().ClearTimer(MinimapDeferTimer);
	ScheduleNextCapture();
}

void UMinimapComponent::StopCapture()
{
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(MinimapUpdateTimer);
	TimerManager.ClearTimer(MinimapDeferTimer);
	DeferredFrames = 0;
	AvgFrameTime = 0.0;
}

void UMinimapComponent::ScheduleNextCapture()
{
	GetWorld()->GetTimerManager().SetTimer(MinimapUpdateTimer, this, &ThisClass::UpdateMinimapCapture, MinimapConstants::CaptureInterval, false);
}

void UMinimapComponent::UpdateMinimapCapture()
{
	UWorld* World = GetWorld();

#if WITH_EDITOR
	// 多窗口 PIE 共用同一张 RenderTarget，仅捕获当前活跃窗口避免闪烁
	if (World->WorldType == EWorldType::PIE && FSlateApplication::IsInitialized())
	{
		UGameViewportClient* ViewportClient = World->GetGameViewport();
		TSharedPtr<SViewport> ViewportWidget = ViewportClient ? ViewportClient->GetGameViewportWidget() : nullptr;
		TSharedPtr<SWindow> ViewportWindow = ViewportWidget.IsValid()
			? FSlateApplication::Get().FindWidgetWindow(ViewportWidget.ToSharedRef())
			: nullptr;
		if (!ViewportWindow.IsValid() || ViewportWindow != FSlateApplication::Get().GetActiveTopLevelWindow())
		{
			DeferredFrames = 0;
			AvgFrameTime = 0.0;
			ScheduleNextCapture();
			return;
		}
	}
#endif

	const double LastFrameTime = FApp::GetDeltaTime();
	const double CurrentFrameElapsed = FPlatformTime::Seconds() - FApp::GetCurrentTime();
	if (AvgFrameTime <= 0.0)
	{
		AvgFrameTime = LastFrameTime;
	}

	// 上一帧刚出现尖峰或本帧主线程已耗时过长时顺延到下一帧，最多顺延 MaxDeferFrames 帧
	const bool bLastFrameSpiked = LastFrameTime > MinimapConstants::MinDeferFrameTime
		&& LastFrameTime > AvgFrameTime * MinimapConstants::FrameSpikeRatio;
	const bool bCurrentFrameHeavy = CurrentFrameElapsed > MinimapConstants::MinDeferFrameTime
		&& CurrentFrameElapsed > AvgFrameTime * MinimapConstants::FrameElapsedRatio;
	if ((bLastFrameSpiked || bCurrentFrameHeavy) && DeferredFrames < MinimapConstants::MaxDeferFrames)
	{
		++DeferredFrames;
		MinimapDeferTimer = World->GetTimerManager().SetTimerForNextTick(this, &ThisClass::UpdateMinimapCapture);
		return;
	}

	DeferredFrames = 0;
	AvgFrameTime = FMath::Lerp(AvgFrameTime, LastFrameTime, 0.15);

	// 使用 MinimapCapture->HiddenActors 而不是组件的 bHiddenInSceneCapture，避免影响闪光弹的 SceneCapture
	auto& HiddenActors = BaseChar->MinimapCapture->HiddenActors;
	HiddenActors.Reset();

	// 隐藏场上所有角色（含 MetaHuman 毛发 Groom、OverheadWidget 及尸体）
	for (TActorIterator<ABaseCharacter> It(World); It; ++It)
	{
		HiddenActors.Add(*It);
	}

	// 隐藏所有装备，防止后续挂静态网格体配件时漏进小地图
	if (ABaseGameState* BaseGameState = World->GetGameState<ABaseGameState>())
	{
		for (AActor* Equipment : BaseGameState->AllEquipments)
		{
			if (IsValid(Equipment))
			{
				HiddenActors.Add(Equipment);
			}
		}
	}

	// 自动检测并隐藏遮挡玩家的屋顶：先判断是否处于屋顶下方或被相机视线遮挡，再按范围展开隐藏
	const FVector PlayerLoc = BaseChar->GetActorLocation();
	const FVector CaptureLoc = BaseChar->MinimapCapture->GetComponentLocation();
	const FVector UpEnd = PlayerLoc + FVector(0.f, 0.f, GameConstants::MapMaxHeight);

	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MinimapRoofTrace), false, BaseChar);

	// 仅隐藏整个模型底面高于玩家中心的静态物体，避免误隐藏落地的墙壁
	auto IsOverheadActor = [&PlayerLoc](const AActor* Actor)
	{
		return IsValid(Actor) && Actor->GetComponentsBoundingBox().Min.Z > PlayerLoc.Z;
	};

	bool bShouldHideRoof = false;
	FHitResult UpHit;
	if (World->LineTraceSingleByObjectType(UpHit, PlayerLoc, UpEnd, ObjParams, QueryParams) && IsOverheadActor(UpHit.GetActor()))
	{
		bShouldHideRoof = true;
	}
	else
	{
		TArray<FHitResult> CamLineHits;
		if (World->LineTraceMultiByObjectType(CamLineHits, PlayerLoc, CaptureLoc, ObjParams, QueryParams))
		{
			for (const FHitResult& Hit : CamLineHits)
			{
				if (IsOverheadActor(Hit.GetActor()))
				{
					bShouldHideRoof = true;
					break;
				}
			}
		}
	}

	if (bShouldHideRoof)
	{
		const FVector SweepStart = PlayerLoc + FVector(0.f, 0.f, 120.f);
		const FCollisionShape SweepBox = FCollisionShape::MakeBox(FVector(500.f, 500.f, 50.f));

		auto SweepAndHide = [&](const FVector& SweepEnd)
		{
			TArray<FHitResult> SweepHits;
			World->SweepMultiByObjectType(SweepHits, SweepStart, SweepEnd, FQuat::Identity, ObjParams, SweepBox, QueryParams);
			for (const FHitResult& Hit : SweepHits)
			{
				if (AActor* HitActor = Hit.GetActor(); IsOverheadActor(HitActor))
				{
					HiddenActors.AddUnique(HitActor);
				}
			}
		};

		SweepAndHide(UpEnd);
		SweepAndHide(CaptureLoc);
	}

	BaseChar->MinimapCapture->CaptureScene();
	ScheduleNextCapture();
}
