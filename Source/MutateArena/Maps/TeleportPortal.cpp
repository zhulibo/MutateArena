#include "TeleportPortal.h"

#include "MetaSoundSource.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ArrowComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Equipments/Equipment.h"

ATeleportPortal::ATeleportPortal()
{
	// 在 TG_PostUpdateWork 阶段更新（此时 PlayerCameraManager 已算完本帧最终相机姿态与 FOV，避免透视画面滞后一帧产生晃动）
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	PortalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalMesh"));
	PortalMesh->SetupAttachment(RootComponent);
	PortalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PortalMesh->SetCastShadow(false);

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(RootComponent);

	// 更改碰撞配置：隔离角色与高初速子弹的交互方式
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Overlap);
	TriggerBox->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldDynamic, ECollisionResponse::ECR_Overlap);
	TriggerBox->SetCollisionResponseToChannel(ECC::Projectile, ECollisionResponse::ECR_Block);

	ExitPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("ExitPoint"));
	ExitPoint->SetupAttachment(RootComponent);
	ExitPoint->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	ExitPoint->ArrowColor = FColor::Cyan;

	// 初始化循环音效组件
	PortalLoopAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("PortalLoopAudioComp"));
	PortalLoopAudioComp->SetupAttachment(RootComponent);
	// 禁用自动激活，我们可以在资源加载好之后手动播放
	PortalLoopAudioComp->bAutoActivate = false;
}

void ATeleportPortal::BeginPlay()
{
	Super::BeginPlay();

	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ATeleportPortal::OnOverlapBegin);

	if (PortalLoopSound)
	{
		PortalLoopAudioComp->SetSound(PortalLoopSound);
		PortalLoopAudioComp->Play();
	}

	InitPortalRenderResources();
}

void ATeleportPortal::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PortalCapture)
	{
		PortalCapture->TextureTarget = nullptr;
		PortalCapture->ClearHiddenComponents();
		PortalCapture->DestroyComponent();
		PortalCapture = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void ATeleportPortal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdatePortalCapture();
}

FTransform ATeleportPortal::GetPortalSurfaceTransform() const
{
	FVector SurfaceCenter = PortalMesh->GetComponentLocation();
	if (const UStaticMesh* SM = PortalMesh->GetStaticMesh())
	{
		SurfaceCenter = PortalMesh->GetComponentTransform().TransformPosition(SM->GetBoundingBox().GetCenter());
	}
	return FTransform(ExitPoint->GetComponentQuat(), SurfaceCenter, FVector::OneVector);
}

