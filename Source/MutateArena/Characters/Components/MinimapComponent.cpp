#include "MinimapComponent.h"

#include "TimerManager.h"
#include "EngineUtils.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/System/FrameBudgetSubsystem.h"

#if WITH_EDITOR
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "MutateArena/System/DevSetting.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#endif

bool UMinimapComponent::IsMinimapEnabled(const UWorld* World)
{
#if WITH_EDITOR
	if (World && World->WorldType == EWorldType::PIE)
	{
		if (const UDevSetting* DevSetting = GetDefault<UDevSetting>())
		{
			return DevSetting->bEnableMinimap;
		}
	}
#endif
	return true;
}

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
	MinimapBoom->PrimaryComponentTick.bStartWithTickEnabled = false; // 非本地角色默认关闭吊臂 Tick，仅本地启动捕获时开启

	MinimapCapture->ProjectionType = ECameraProjectionMode::Perspective; // 倾斜透视视角
	MinimapCapture->FOVAngle = MinimapConstants::FOV; // 视野角（视需求调整）
	MinimapCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR; // LDR 颜色直接给 UI 用最好
	MinimapCapture->bCaptureEveryFrame = false;
	MinimapCapture->bCaptureOnMovement = false;
	MinimapCapture->bEnableClipPlane = false;
	MinimapCapture->LODDistanceFactor = MinimapConstants::CaptureLODDistanceFactor;
	MinimapCapture->MaxViewDistanceOverride = MinimapConstants::CaptureMaxViewDistance;
	MinimapCapture->ShowFlags.SetLighting(true); // 使用真实光照渲染场景
	MinimapCapture->ShowFlags.SetPostProcessing(true); // 保留色调映射与曝光避免过曝/发灰
	MinimapCapture->ShowFlags.SetAtmosphere(true);
	MinimapCapture->ShowFlags.SetFog(true);
	MinimapCapture->ShowFlags.SetDynamicShadows(true);
	MinimapCapture->ShowFlags.SetLumenGlobalIllumination(false);
	MinimapCapture->ShowFlags.SetLumenReflections(false);
	MinimapCapture->ShowFlags.SetScreenSpaceReflections(false);
	MinimapCapture->ShowFlags.SetAmbientOcclusion(false);
	MinimapCapture->ShowFlags.SetVolumetricFog(false);
	MinimapCapture->ShowFlags.SetBloom(false);
	MinimapCapture->ShowFlags.SetMotionBlur(false);
	MinimapCapture->ShowFlags.SetTemporalAA(false);
	MinimapCapture->ShowFlags.SetAntiAliasing(false);
	MinimapCapture->ShowFlags.SetParticles(false);
	MinimapCapture->ShowFlags.SetSkeletalMeshes(false);
	MinimapCapture->ShowFlags.SetHair(false); // 隐藏 MetaHuman 毛发（Groom）
	MinimapCapture->ShowFlags.SetWidgetComponents(false); // 隐藏头顶血条（OverheadWidget）
	MinimapCapture->ShowFlags.SetDecals(false); // 隐藏脚印、弹孔、血迹贴花
	MinimapCapture->PostProcessBlendWeight = 1.f;
	MinimapCapture->PostProcessSettings.bOverride_DynamicGlobalIlluminationMethod = true;
	MinimapCapture->PostProcessSettings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	MinimapCapture->PostProcessSettings.bOverride_ReflectionMethod = true;
	MinimapCapture->PostProcessSettings.ReflectionMethod = EReflectionMethod::None;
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
	if (!IsMinimapEnabled(GetWorld()))
	{
		StopCapture();
		return;
	}

	if (!BaseChar || !BaseChar->MinimapBoom || !BaseChar->MinimapCapture) return;

	// 显式同步小地图相机与 ShowFlags 参数，防止蓝图中保存的旧覆盖值不一致
	SetupCaptureComponents(BaseChar->MinimapBoom, BaseChar->MinimapCapture);
	BaseChar->MinimapBoom->SetComponentTickEnabled(true);
	BaseChar->MinimapCapture->bEnableClipPlane = false;
	BaseChar->MinimapCapture->HiddenActors.Reset();
	BaseChar->MinimapCapture->HiddenComponents.Reset();
	BaseChar->MinimapCapture->bAlwaysPersistRenderingState = true; // 保留渲染状态（曝光/Lumen历史等）
	bHasCapturedOnce = false;
	LastCaptureTime = 0.0;
	DeferredFrames = 0;
	GetWorld()->GetTimerManager().ClearTimer(MinimapDeferTimer);
	ScheduleNextCapture();
}