void ATeleportPortal::InitPortalRenderResources()
{
	PortalMID = PortalMesh->CreateAndSetMaterialInstanceDynamic(0);
	if (PortalMID)
	{
		PortalMID->SetVectorParameterValue(TEXT("PortalParams"), FLinearColor(1.f, 1.f, 0.f, SceneBrightness));
	}

	// 单向出口 / 未指定 TargetPortal 的传送门不分配 RenderTarget 与 SceneCapture，仅保留默认蓝边外观
	if (!TargetPortal)
	{
		return;
	}

	// 每扇门独立创建瞬态 HDR RenderTarget，支持同屏多扇门与多窗口 PIE 同时观察而不互相覆盖闪烁
	PortalRenderTarget = NewObject<UTextureRenderTarget2D>(this);
	PortalRenderTarget->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA16f;
	PortalRenderTarget->ClearColor = FLinearColor::Black;
	PortalRenderTarget->bAutoGenerateMips = false;
	PortalRenderTarget->InitAutoFormat(RenderTargetWidth, RenderTargetHeight);
	PortalRenderTarget->UpdateResourceImmediate(true);

	// 仅在运行时动态创建 PortalCapture，避免使用绝对坐标的相机图标停留在编辑器世界原点
	PortalCapture = NewObject<USceneCaptureComponent2D>(this, TEXT("PortalCapture"));
	PortalCapture->SetupAttachment(RootComponent);
	PortalCapture->SetAbsolute(true, true, true);
	PortalCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorHDR;
	PortalCapture->bCaptureEveryFrame = false;
	PortalCapture->bCaptureOnMovement = false;
	PortalCapture->bAlwaysPersistRenderingState = true;
	PortalCapture->bEnableClipPlane = true;
	PortalCapture->LODDistanceFactor = 1.5f;
	// 关闭会与主视口二次叠加或无意义的镜头后处理开销，保留 Lumen GI、阴影、雾效与半透明（体素烟雾/火焰/水面）
	PortalCapture->ShowFlags.SetMotionBlur(false);
	PortalCapture->ShowFlags.SetBloom(false);
	PortalCapture->ShowFlags.SetVignette(false);
	PortalCapture->ShowFlags.SetGrain(false);
	PortalCapture->ShowFlags.SetLensFlares(false);
	PortalCapture->ShowFlags.SetSeparateTranslucency(true);

	// 均衡档：显式启用 Lumen GI（SceneCapture 默认关闭）并降低质量/视野/追踪距离以减少冷启动与稳态帧耗；关闭第一遍 LocalExposure 避免阴影发灰；保持 Lumen 反射与硬件光追关闭
	PortalCapture->PostProcessBlendWeight = 1.f;
	PortalCapture->PostProcessSettings.bOverride_DynamicGlobalIlluminationMethod = true;
	PortalCapture->PostProcessSettings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
	PortalCapture->PostProcessSettings.bOverride_LumenSceneLightingQuality = true;
	PortalCapture->PostProcessSettings.LumenSceneLightingQuality = 0.5f;
	PortalCapture->PostProcessSettings.bOverride_LumenSceneDetail = true;
	PortalCapture->PostProcessSettings.LumenSceneDetail = 0.5f;
	PortalCapture->PostProcessSettings.bOverride_LumenSceneViewDistance = true;
	PortalCapture->PostProcessSettings.LumenSceneViewDistance = 3000.f;
	PortalCapture->PostProcessSettings.bOverride_LumenFinalGatherQuality = true;
	PortalCapture->PostProcessSettings.LumenFinalGatherQuality = 0.25f;
	PortalCapture->PostProcessSettings.bOverride_LumenMaxTraceDistance = true;
	PortalCapture->PostProcessSettings.LumenMaxTraceDistance = 3000.f;
	PortalCapture->PostProcessSettings.bOverride_LocalExposureHighlightContrastScale = true;
	PortalCapture->PostProcessSettings.LocalExposureHighlightContrastScale = 1.f;
	PortalCapture->PostProcessSettings.bOverride_LocalExposureShadowContrastScale = true;
	PortalCapture->PostProcessSettings.LocalExposureShadowContrastScale = 1.f;
	PortalCapture->RegisterComponent();

	PortalCapture->TextureTarget = PortalRenderTarget;

	if (PortalMID)
	{
		PortalMID->SetTextureParameterValue(TEXT("PortalTex"), PortalRenderTarget);
	}
}