void UMinimapComponent::StopCapture()
{
	if (BaseChar && BaseChar->MinimapBoom)
	{
		BaseChar->MinimapBoom->SetComponentTickEnabled(false);
	}
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		TimerManager.ClearTimer(MinimapUpdateTimer);
		TimerManager.ClearTimer(MinimapDeferTimer);
	}
	bHasCapturedOnce = false;
	DeferredFrames = 0;
}

void UMinimapComponent::ScheduleNextCapture()
{
	GetWorld()->GetTimerManager().SetTimer(MinimapUpdateTimer, this, &ThisClass::UpdateMinimapCapture, 1.f / MinimapConstants::CaptureFPS, false);
}

void UMinimapComponent::UpdateMinimapCapture()
{
	if (!IsMinimapEnabled(GetWorld())) return;

	UWorld* World = GetWorld();
	if (!World || !BaseChar || !BaseChar->MinimapCapture) return;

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
			bHasCapturedOnce = false;
			DeferredFrames = 0;
			ScheduleNextCapture();
			return;
		}
	}
#endif

	const FVector PlayerLoc = BaseChar->GetActorLocation();
	const float CurrentYaw = BaseChar->GetActorRotation().Yaw;
	const double Now = World->GetTimeSeconds();
	if (bHasCapturedOnce
		&& FVector::DistSquared(PlayerLoc, LastCapturedLoc) < MinimapConstants::CaptureMoveThresholdSq
		&& FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, LastCapturedYaw)) < MinimapConstants::CaptureYawThresholdDeg
		&& (Now - LastCaptureTime) < MinimapConstants::CaptureMaxIdleSeconds)
	{
		DeferredFrames = 0;
		ScheduleNextCapture();
		return;
	}

	// 当前帧繁忙或同帧重任务槽位已满时顺延到下一帧，最多顺延 MaxDeferFrames 帧
	if (UFrameBudgetSubsystem* FrameBudget = World->GetSubsystem<UFrameBudgetSubsystem>())
	{
		if (!FrameBudget->TryAcquireHeavyTaskSlot())
		{
			if (DeferredFrames < MinimapConstants::MaxDeferFrames)
			{
				++DeferredFrames;
				MinimapDeferTimer = World->GetTimerManager().SetTimerForNextTick(this, &ThisClass::UpdateMinimapCapture);
				return;
			}
			FrameBudget->NotifyHeavyTaskExecuted();
		}
	}

	DeferredFrames = 0;

	const FVector CaptureLoc = BaseChar->MinimapCapture->GetComponentLocation();
	UpdateHiddenActorsAndOccluders(World, PlayerLoc, CaptureLoc);

	BaseChar->MinimapCapture->CaptureScene();
	bHasCapturedOnce = true;
	LastCapturedLoc = PlayerLoc;
	LastCapturedYaw = CurrentYaw;
	LastCaptureTime = Now;
	ScheduleNextCapture();
}