void ATeleportPortal::UpdatePortalCapture()
{
	if (!PortalMID)
	{
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	if (!LocalPC || !LocalPC->PlayerCameraManager)
	{
		return;
	}

	const FMinimalViewInfo& CamView = LocalPC->PlayerCameraManager->GetCameraCacheView();
	const FVector CamLoc = CamView.Location;
	const FQuat CamQuat = CamView.Rotation.Quaternion();

	const FTransform EntrySurface = GetPortalSurfaceTransform();
	const FVector EntryCenter = EntrySurface.GetLocation();
	const FVector FrontNormal = EntrySurface.GetRotation().GetForwardVector();

	// 未连接 TargetPortal（如单向出口门）：正面显示暖橙色能量雾与暖橙边框（PortalParams.z = -2），背面显示纯灰（0）
	if (!TargetPortal)
	{
		const float TargetState = (FVector::DotProduct(CamLoc - EntryCenter, FrontNormal) > 0.f) ? -2.f : 0.f;
		if (!FMath::IsNearlyEqual(LastPortalState, TargetState))
		{
			LastPortalState = TargetState;
			PortalMID->SetVectorParameterValue(TEXT("PortalParams"), FLinearColor(1.f, 1.f, TargetState, SceneBrightness));
		}
		return;
	}

	if (!PortalCapture || !PortalRenderTarget)
	{
		return;
	}

	float TanHalfHFOV = FMath::Tan(FMath::DegreesToRadians(CamView.FOV * 0.5f));
	float TanHalfVFOV = TanHalfHFOV / (16.f / 9.f);

	// 直接从当前本地玩家视口投影矩阵读取精确的水平/垂直半视场正切，适配任意窗口宽高比与开镜缩放
	if (ULocalPlayer* LP = LocalPC->GetLocalPlayer())
	{
		FSceneViewProjectionData ProjData;
		if (LP->ViewportClient && LP->ViewportClient->Viewport && LP->GetProjectionData(LP->ViewportClient->Viewport, ProjData))
		{
			if (ProjData.ProjectionMatrix.M[0][0] > KINDA_SMALL_NUMBER && ProjData.ProjectionMatrix.M[1][1] > KINDA_SMALL_NUMBER)
			{
				TanHalfHFOV = 1.f / ProjData.ProjectionMatrix.M[0][0];
				TanHalfVFOV = 1.f / ProjData.ProjectionMatrix.M[1][1];
			}
		}
	}

	// 仅从正面（+ExitPoint 箭头朝向侧）观察时渲染对侧画面，背面直接跳过捕获并显示纯灰（0）
	if (FVector::DotProduct(CamLoc - EntryCenter, FrontNormal) <= 0.f)
	{
		if (!FMath::IsNearlyEqual(LastPortalState, 0.f))
		{
			LastPortalState = 0.f;
			PortalMID->SetVectorParameterValue(TEXT("PortalParams"), FLinearColor(1.f, 1.f, 0.f, SceneBrightness));
		}
		return;
	}

	const float Dist = FVector::Dist(CamLoc, EntryCenter);

	// 1. 距离裁剪与平滑过渡（>= MaxRenderDistance 时停止捕获并显示深蓝能量雾 + 蓝色边框，PortalParams.z = -1）
	if (Dist >= MaxRenderDistance)
	{
		if (!FMath::IsNearlyEqual(LastPortalState, -1.f))
		{
			LastPortalState = -1.f;
			PortalMID->SetVectorParameterValue(TEXT("PortalParams"), FLinearColor(1.f, 1.f, -1.f, SceneBrightness));
		}
		return;
	}

	// 避免玩家从门后绕到门前且恰好被视锥/遮挡剔除时仍停留在背面纯灰状态
	auto EnsureFrontDormant = [this]()
	{
		if (FMath::IsNearlyZero(LastPortalState) || LastPortalState < -100.f)
		{
			LastPortalState = -1.f;
			PortalMID->SetVectorParameterValue(TEXT("PortalParams"), FLinearColor(1.f, 1.f, -1.f, SceneBrightness));
		}
	};

	const float LiveAlpha = 1.f - FMath::Clamp((Dist - FadeStartDistance) / FMath::Max(MaxRenderDistance - FadeStartDistance, 1.f), 0.f, 1.f);

	// 2. 五平面包围球视锥裁剪（保证快速甩枪转头进入画面首帧即捕获，无 1 帧黑屏闪切）
	const float BoundsRadius = PortalMesh->Bounds.SphereRadius + 15.f;
	const FTransform CamTransform(CamQuat, CamLoc, FVector::OneVector);
	const FVector ViewPos = CamTransform.InverseTransformPositionNoScale(EntryCenter);

	if (ViewPos.X < -BoundsRadius)
	{
		EnsureFrontDormant();
		return;
	}

	const float MaxHalfWidth = ViewPos.X * TanHalfHFOV + BoundsRadius * FMath::Sqrt(1.f + TanHalfHFOV * TanHalfHFOV);
	if (FMath::Abs(ViewPos.Y) > MaxHalfWidth)
	{
		EnsureFrontDormant();
		return;
	}

	const float MaxHalfHeight = ViewPos.X * TanHalfVFOV + BoundsRadius * FMath::Sqrt(1.f + TanHalfVFOV * TanHalfVFOV);
	if (FMath::Abs(ViewPos.Z) > MaxHalfHeight)
	{
		EnsureFrontDormant();
		return;
	}

	// 3. 隔墙完全被遮挡且不在近处时直接跳过捕获，避免多门在视野内但被墙挡住时仍周期性触发 Lumen 造成卡顿
	const bool bVisibleOnScreen = PortalMesh->WasRecentlyRendered(0.12f);
	if (!bVisibleOnScreen && Dist > 200.f)
	{
		EnsureFrontDormant();
		return;
	}

	// 4. 将主视口相机通过入口平面 -> Yaw 180° -> 出口平面做纯刚体等距映射
	const FTransform ExitSurface = TargetPortal->GetPortalSurfaceTransform();
	const FQuat Flip180(FRotator(0.f, 180.f, 0.f));

	const FVector LocalCamPos = EntrySurface.InverseTransformPositionNoScale(CamLoc);
	const FVector FlippedCamPos = Flip180.RotateVector(LocalCamPos);
	const FVector PortalCamLoc = ExitSurface.TransformPositionNoScale(FlippedCamPos);

	const FQuat LocalCamQuat = EntrySurface.GetRotation().Inverse() * CamQuat;
	const FQuat PortalCamQuat = ExitSurface.GetRotation() * (Flip180 * LocalCamQuat);

	PortalCapture->SetWorldLocationAndRotation(PortalCamLoc, PortalCamQuat);

	// 5. 设置出口平面硬件裁剪面，裁掉目标传送门背后的墙体与门洞前贴花
	const FVector OutwardNormal = ExitSurface.GetRotation().GetForwardVector();
	const float PlaneDist = FVector::DotProduct(ExitSurface.GetLocation() - PortalCamLoc, OutwardNormal);

	PortalCapture->bEnableClipPlane = (PlaneDist > 2.f);
	PortalCapture->ClipPlaneNormal = OutwardNormal;
	PortalCapture->ClipPlaneBase = ExitSurface.GetLocation() + OutwardNormal * ClipPlaneOffset;

	// 6. 精确匹配 SceneCapture 视场角与屏幕空间 UV 缩放（同宽高比下与主相机 FOV 1:1 一致，非同比例时自动按投影矩阵裁切无拉伸）
	float XAxisMul = 1.f;
	float YAxisMul = 1.f;
	if (RenderTargetWidth > RenderTargetHeight)
	{
		YAxisMul = static_cast<float>(RenderTargetWidth) / static_cast<float>(RenderTargetHeight);
	}
	else
	{
		XAxisMul = static_cast<float>(RenderTargetHeight) / static_cast<float>(RenderTargetWidth);
	}

	const float DesiredTanBase = FMath::Max(TanHalfHFOV * XAxisMul, TanHalfVFOV * YAxisMul);
	const float CaptureFOV = FMath::Clamp(FMath::RadiansToDegrees(2.f * FMath::Atan(DesiredTanBase)), 10.f, 165.f);
	PortalCapture->FOVAngle = CaptureFOV;

	const float ActualTanBase = FMath::Tan(FMath::DegreesToRadians(CaptureFOV * 0.5f));
	const float TanPortalX = ActualTanBase / XAxisMul;
	const float TanPortalY = ActualTanBase / YAxisMul;
	const float UVScaleX = TanHalfHFOV / TanPortalX;
	const float UVScaleY = TanHalfVFOV / TanPortalY;

	const float PortalState = 1.f + LiveAlpha;
	LastPortalState = PortalState;
	PortalMID->SetVectorParameterValue(TEXT("PortalParams"), FLinearColor(UVScaleX, UVScaleY, PortalState, SceneBrightness));

	// 7. 仅在该 PortalCapture 中隐藏目标传送门自身网格以及本地玩家悬浮的 1P 手臂/武器（不改动 bHiddenInSceneCapture 以免影响闪光弹截屏）
	PortalCapture->ClearHiddenComponents();
	if (TargetPortal->PortalMesh)
	{
		PortalCapture->HideComponent(TargetPortal->PortalMesh);
	}

	if (ABaseCharacter* ViewChar = Cast<ABaseCharacter>(LocalPC->GetViewTarget()))
	{
		if (ViewChar->Mesh1P)
		{
			PortalCapture->HideComponent(ViewChar->Mesh1P);
		}

		TArray<AActor*> AttachedActors;
		ViewChar->GetAttachedActors(AttachedActors);
		for (AActor* Attached : AttachedActors)
		{
			if (AEquipment* Equip = Cast<AEquipment>(Attached))
			{
				if (Equip->EquipmentMesh1P)
				{
					PortalCapture->HideComponent(Equip->EquipmentMesh1P);
				}
			}
		}
	}

	PortalCapture->CaptureScene();
}

bool ATeleportPortal::TryTeleportActor(AActor* ActorToTeleport)
{
	if (!TargetPortal || !ActorToTeleport)
	{
		return false;
	}

	float CurrentTime = GetWorld()->GetTimeSeconds();
	TWeakObjectPtr<AActor> WeakOtherActor(ActorToTeleport);

	// 1. 自动清理已销毁对象的指针或已过期的冷却记录，防止高频子弹导致 Map 无限膨胀
	for (auto It = ActorTeleportCooldowns.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || (CurrentTime - It.Value() >= TeleportCooldown))
		{
			It.RemoveCurrent();
		}
	}

	// 2. 检查当前进入的 Actor 是否还在冷却中
	if (ActorTeleportCooldowns.Contains(WeakOtherActor))
	{
		return false;
	}

	// 在执行 TeleportTo 触发同步 Overlap 之前，提前锁定双方传送门的冷却 防止传送瞬间目标传送门再次触发导致无限递归栈溢出
	this->ActorTeleportCooldowns.Add(WeakOtherActor, CurrentTime);
	TargetPortal->ActorTeleportCooldowns.Add(WeakOtherActor, CurrentTime);

	// 预先计算好进出传送门的空间转换变量，供所有类型的传送对象共用
	FTransform EntryTransform = this->ExitPoint->GetComponentTransform();
	FTransform ExitTransform = TargetPortal->ExitPoint->GetComponentTransform();
	// 构建一个 Yaw 轴旋转 180 度的四元数，用于翻转进出门的朝向关系
	FQuat Flip180 = FQuat(FRotator(0.f, 180.f, 0.f));

	// 定义一个向前推出的安全距离，防止强行传送后物体边缘卡在墙壁内部
	float SafePushOffset = 40.f;
	FVector ForwardPush = ExitTransform.GetRotation().GetForwardVector() * SafePushOffset;

	bool bHasTeleported = false;

	// ------------------- [类型1：角色传送] -------------------
	if (ACharacter* OverlappingCharacter = Cast<ACharacter>(ActorToTeleport))
	{
		if (!HasAuthority()) return false;

		// 处理角色的速度向量转换 (保持动量方向正确)
		if (UCharacterMovementComponent* MovementComp = OverlappingCharacter->GetCharacterMovement())
		{
			FVector CurrentVelocity = MovementComp->Velocity;
			FVector LocalVelocity = EntryTransform.InverseTransformVectorNoScale(CurrentVelocity);
			FVector FlippedLocalVelocity = Flip180.RotateVector(LocalVelocity);
			FVector NewVelocity = ExitTransform.TransformVectorNoScale(FlippedLocalVelocity);

			MovementComp->Velocity = NewVelocity;
		}

		// 处理角色的身体朝向转换
		FQuat ActorOldRot = OverlappingCharacter->GetActorQuat();
		FQuat ActorLocalRot = EntryTransform.GetRotation().Inverse() * ActorOldRot;
		FQuat ActorNewRot = ExitTransform.GetRotation() * (Flip180 * ActorLocalRot);

		// 计算角色目标位置时，向出口前方偏移一点
		FVector DestLocation = ExitTransform.GetLocation() + ForwardPush / 2.f; // 角色胶囊体较大传的远，除以2
		OverlappingCharacter->TeleportTo(DestLocation, ActorNewRot.Rotator());

		// 处理控制器的视角指向 (ControlRotation)
		if (APlayerController* PC = Cast<APlayerController>(OverlappingCharacter->GetController()))
		{
			FQuat PCOldRot = PC->GetControlRotation().Quaternion();
			FQuat PCLocalRot = EntryTransform.GetRotation().Inverse() * PCOldRot;
			FRotator PCNewRot = (ExitTransform.GetRotation() * (Flip180 * PCLocalRot)).Rotator();

			PC->SetControlRotation(PCNewRot);
			// 强制下发 RPC 到客户端，防止客户端视角被本地输入覆盖拉扯
			PC->ClientSetRotation(PCNewRot);
		}

		bHasTeleported = true;
	}
	// ------------------- [类型2：实体子弹和投掷物传送] -------------------
	else if (UProjectileMovementComponent* ProjMovement = ActorToTeleport->FindComponentByClass<UProjectileMovementComponent>())
	{
		// 转换抛射物的相对位置 (通过计算相对于入口的空间偏移，镜像映射到出口空间)
		FVector ActorOldLocation = ActorToTeleport->GetActorLocation();
		FVector LocalLocation = EntryTransform.InverseTransformPosition(ActorOldLocation);
		FVector FlippedLocalLocation = Flip180.RotateVector(LocalLocation);

		// 在最终世界坐标的基础上，叠加向前的安全偏移量
		FVector NewLocation = ExitTransform.TransformPosition(FlippedLocalLocation) + ForwardPush;

		// 转换抛射物的速度向量（若因撞击被底层清零，则采用朝向与初速恢复）
		FVector CurrentVelocity = ProjMovement->Velocity;
		if (CurrentVelocity.IsNearlyZero())
		{
			CurrentVelocity = ActorToTeleport->GetActorForwardVector() * ProjMovement->InitialSpeed;
		}

		FVector LocalVelocity = EntryTransform.InverseTransformVectorNoScale(CurrentVelocity);
		FVector FlippedLocalVelocity = Flip180.RotateVector(LocalVelocity);
		FVector NewVelocity = ExitTransform.TransformVectorNoScale(FlippedLocalVelocity);

		ProjMovement->Velocity = NewVelocity;

		// 转换抛射物 Actor 的朝向
		FQuat ActorOldRot = ActorToTeleport->GetActorQuat();
		FQuat ActorLocalRot = EntryTransform.GetRotation().Inverse() * ActorOldRot;
		FQuat ActorNewRot = ExitTransform.GetRotation() * (Flip180 * ActorLocalRot);

		// 传送抛射物到映射后的精确世界空间坐标
		ActorToTeleport->TeleportTo(NewLocation, ActorNewRot.Rotator(), false, true);

		bHasTeleported = true;
	}
	// ------------------- [类型3：纯物理模拟对象传送（如弹壳、物理碎片）] -------------------
	else if (UPrimitiveComponent* PrimComp = Cast<UPrimitiveComponent>(ActorToTeleport->GetRootComponent()))
	{
		if (PrimComp->IsSimulatingPhysics())
		{
			// 获取当前的物理属性和世界坐标
			FVector ActorOldLocation = ActorToTeleport->GetActorLocation();
			FVector CurrentLinVel = PrimComp->GetPhysicsLinearVelocity();
			FVector CurrentAngVel = PrimComp->GetPhysicsAngularVelocityInDegrees();

			// 转换物理对象的相对位置
			FVector LocalLocation = EntryTransform.InverseTransformPosition(ActorOldLocation);
			FVector FlippedLocalLocation = Flip180.RotateVector(LocalLocation);

			// 叠加向前的安全偏移量
			FVector NewLocation = ExitTransform.TransformPosition(FlippedLocalLocation) + ForwardPush;

			// 转换线速度
			FVector LocalLinVel = EntryTransform.InverseTransformVectorNoScale(CurrentLinVel);
			FVector FlippedLocalLinVel = Flip180.RotateVector(LocalLinVel);
			FVector NewLinVel = ExitTransform.TransformVectorNoScale(FlippedLocalLinVel);

			// 转换角速度
			FVector LocalAngVel = EntryTransform.InverseTransformVectorNoScale(CurrentAngVel);
			FVector FlippedLocalAngVel = Flip180.RotateVector(LocalAngVel);
			FVector NewAngVel = ExitTransform.TransformVectorNoScale(FlippedLocalAngVel);

			// 转换 Actor 的朝向
			FQuat ActorOldRot = ActorToTeleport->GetActorQuat();
			FQuat ActorLocalRot = EntryTransform.GetRotation().Inverse() * ActorOldRot;
			FQuat ActorNewRot = ExitTransform.GetRotation() * (Flip180 * ActorLocalRot);

			// 传送物理对象到映射后的精确世界空间坐标
			ActorToTeleport->TeleportTo(NewLocation, ActorNewRot.Rotator(), false, true);

			// 传送后，重新强制赋予计算好的新线速度和角速度
			PrimComp->SetPhysicsLinearVelocity(NewLinVel);
			PrimComp->SetPhysicsAngularVelocityInDegrees(NewAngVel);

			bHasTeleported = true;
		}
	}

	// 【容错处理】：如果最终因为类型不匹配等原因没有发生实际传送，需回退冷却状态
	if (!bHasTeleported)
	{
		this->ActorTeleportCooldowns.Remove(WeakOtherActor);
		TargetPortal->ActorTeleportCooldowns.Remove(WeakOtherActor);
		return false;
	}

	return true;
}

void ATeleportPortal::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                                     bool bFromSweep, const FHitResult& SweepResult)
{
	TryTeleportActor(OtherActor);
}