void UMinimapComponent::UpdateHiddenActorsAndOccluders(UWorld* World, const FVector& PlayerLoc, const FVector& CaptureLoc)
{
	USceneCaptureComponent2D* Capture = BaseChar->MinimapCapture;
	Capture->bEnableClipPlane = false;
	Capture->HiddenActors.Reset();
	Capture->HiddenComponents.Reset();

	// 隐藏场上所有角色（含存活玩家、尸体、测试角色及 MetaHuman 毛发/血条）和全部装备，避免其 bCastHiddenShadow 在小地图地面投射阴影；不影响主相机 1P 阴影
	for (TActorIterator<ABaseCharacter> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			Capture->HiddenActors.AddUnique(*It);
		}
	}

	if (ABaseGameState* BaseGameState = World->GetGameState<ABaseGameState>())
	{
		for (AActor* Equipment : BaseGameState->AllEquipments)
		{
			if (IsValid(Equipment))
			{
				Capture->HiddenActors.AddUnique(Equipment);
			}
		}
	}

	// 兜底隐藏本地角色递归挂载的其他子 Actor（如未登记到 AllEquipments 的配件）
	TArray<AActor*> AttachedActors;
	BaseChar->GetAttachedActors(AttachedActors, false, true);
	for (AActor* Attached : AttachedActors)
	{
		if (IsValid(Attached))
		{
			Capture->HiddenActors.AddUnique(Attached);
		}
	}

	// 只隐藏命中的静态遮挡物组件（非全图水平 Z 裁剪），避免切掉周围高台与未遮挡建筑
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MinimapOccluderTrace), false, BaseChar);

	auto IsLandscapeComp = [](const UPrimitiveComponent* Comp)
	{
		return Comp && Comp->GetClass()->GetName().Contains(TEXT("Landscape"));
	};

	// 仅底面高于玩家中心的组件视为悬空屋顶/桥面，供 Sweep 展开时使用，避免误藏落地墙壁
	auto IsOverheadComp = [&PlayerLoc, &IsLandscapeComp](const UPrimitiveComponent* Comp)
	{
		return Comp && !IsLandscapeComp(Comp) && Comp->Bounds.GetBox().Min.Z > PlayerLoc.Z;
	};

	bool bShouldSweepRoof = false;
	TArray<FHitResult> Hits;
	auto CollectOccludingComponents = [&](const FVector& Start, const FVector& End, bool bIsUpTrace)
	{
		Hits.Reset();
		if (!World->LineTraceMultiByObjectType(Hits, Start, End, ObjParams, QueryParams))
		{
			return;
		}

		for (const FHitResult& Hit : Hits)
		{
			UPrimitiveComponent* HitComp = Hit.GetComponent();
			if (!HitComp || Hit.ImpactPoint.Z < PlayerLoc.Z + MinimapConstants::OccluderMinHeightAbovePlayer)
			{
				continue;
			}
			if (IsLandscapeComp(HitComp))
			{
				continue;
			}
			Capture->HiddenComponents.AddUnique(HitComp);
			if (bIsUpTrace || IsOverheadComp(HitComp))
			{
				bShouldSweepRoof = true;
			}
		}
	};

	const FVector UpStart = PlayerLoc + FVector(0.f, 0.f, 40.f);
	const FVector UpEnd = PlayerLoc + FVector(0.f, 0.f, GameConstants::MapMaxHeight);
	const FVector CamTraceStart = PlayerLoc + FVector(0.f, 0.f, 80.f);

	CollectOccludingComponents(UpStart, UpEnd, true);
	CollectOccludingComponents(CamTraceStart, CaptureLoc, false);

	// 命中头顶遮挡或悬空屋顶时，按范围展开 Sweep 隐藏相邻拼接的悬空屋顶板，防止多块屋顶漏藏
	if (bShouldSweepRoof)
	{
		const FVector SweepStart = PlayerLoc + FVector(0.f, 0.f, 120.f);
		const FCollisionShape SweepBox = FCollisionShape::MakeBox(FVector(500.f, 500.f, 50.f));

		auto SweepAndHideOverhead = [&](const FVector& SweepEnd)
		{
			Hits.Reset();
			World->SweepMultiByObjectType(Hits, SweepStart, SweepEnd, FQuat::Identity, ObjParams, SweepBox, QueryParams);
			for (const FHitResult& Hit : Hits)
			{
				if (UPrimitiveComponent* HitComp = Hit.GetComponent(); IsOverheadComp(HitComp))
				{
					Capture->HiddenComponents.AddUnique(HitComp);
				}
			}
		};

		SweepAndHideOverhead(UpEnd);
		SweepAndHideOverhead(CaptureLoc);
	}
}
