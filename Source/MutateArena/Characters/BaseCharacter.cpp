#include "BaseCharacter.h"

#include "SpectatorCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/Storage/StorageSubsystem.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/Abilities/Characters/GA_Death.h"
#include "MutateArena/Abilities/MAAbilitySystemComponent.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Utils/LibraryCombat.h"
#include "MutateArena/System/PlayerSubsystem.h"
#include "MutateArena/System/Storage/SaveGameSetting.h"
#include "Camera/CameraComponent.h"
#include "Components/AutoHostComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/CommunicationComponent.h"
#include "Components/FootstepComponent.h"
#include "Components/InteractorComponent.h"
#include "Components/MAMovementComponent.h"
#include "Components/MinimapComponent.h"
#include "Components/OverheadWidget.h"
#include "Components/ScreenEffectComponent.h"
#include "Components/WidgetComponent.h"
#include "Data/CharacterAsset.h"
#include "GameFramework/SpringArmComponent.h"
#include "Data/InputAsset.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StateTreeComponent.h"
#include "Data/DNAAsset2.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/Maps/WaterPool.h"
#include "MutateArena/System/DevSetting.h"
#include "MutateArena/System/Storage/SaveGameLoadout.h"
#include "MutateArena/System/GameplayTags.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "PhysicsEngine/BodyInstance.h"

#define LOCTEXT_NAMESPACE "ABaseCharacter"

ABaseCharacter::ABaseCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UMAMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	Tags.Add(ActorTags::BaseCharacter);

	GetCapsuleComponent()->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC::Projectile, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC::Chemistry, ECR_Overlap);
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 90.f);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -90.f));
	GetCharacterMovement()->SetCrouchedHalfHeight(60.f);
	BaseEyeHeight = 75.f;
	CrouchedEyeHeight = 45.f;
	TargetEyeHeight = BaseEyeHeight;

	Mesh1P = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh1P"));
	Mesh1P->SetupAttachment(GetCapsuleComponent());
	Mesh1P->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	Mesh1P->CastShadow = false;
	Mesh1P->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	Mesh1P->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->bUsePawnControlRotation = true;
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));

	MovementComp = Cast<UMAMovementComponent>(GetCharacterMovement());
	GetCharacterMovement()->NavAgentProps.bCanCrouch = true;
	GetCharacterMovement()->bCanWalkOffLedgesWhenCrouching = true;
	// 空中控制
	GetCharacterMovement()->GravityScale = 1.4f;
	GetCharacterMovement()->AirControl = 0.4f;
	GetCharacterMovement()->AirControlBoostMultiplier = 2.f;
	GetCharacterMovement()->AirControlBoostVelocityThreshold = 40.f;
	GetCharacterMovement()->SetWalkableFloorAngle(50.f);
	// 从高于此高度跌落可触发Landed，可接跳跳蹲，向上迈步不受此值影响，已在 UMAMovementComponent::StepUp 中重写了
	GetCharacterMovement()->MaxStepHeight = 20.f;
	// 最好使用平地检测，胶囊体底部的圆弧会影响下落状态
	GetCharacterMovement()->bUseFlatBaseForFloorChecks = true;

	SceneCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("SceneCapture"));
	SceneCapture->SetupAttachment(Camera);
	SceneCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorHDR;
	SceneCapture->bCaptureEveryFrame = false;
	SceneCapture->bCaptureOnMovement = false;

	OverheadWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("OverheadWidget"));
	// 挂载到胶囊体上，避免受第三人称骨骼动画（弯腰、歪头、AimOffset等）影响导致血条乱晃
	OverheadWidget->SetupAttachment(GetCapsuleComponent());
	OverheadWidget->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight + OverheadWidgetZOffset));
	OverheadWidget->SetDrawSize(FVector2D(120.f, 28.f));
	// 底部居中对齐锚点，Y>1 在屏幕空间固定向上留白，避免近处透视飘高、远处挡头
	OverheadWidget->SetPivot(FVector2D(0.5f, 1.3f));

	InteractorComp = CreateDefaultSubobject<UInteractorComponent>(TEXT("InteractorComponent"));

	StateTreeComp = CreateDefaultSubobject<UStateTreeComponent>(TEXT("StateTreeComponent"));
	AIPerceptionComp = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComponent"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	StimuliSourceComp = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("StimuliSourceComponent"));
	UAutoHostComponent::SetupPerceptionComponents(StateTreeComp, AIPerceptionComp, SightConfig, StimuliSourceComp);
	AutoHostComp = CreateDefaultSubobject<UAutoHostComponent>(TEXT("AutoHostComponent"));

	FootstepComp = CreateDefaultSubobject<UFootstepComponent>(TEXT("FootstepComponent"));
	ScreenEffectComp = CreateDefaultSubobject<UScreenEffectComponent>(TEXT("ScreenEffectComponent"));
	CommunicationComp = CreateDefaultSubobject<UCommunicationComponent>(TEXT("CommunicationComponent"));

	// 小地图
	MinimapBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("MinimapBoom"));
	MinimapBoom->SetupAttachment(GetCapsuleComponent()); // 挂载到胶囊体上，避免受角色动画影响
	MinimapCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("MinimapCapture"));
	MinimapCapture->SetupAttachment(MinimapBoom, USpringArmComponent::SocketName);
	UMinimapComponent::SetupCaptureComponents(MinimapBoom, MinimapCapture);
	MinimapComp = CreateDefaultSubobject<UMinimapComponent>(TEXT("MinimapComponent"));
}

void ABaseCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, bIsDead);
	DOREPLIFETIME(ThisClass, DeathHitDirection);
	DOREPLIFETIME(ThisClass, DeathHitLocation);
	DOREPLIFETIME(ThisClass, DeathKillerActor);
	DOREPLIFETIME(ThisClass, DeathSourceLocation);
}

void ABaseCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
}

void ABaseCharacter::BeginPlay()
{
	Super::BeginPlay();
	
	// 同步蓝图可能覆盖的 BaseEyeHeight 与 OverheadWidgetZOffset 到胶囊体子组件
	if (!bIsCrouched)
	{
		TargetEyeHeight = BaseEyeHeight;
	}
	ApplyEyeHeightToComponents();
	
	if (USkeletalMeshComponent* Mesh3P = GetMesh3P())
	{
		Mesh3P->bCastHiddenShadow = true;
		Mesh3P->SetGenerateOverlapEvents(true);
		Mesh3P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh3P->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
		Mesh3P->SetCollisionResponseToChannel(ECC::Projectile, ECollisionResponse::ECR_Overlap);
	}

	if (OverheadWidgetClass == nullptr) OverheadWidgetClass = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject());
	if (OverheadWidgetClass)
	{
		OverheadWidgetClass->BaseCharacter = this;
	}
	
	// 根据初始化时当前客户端的 ViewTarget 状态，设定初始显隐
	APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	bIsCurrentViewTarget = LocalPC && (LocalPC->GetViewTarget() == this) && !IsLocalThirdPersonSpectating() && !bIsDead;
	SetFirstPersonViewMode(bIsCurrentViewTarget);
}

// 增强输入
void ABaseCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr) return;
	
	UInputAsset* InputAsset = AssetSubsystem->InputAsset;
	if (!InputAsset) return;

	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			// 观察者销毁时不触发ABaseController::OnUnPossess，在这里移除观察者绑定的输入映射
			Subsystem->RemoveMappingContext(InputAsset->BaseMappingContext);
			Subsystem->RemoveMappingContext(InputAsset->SpectatorMappingContext);

			Subsystem->AddMappingContext(InputAsset->BaseMappingContext, 100);
			Subsystem->AddMappingContext(InputAsset->DebugMappingContext, 9999);
		}
	}

	if (UEnhancedInputComponent* EIC = CastChecked<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EIC->BindAction(InputAsset->MoveAction, ETriggerEvent::Started, this, &ThisClass::MoveStarted);
		EIC->BindAction(InputAsset->MoveAction, ETriggerEvent::Triggered, this, &ThisClass::Move);
		EIC->BindAction(InputAsset->MoveAction, ETriggerEvent::Completed, this, &ThisClass::MoveCompleted);
		EIC->BindAction(InputAsset->LookMouseAction, ETriggerEvent::Triggered, this, &ThisClass::LookMouse);
		EIC->BindAction(InputAsset->LookStickAction, ETriggerEvent::Triggered, this, &ThisClass::LookStick);
		EIC->BindAction(InputAsset->JumpAction, ETriggerEvent::Started, this, &ThisClass::JumpButtonPressed);
		EIC->BindAction(InputAsset->JumpAction, ETriggerEvent::Completed, this, &ThisClass::JumpButtonReleased);
		EIC->BindAction(InputAsset->CrouchAction, ETriggerEvent::Started, this, &ThisClass::CrouchButtonPressed);
		EIC->BindAction(InputAsset->CrouchAction, ETriggerEvent::Completed, this, &ThisClass::CrouchButtonReleased);

		EIC->BindAction(InputAsset->InteractAction, ETriggerEvent::Started, InteractorComp, &UInteractorComponent::InteractStarted);
		EIC->BindAction(InputAsset->InteractAction, ETriggerEvent::Ongoing, InteractorComp, &UInteractorComponent::InteractOngoing);
		EIC->BindAction(InputAsset->InteractAction, ETriggerEvent::Triggered, InteractorComp, &UInteractorComponent::InteractTriggered);
		EIC->BindAction(InputAsset->InteractAction, ETriggerEvent::Completed, InteractorComp, &UInteractorComponent::InteractCompleted);
		EIC->BindAction(InputAsset->InteractAction, ETriggerEvent::Canceled, InteractorComp, &UInteractorComponent::InteractCanceled);
	}
}

void ABaseCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	PollInit_PlayerStateTeam();
	PollInit_ControllerAndPSAndTeam();
	CalcAimPitch();
	UpdateFirstPersonPitch(DeltaSeconds);
	UpdateEyeHeightOffset(DeltaSeconds);

#if WITH_EDITOR
	if (GetWorld() && GetWorld()->WorldType == EWorldType::PIE && IsLocallyControlled())
	{
		if (GetDefault<UDevSetting>()->bShowSpeed)
		{
			if (GEngine)
			{
				FVector CurrentVelocity = GetVelocity();
				float Speed2D = CurrentVelocity.Size2D();
				float Speed3D = CurrentVelocity.Size();
				GEngine->AddOnScreenDebugMessage(999, 0.0f, FColor::Green, FString::Printf(TEXT("Player Speed -> 2D: %.2f | 3D: %.2f"), Speed2D, Speed3D));
			}
		}
	}
#endif

}

void ABaseCharacter::PollInit_PlayerStateTeam()
{
	if (!bIsPlayerStateTeamReady && !bIsDead)
	{
		// 设置碰撞
		if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
		if (BasePlayerState && BasePlayerState->Team != ETeam::NoTeam)
		{
			bIsPlayerStateTeamReady = true;

			if (USkeletalMeshComponent* Mesh3P = GetMesh3P())
			{
				switch (BasePlayerState->Team)
				{
				case ETeam::Team1:
					Mesh3P->SetCollisionObjectType(ECC::MeshTeam1);
					break;
				case ETeam::Team2:
					Mesh3P->SetCollisionObjectType(ECC::MeshTeam2);
					break;
				}
			}
		}
	}
}

void ABaseCharacter::PollInit_ControllerAndPSAndTeam()
{
	if (!IsLocallyControlled() || bIsControllerAndPSAndTeamReady)
	{
		return;
	}

	if (!BaseController)
	{
		BaseController = Cast<ABaseController>(Controller);
	}

	if (BaseController)
	{
		if (!bIsLocallyControllerReady)
		{
			bIsLocallyControllerReady = true;
			OnLocallyControllerReady();
		}

		// InitHUD 依赖 Controller 和 Controller 中的 PlayerState 以及 Team
		ABasePlayerState* PS = BaseController->GetPlayerState<ABasePlayerState>();
		if (PS && PS->Team != ETeam::NoTeam)
		{
			bIsControllerAndPSAndTeamReady = true;

			BaseController->InitHUD();
		}
	}
}

void ABaseCharacter::OnLocallyControllerReady()
{
	// 统一从公共资产绑定 RenderTarget，避免各角色蓝图漏配
	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		SceneCapture->TextureTarget = AssetSubsystem->CharacterCommonAsset->RT_Flashbang;
		if (UMinimapComponent::IsMinimapEnabled(GetWorld()))
		{
			MinimapCapture->TextureTarget = AssetSubsystem->CharacterCommonAsset->RT_Minimap;
		}
	}

	// 检测挂机并激活本地感知
	if (AutoHostComp)
	{
		AutoHostComp->StartAFKCheck();
	}

	if (UMinimapComponent::IsMinimapEnabled(GetWorld()))
	{
		MinimapComp->StartCapture();
	}
}

// 计算俯仰
void ABaseCharacter::CalcAimPitch()
{
	float TargetPitch = 0.f;

	// 本地玩家
	if (AController* PitchController = GetController())
	{
		TargetPitch = PitchController->GetControlRotation().Pitch;
	}
	// 第三方模拟端从网络还原 Pitch
	else
	{
		TargetPitch = GetBaseAimRotation().Pitch;
	}

	AimPitch = MappingAimPitch(TargetPitch);
}

float ABaseCharacter::MappingAimPitch(float TempAimPitch)
{
	if (TempAimPitch > 90.f)
	{
		FVector2D InRange(360.f, 270.f);
		FVector2D OutRange(0.f, -90.f);
		TempAimPitch = FMath::GetMappedRangeValueClamped(InRange, OutRange, TempAimPitch);
	}
	return TempAimPitch;
}

void ABaseCharacter::BecomeViewTarget(APlayerController* PC)
{
	Super::BecomeViewTarget(PC);

	if (PC && PC->IsLocalController())
	{
		const bool bFirstPerson = !IsLocalThirdPersonSpectating() && !bIsDead;
		bIsCurrentViewTarget = bFirstPerson;
		SetFirstPersonViewMode(bFirstPerson);
	}
}

void ABaseCharacter::EndViewTarget(APlayerController* PC)
{
	Super::EndViewTarget(PC);

	if (PC && PC->IsLocalController())
	{
		bIsCurrentViewTarget = false;
		SetFirstPersonViewMode(false);
	}
}

bool ABaseCharacter::IsLocalThirdPersonSpectating() const
{
	if (IsLocallyControlled()) return false;

	APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	if (!LocalPC || LocalPC->GetViewTarget() != this) return false;

	if (const ASpectatorCharacter* Spectator = Cast<ASpectatorCharacter>(LocalPC->GetSpectatorPawn()))
	{
		return Spectator->GetPerspectiveType() == EPerspectiveType::ThirdPerson;
	}
	return false;
}

void ABaseCharacter::RefreshFirstPersonViewMode()
{
	APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	const bool bShouldBeFirstPerson = LocalPC && (LocalPC->GetViewTarget() == this) && !IsLocalThirdPersonSpectating() && !bIsDead;
	if (bIsCurrentViewTarget != bShouldBeFirstPerson)
	{
		bIsCurrentViewTarget = bShouldBeFirstPerson;
		SetFirstPersonViewMode(bIsCurrentViewTarget);
	}
}

void ABaseCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	if (!IsLocalThirdPersonSpectating())
	{
		if (!bIsDead)
		{
			Super::CalcCamera(DeltaTime, OutResult);
			return;
		}

		// 先获取 Camera 自身的 ViewInfo，保留其上的后处理权重（死亡冻结血滴、低血量失色、震撼/闪光弹等）和 FOV
		Camera->GetCameraView(DeltaTime, OutResult);

		USkeletalMeshComponent* Mesh3P = GetMesh3P();
		const FBodyInstance* RootBody = Mesh3P->GetBodyInstance(NAME_None);
		const FVector BodyLocation = RootBody ? RootBody->GetUnrealWorldTransform().GetLocation() : Mesh3P->Bounds.Origin;
		const FVector TargetPivot = BodyLocation + FVector(0.f, 0.f, DeathCameraPivotZOffset);
		DeathCameraPivot = FMath::VInterpTo(DeathCameraPivot, TargetPivot, DeltaTime, DeathCameraPivotInterpSpeed);
		DeathCameraCurrentArmLength = FMath::FInterpTo(DeathCameraCurrentArmLength, DeathCameraArmLength, DeltaTime, DeathCameraArmInterpSpeed);

		APlayerController* LocalPC = IsLocallyControlled() ? Cast<APlayerController>(Controller) : nullptr;
		if (LocalPC && bDeathCameraManualControl)
		{
			FRotator OrbitRot = LocalPC->GetControlRotation();
			const float RawPitch = FRotator::NormalizeAxis(OrbitRot.Pitch);
			const float ClampedPitch = FMath::Clamp(RawPitch, DeathCameraMinPitch, DeathCameraMaxPitch);
			OrbitRot.Pitch = ClampedPitch;
			OrbitRot.Roll = 0.f;
			if (!FMath::IsNearlyEqual(RawPitch, ClampedPitch))
			{
				LocalPC->SetControlRotation(OrbitRot);
			}
			DeathCameraRot = OrbitRot;
		}
		else
		{
			if (IsValid(DeathKillerActor))
			{
				DeathSourceLocation = DeathKillerActor->GetActorLocation();
			}

			FRotator TargetRot;
			if (!DeathSourceLocation.IsNearlyZero())
			{
				const FRotator LookRot = (DeathSourceLocation - DeathCameraPivot).Rotation();
				TargetRot = FRotator(FMath::Clamp(FRotator::NormalizeAxis(LookRot.Pitch), DeathCameraMinPitch, DeathCameraAutoMaxPitch), LookRot.Yaw, 0.f);
			}
			else
			{
				TargetRot = FRotator(DeathCameraDefaultPitch, DeathCameraForward2D.Rotation().Yaw, 0.f);
			}

			DeathCameraRot = FMath::RInterpTo(DeathCameraRot, TargetRot, DeltaTime, DeathCameraRotInterpSpeed);
			DeathCameraRot.Roll = 0.f;

			if (LocalPC)
			{
				LocalPC->SetControlRotation(DeathCameraRot);
			}
		}

		const FVector DesiredLoc = DeathCameraPivot - DeathCameraRot.Vector() * DeathCameraCurrentArmLength;
		FVector FinalLoc = DesiredLoc;

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DeathOrbitCamera), false, this);
		TArray<AActor*> AttachedActors;
		GetAttachedActors(AttachedActors);
		QueryParams.AddIgnoredActors(AttachedActors);

		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, DeathCameraPivot, DesiredLoc, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(DeathCameraProbeSize), QueryParams))
		{
			FinalLoc = Hit.Location;
		}

		OutResult.Location = FinalLoc;
		OutResult.Rotation = DeathCameraRot;
		return;
	}

	APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	const ASpectatorCharacter* Spectator = LocalPC ? Cast<ASpectatorCharacter>(LocalPC->GetSpectatorPawn()) : nullptr;
	if (!LocalPC || !Spectator)
	{
		Super::CalcCamera(DeltaTime, OutResult);
		return;
	}

	// 轨道旋转由观战者鼠标/摇杆自由控制，钳制俯仰角并写回 ControlRotation 避免回拉死区
	FRotator OrbitRot = LocalPC->GetControlRotation();
	const float RawPitch = FRotator::NormalizeAxis(OrbitRot.Pitch);
	const float ClampedPitch = FMath::Clamp(RawPitch, Spectator->ThirdPersonMinPitch, Spectator->ThirdPersonMaxPitch);
	if (!FMath::IsNearlyEqual(RawPitch, ClampedPitch))
	{
		OrbitRot.Pitch = ClampedPitch;
		OrbitRot.Roll = 0.f;
		LocalPC->SetControlRotation(OrbitRot);
	}
	else
	{
		OrbitRot.Pitch = ClampedPitch;
		OrbitRot.Roll = 0.f;
	}

	// 存活时围绕平滑眼高旋转；死亡进入布娃娃后围绕第三人称网格体中心旋转
	FVector PivotLocation = Camera ? Camera->GetComponentLocation() : GetActorLocation();
	if (bIsDead)
	{
		if (USkeletalMeshComponent* Mesh3P = GetMesh3P())
		{
			PivotLocation = Mesh3P->Bounds.Origin;
		}
	}
	PivotLocation += Spectator->ThirdPersonPivotOffset;

	const FVector DesiredLoc = PivotLocation - OrbitRot.Vector() * Spectator->ThirdPersonArmLength;
	FVector FinalLoc = DesiredLoc;

	// 球体防穿墙检测（同 SpringArmComponent::UpdateDesiredArmLocation）
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ThirdPersonSpectatorCamera), false, this);
	QueryParams.AddIgnoredActor(Spectator);
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	QueryParams.AddIgnoredActors(AttachedActors);

	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, PivotLocation, DesiredLoc, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(Spectator->ThirdPersonProbeSize), QueryParams))
	{
		FinalLoc = Hit.Location;
	}

	OutResult.Location = FinalLoc;
	OutResult.Rotation = OrbitRot;
	OutResult.FOV = Camera ? Camera->FieldOfView : 90.f;
}

void ABaseCharacter::UpdateFirstPersonPitch(float DeltaTime)
{
	if (!bIsCurrentViewTarget || !Mesh1P || !Camera) return;

	if (IsLocallyControlled())
	{
		// 本地操控：Camera 已由 bUsePawnControlRotation 驱动，直接同步 Mesh1P 的 Pitch
		FRotator MeshRelRot = Mesh1P->GetRelativeRotation();
		MeshRelRot.Roll = -AimPitch;
		Mesh1P->SetRelativeRotation(MeshRelRot);
	}
	else
	{
		// 第一人称观战：无本地 Controller 驱动，插值平滑 AimPitch 并同步给 Camera 和 Mesh1P
		FRotator CamRelRot = Camera->GetRelativeRotation();
		const float SmoothedPitch = FMath::FInterpTo(CamRelRot.Pitch, AimPitch, DeltaTime, 20.f);

		CamRelRot.Pitch = SmoothedPitch;
		Camera->SetRelativeRotation(CamRelRot);

		FRotator MeshRelRot = Mesh1P->GetRelativeRotation();
		MeshRelRot.Roll = -SmoothedPitch;
		Mesh1P->SetRelativeRotation(MeshRelRot);
	}
}

void ABaseCharacter::SetFirstPersonViewMode(bool bFirstPerson)
{
	// 切换第一人称手臂显隐
	if (Mesh1P)
	{
		Mesh1P->SetVisibility(bFirstPerson);
	}

	// 立即切换可见性 UOverheadWidget::TraceOverheadWidget 有延迟（死亡或当前观战目标保持隐藏）
	if (OverheadWidget)
	{
		APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
		const bool bIsViewTarget = LocalPC && (LocalPC->GetViewTarget() == this);
		OverheadWidget->SetVisibility(!bFirstPerson && !bIsDead && !bIsViewTarget);
	}

	// 切换第三人称主骨骼网格体显隐
	if (USkeletalMeshComponent* Mesh3P = GetMesh3P())
	{
		Mesh3P->SetVisibility(!bFirstPerson);
	}
}

void ABaseCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	InitAbilityActorInfo();
	if (ASC)
	{
		// 清理上一个角色遗留在 PlayerState ASC 上的技能与效果（必须在 OnASCInit 重新施加 DNA 之前）
		ASC->ClearAllAbilities();
		ASC->RemoveActiveEffects(FGameplayEffectQuery());
	}
	OnASCInit();

	if (ASC)
	{
		ASC->GiveAbility(FGameplayAbilitySpec(UGA_Death::StaticClass(), 1, INDEX_NONE, this));

		// 赋予默认值Effect
		FGameplayEffectContextHandle EffectContext = ASC->MakeEffectContext();
		EffectContext.AddSourceObject(this);
		FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(GetCharacterAsset()->DefaultAttrEffect, GetCharacterLevel(), EffectContext);
		if (SpecHandle.IsValid())
		{
			ASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), ASC);
		}

		// Apply all active environments to the character
		if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
		if (BaseGameState && BaseGameState->EnvironmentManager)
		{
			BaseGameState->EnvironmentManager->ApplyAllActiveEnvironmentsToCharacter(this);
		}

		// 若角色在 Possess 前已生成并重叠在水池内（如池内突变/重生），主动补挂浸泡 GE
		TArray<AActor*> OverlappingWaterPools;
		GetCapsuleComponent()->GetOverlappingActors(OverlappingWaterPools, AWaterPool::StaticClass());
		for (AActor* PoolActor : OverlappingWaterPools)
		{
			if (AWaterPool* WaterPool = Cast<AWaterPool>(PoolActor))
			{
				WaterPool->ApplyImmersionEffectsToCharacter(this);
			}
		}
	}
}

void ABaseCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	InitAbilityActorInfo();
	OnASCInit();
}

void ABaseCharacter::Destroyed()
{
	if (IsLocallyControlled())
	{
		if (UPlayerSubsystem* PlayerSubsystem = ULocalPlayer::GetSubsystem<UPlayerSubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
		{
			PlayerSubsystem->SetIsDead();
		}
	}

	Super::Destroyed();
}

bool ABaseCharacter::CanJumpInternal_Implementation() const
{
	// 移除父函数中 !bIsCrouched 限制，允许蹲跳
	return JumpIsAllowedInternal();
}

void ABaseCharacter::InitAbilityActorInfo()
{
	if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
	if (BasePlayerState)
	{
		ASC = Cast<UMAAbilitySystemComponent>(BasePlayerState->GetAbilitySystemComponent());
		if (ASC)
		{
			ASC->InitAbilityActorInfo(BasePlayerState, this);
		}
		AttributeSetBase = BasePlayerState->GetAttributeSetBase();
	}
}

void ABaseCharacter::OnASCInit()
{
	if (ASC)
	{
		ASC->GetGameplayAttributeValueChangeDelegate(AttributeSetBase->GetMaxHealthAttribute()).AddUObject(this, &ThisClass::OnMaxHealthChanged);
		ASC->GetGameplayAttributeValueChangeDelegate(AttributeSetBase->GetHealthAttribute()).AddUObject(this, &ThisClass::OnHealthChanged);
		ASC->GetGameplayAttributeValueChangeDelegate(AttributeSetBase->GetJumpZVelocityAttribute()).AddUObject(this, &ThisClass::OnJumpZVelocityChanged);
		ASC->GetGameplayAttributeValueChangeDelegate(AttributeSetBase->GetMaxWalkSpeedAttribute()).AddUObject(this, &ThisClass::OnMaxWalkSpeedChanged);

		ASC->RegisterGameplayTagEvent(TAG_STATE_DNA_EnhancedVision, EGameplayTagEventType::NewOrRemoved).AddUObject(ScreenEffectComp, &UScreenEffectComponent::OnEnhancedVisionTagChanged);

		// 若属性已就绪（如客机 PlayerState 先同步到达，或重生时移速未变不再触发回调），主动同步一次 1 级动画参考移速
		if (AttributeSetBase && AttributeSetBase->MaxWalkSpeed.GetBaseValue() > 0.f)
		{
			RefreshLevel1MaxWalkSpeed();
		}
	}

	if (IsLocallyControlled())
	{
		if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
		if (BasePlayerState)
		{
			if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
			if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();

			if (StorageSubsystem && StorageSubsystem->CacheLoadout && AssetSubsystem)
			{
				if (UDNAAsset2* DNAAsset1 = AssetSubsystem->GetDNAAssetByType(StorageSubsystem->CacheLoadout->DNA1))
				{
					if (UDNAAsset2* DNAAsset2 = AssetSubsystem->GetDNAAssetByType(StorageSubsystem->CacheLoadout->DNA2))
					{
						EDNA2 DNA1 = DNAAsset1->DNA;
						EDNA2 DNA2 = DNAAsset2->DNA;

#if WITH_EDITOR
						if (GetWorld()->WorldType == EWorldType::PIE)
						{
							if (GetDefault<UDevSetting>()->DNA1 != EDNA2::None && GetDefault<UDevSetting>()->DNA2 != EDNA2::None)
							{
								DNA1 = GetDefault<UDevSetting>()->DNA1;
								DNA2 = GetDefault<UDevSetting>()->DNA2;
							}
						}
#endif

						BasePlayerState->ServerSetDNA(DNA1, DNA2);
					}
				}
			}
		}
	}
}

UAbilitySystemComponent* ABaseCharacter::GetAbilitySystemComponent() const
{
	return ASC;
}

void ABaseCharacter::HandleGameplayCue(UObject* Self, FGameplayTag GameplayCueTag, EGameplayCueEvent::Type EventType, const FGameplayCueParameters& Parameters)
{
	if (GameplayCueTag == TAG_GC_CHARACTER_OUCH && EventType == EGameplayCueEvent::Executed)
	{
		// 远端主控客户端已在 Landed() 本地立即播放，避免重复
		if (HasAuthority() || !IsLocallyControlled())
		{
			FootstepComp->PlayOuchSound();
		}
	}

	IGameplayCueInterface::HandleGameplayCue(Self, GameplayCueTag, EventType, Parameters);
}

UAttributeSetBase* ABaseCharacter::GetAttributeSetBase()
{
	return AttributeSetBase;
}

float ABaseCharacter::GetMaxHealth()
{
	return AttributeSetBase ? AttributeSetBase->GetMaxHealth() : 0.f;
}

float ABaseCharacter::GetHealth()
{
	return AttributeSetBase ? AttributeSetBase->GetHealth() : 0.f;
}

float ABaseCharacter::GetDamageReceivedMul()
{
	return AttributeSetBase ? AttributeSetBase->GetDamageReceivedMul() : 0.f;
}

float ABaseCharacter::GetRepelReceivedMul()
{
	return AttributeSetBase ? AttributeSetBase->GetRepelReceivedMul() : 0.f;
}

float ABaseCharacter::GetCharacterLevel()
{
	return AttributeSetBase ? AttributeSetBase->GetCharacterLevel() : 0.f;
}

float ABaseCharacter::GetMaxWalkSpeed() const
{
	return AttributeSetBase ? AttributeSetBase->GetMaxWalkSpeed() : 0.f;
}

float ABaseCharacter::GetJumpZVelocity()
{
	return AttributeSetBase ? AttributeSetBase->GetJumpZVelocity() : 0.f;
}

float ABaseCharacter::GetBodyResistance()
{
	return AttributeSetBase ? AttributeSetBase->GetBodyResistance() : 0.f;
}

void ABaseCharacter::Move(const FInputActionValue& Value)
{
	FVector2D AxisVector = Value.Get<FVector2D>();

	if (MovementComp && MovementComp->IsOnLadder())
	{
		MovementComp->AddLadderMovementInput(AxisVector);
	}
	else
	{
		AddMovementInput(GetActorForwardVector(), AxisVector.Y);
		AddMovementInput(GetActorRightVector(), AxisVector.X);
	}
}

// 分开处理Look，无需根据输入设备类型区分灵敏度，支持同时使用键鼠和手柄控制一个角色
void ABaseCharacter::LookMouse(const FInputActionValue& Value)
{
	if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	if (!StorageSubsystem || !StorageSubsystem->CacheSetting) return;
	const FVector2D AxisVector = Value.Get<FVector2D>();
	const float YawInput = AxisVector.X * StorageSubsystem->CacheSetting->MouseSensitivity;
	const float PitchInput = AxisVector.Y * StorageSubsystem->CacheSetting->MouseSensitivity;
	AddControllerYawInput(YawInput);
	AddControllerPitchInput(PitchInput);
	OnLookInput(YawInput, PitchInput);
}

void ABaseCharacter::LookStick(const FInputActionValue& Value)
{
	if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	if (!StorageSubsystem || !StorageSubsystem->CacheSetting) return;
	const FVector2D AxisVector = Value.Get<FVector2D>();
	const float YawInput = AxisVector.X * StorageSubsystem->CacheSetting->ControllerSensitivity;
	const float PitchInput = AxisVector.Y * StorageSubsystem->CacheSetting->ControllerSensitivity;
	AddControllerYawInput(YawInput);
	AddControllerPitchInput(PitchInput);
	OnLookInput(YawInput, PitchInput);
}

void ABaseCharacter::JumpButtonPressed(const FInputActionValue& Value)
{
	if (!MovementComp) return;
    
	// 梯子攀爬时按跳跃键
	if (MovementComp->IsOnLadder())
	{
		MovementComp->JumpOffLadder();
		return;
	}

	// 连跳与正常跳跃逻辑
	if (MovementComp->IsFalling())
	{
		// 在空中按下跳跃：记录时间戳，用于落地前 BHopPreLandBufferTime 的预输入判定
		LastJumpPressedTime = GetWorld()->GetTimeSeconds();
	}
	else
	{
		// 在地面按下跳跃：正常执行 Jump()
		Jump();
	}
}

void ABaseCharacter::JumpButtonReleased(const FInputActionValue& Value)
{
	// 重置跳跃状态
	StopJumping();
}

void ABaseCharacter::CrouchButtonPressed(const FInputActionValue& Value)
{
	Crouch();
}

void ABaseCharacter::CrouchButtonReleased(const FInputActionValue& Value)
{
	UnCrouch();
}

void ABaseCharacter::OnRep_bIsDead()
{
	if (bIsDead)
	{
		OnDead();
	}
}

void ABaseCharacter::Die(const FVector& HitLocation, const FVector& HitDirection, AActor* KillerActor, const FVector& SourceLocation)
{
	if (bIsDead) return;

	if (HasAuthority())
	{
		DeathHitLocation = HitLocation;
		DeathHitDirection = HitDirection;
		DeathKillerActor = KillerActor;
		DeathSourceLocation = SourceLocation;

		if (ASC && !ASC->HasMatchingGameplayTag(TAG_STATE_DEAD))
		{
			FGameplayEventData Payload;
			ASC->HandleGameplayEvent(TAG_EVENT_DEATH, &Payload);
		}
	}

	bIsDead = true;
	OnDead();
}

bool ABaseCharacter::CanManuallyOrbitDeathCamera() const
{
	return bIsDead && (GetWorld()->GetTimeSeconds() - DeathStartTime) >= DeathCameraManualControlDelay;
}

void ABaseCharacter::NotifyDeathCameraManualControl()
{
	bDeathCameraManualControl = true;
}

void ABaseCharacter::NotifyCombatHurt(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag)
{
	ScreenEffectComp->NotifyHurt(TakenDamage, SourceLocation, DamageTag);
}

void ABaseCharacter::HandleCombatDeath(const FVector& HitLocation, const FVector& HitDirection, AActor* KillerActor, const FVector& SourceLocation)
{
	Die(HitLocation, HitDirection, KillerActor, SourceLocation);
}

float ABaseCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// 角色受击应统一走 ULibraryCombat / GAS，命中此断言说明有新增伤害源误调了原生 TakeDamage
	ensureAlwaysMsgf(false, TEXT("ABaseCharacter::TakeDamage called on %s by %s! Use ULibraryCombat instead."), *GetNameSafe(this), *GetNameSafe(DamageCauser));
	return 0.f;
}

bool ABaseCharacter::IsHeadBone(FName BoneName) const
{
	if (BoneName.IsNone()) return false;
	if (HeadBoneNames.Contains(BoneName)) return true;
	return BoneName.ToString().Contains(TEXT("head"), ESearchCase::IgnoreCase);
}

void ABaseCharacter::OnDead()
{
	bIsCurrentViewTarget = false;

	bDeathCameraManualControl = false;
	DeathStartTime = GetWorld()->GetTimeSeconds();
	DeathCameraCurrentArmLength = 0.f;
	DeathCameraPivot = Camera->GetComponentLocation();
	DeathCameraRot = Camera->GetComponentRotation();
	DeathCameraRot.Roll = 0.f;
	DeathCameraForward2D = DeathCameraRot.Vector().GetSafeNormal2D();
	if (DeathCameraForward2D.IsNearlyZero())
	{
		DeathCameraForward2D = GetActorForwardVector().GetSafeNormal2D();
	}

	// 角色死亡开启布娃娃后胶囊体会停留在死亡原点，隐藏头顶 UI 避免其悬空残留
	if (OverheadWidget)
	{
		OverheadWidget->SetVisibility(false);
	}

	// 死亡后切为物理刚体与场景阻挡，同时关闭角色碰撞与子弹重叠
	if (USkeletalMeshComponent* Mesh3P = GetMesh3P())
	{
		Mesh3P->SetCollisionObjectType(ECollisionChannel::ECC_PhysicsBody);
		Mesh3P->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldStatic, ECollisionResponse::ECR_Block);
		Mesh3P->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldDynamic, ECollisionResponse::ECR_Block);
		Mesh3P->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
		Mesh3P->SetCollisionResponseToChannel(ECC::Projectile, ECollisionResponse::ECR_Ignore);
		Mesh3P->SetGenerateOverlapEvents(false);
	}

	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->StopMovementImmediately();

	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (BaseController) DisableInput(BaseController);

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (IsLocallyControlled())
	{
		if (UPlayerSubsystem* PlayerSubsystem = ULocalPlayer::GetSubsystem<UPlayerSubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
		{
			PlayerSubsystem->SetIsDead();
		}
		MinimapComp->StopCapture();
	}
}

void ABaseCharacter::ApplyDeathImpulse()
{
	if (DeathHitDirection.IsNearlyZero()) return;

	USkeletalMeshComponent* Mesh3P = GetMesh3P();
	// 找离命中点最近的物理骨骼，命中哪里推哪里
	FName BoneName = Mesh3P->FindClosestBone(DeathHitLocation, nullptr, 0.f, true);
	Mesh3P->AddImpulse(DeathHitDirection * DeathImpulse, BoneName, true);
}

void ABaseCharacter::OnMaxHealthChanged(const FOnAttributeChangeData& Data)
{
	if (OverheadWidgetClass == nullptr) OverheadWidgetClass = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject());
	if (OverheadWidgetClass)
	{
		OverheadWidgetClass->OnMaxHealthChange(Data.NewValue);
	}
}

void ABaseCharacter::OnHealthChanged(const FOnAttributeChangeData& Data)
{
	if (OverheadWidgetClass == nullptr) OverheadWidgetClass = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject());
	if (OverheadWidgetClass)
	{
		OverheadWidgetClass->OnHealthChange(Data.OldValue, Data.NewValue);
	}

	if (IsLocallyControlled())
	{
		if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
		if (BaseController)
		{
			BaseController->SetHUDHealth(Data.NewValue);
		}
	}
}

void ABaseCharacter::OnJumpZVelocityChanged(const FOnAttributeChangeData& Data)
{
	if (MovementComp)
	{
		MovementComp->JumpZVelocity = Data.NewValue;
	}
}

void ABaseCharacter::OnMaxWalkSpeedChanged(const FOnAttributeChangeData& Data)
{
	RefreshLevel1MaxWalkSpeed();
}

void ABaseCharacter::RefreshLevel1MaxWalkSpeed()
{
	// 取 BaseValue 记录 1 级标准移速，避免震撼弹等临时减速 GE 污染动画播放速率参考值
	if (GetCharacterLevel() == 1.f && AttributeSetBase)
	{
		const float BaseSpeed = AttributeSetBase->MaxWalkSpeed.GetBaseValue();
		if (BaseSpeed > 0.f)
		{
			Level1MaxWalkSpeed = BaseSpeed;
		}
	}
}

void ABaseCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	// 必须让所有端执行 Super，内部会自动将第三人称 Mesh 上移，防止其他玩家看到模型陷入地面
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	// Super::OnStartCrouch 内部会把实例的 BaseEyeHeight 改写为 CrouchedEyeHeight (45.f)，
	// 因此这里从 CDO 读取初始默认的站立眼高 (75.f)
	const float StandingEyeHeight = GetDefault<ABaseCharacter>(GetClass())->BaseEyeHeight;

	if (GetCharacterMovement()->IsMovingOnGround())
	{
		// 地面按下蹲：目标眼高变为 45.f，同时正向补偿胶囊体中心瞬间下移的 30.f
		UpdateEyeHeightTarget(CrouchedEyeHeight, ScaledHalfHeightAdjust);
	}
	else
	{
		// 空中按下蹲：维持站立眼高 75.f 不变，胶囊体向中心收缩无位移，补偿为 0.f
		UpdateEyeHeightTarget(StandingEyeHeight, 0.f);
	}
}

void ABaseCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	// 必须让所有端执行 Super，内部会将第三人称 Mesh 恢复到默认相对位置
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	const float StandingEyeHeight = GetDefault<ABaseCharacter>(GetClass())->BaseEyeHeight;

	// 无论在地面还是空中松开下蹲，目标眼高均恢复为 75.f；
	// 地面站起时需反向补偿胶囊体中心瞬间上移的 -30.f，空中站起时胶囊体中心不变，补偿为 0.f
	const float CapsuleMoveZ = GetCharacterMovement()->IsMovingOnGround() ? -ScaledHalfHeightAdjust : 0.f;
	UpdateEyeHeightTarget(StandingEyeHeight, CapsuleMoveZ);
}

void ABaseCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	// 仅在【按住下蹲从空中落回地面】时，将目标眼高切为 45.f：
	// 1. 空中按蹲（75.f）落地 -> EyeHeightDiff = 30.f，落地后从 75.f 平滑过渡到 45.f；
	// 2. 高台蹲着（45.f）掉落并落地 -> TargetEyeHeight 原本就是 45.f，EyeHeightDiff = 0.f，落地无跳变；
	// 3. 高台蹲着走下边缘刚进入空中（Walking -> Falling）时不触发，下落全程维持高台蹲着时的 45.f 眼高。
	if (bIsCrouched && PrevMovementMode == MOVE_Falling && GetCharacterMovement()->IsMovingOnGround())
	{
		UpdateEyeHeightTarget(CrouchedEyeHeight, 0.f);
	}
}

void ABaseCharacter::UpdateEyeHeightTarget(float NewTargetEyeHeight, float AdditionalCapsuleOffset)
{
	// 计算切换前后的目标眼高差值
	const float EyeHeightDiff = TargetEyeHeight - NewTargetEyeHeight;

	TargetEyeHeight = NewTargetEyeHeight;

	// 将眼高差值与胶囊体中心位移量累加到补偿值中，确保切换瞬间世界空间的镜头绝对高度不变（零跳变）
	CurrentCameraZOffset += (EyeHeightDiff + AdditionalCapsuleOffset);

	ApplyEyeHeightToComponents();
}

void ABaseCharacter::UpdateEyeHeightOffset(float DeltaSeconds)
{
	// 当存在偏移补偿时，每帧平滑插值归零，驱动第一人称镜头和手臂平滑升降
	if (!FMath::IsNearlyZero(CurrentCameraZOffset))
	{
		CurrentCameraZOffset = FMath::FInterpTo(CurrentCameraZOffset, 0.f, DeltaSeconds, CrouchEyeOffsetInterpSpeed);
		if (FMath::IsNearlyZero(CurrentCameraZOffset))
		{
			CurrentCameraZOffset = 0.f;
		}
		ApplyEyeHeightToComponents();
	}
}

void ABaseCharacter::ApplyEyeHeightToComponents()
{
	// 最终相对胶囊体中心的 Z 轴高度 = 目标眼高 + 当前未消除的平滑补偿量
	const float FinalEyeZ = TargetEyeHeight + CurrentCameraZOffset;

	if (Camera)
	{
		Camera->SetRelativeLocation(FVector(0.f, 0.f, FinalEyeZ));
	}
	if (Mesh1P)
	{
		Mesh1P->SetRelativeLocation(FVector(0.f, 0.f, FinalEyeZ));
	}
	if (OverheadWidget)
	{
		OverheadWidget->SetRelativeLocation(FVector(0.f, 0.f, FinalEyeZ + OverheadWidgetZOffset));
	}
}

// 落地事件（只在本地和服务端执行）
void ABaseCharacter::Landed(const FHitResult& Hit)
{
	UE_LOG(LogTemp, Warning, TEXT("ABaseCharacter::Landed"));
	Super::Landed(Hit);

	if (MovementComp)
	{
		MovementComp->HandleFallDamage();
	}

	// 在本地控制的客户端执行输入缓冲检查
	if (IsLocallyControlled() && MovementComp)
	{
		const double CurrentTime = GetWorld()->GetTimeSeconds();

		// 检查是否在落地前 BHopPreLandBufferTime 内按过跳跃键
		// 因为此时刚触发 ProcessLanded，直接调用 Jump() 就等价于在“落地后 0.00s”按下了跳跃键！
		// 下一帧进入 DoJump 时，双端都会自动命中 (CurrentTime - LastLandedTime <= BHopPostLandGraceTime) 的连跳判定！
		if ((CurrentTime - LastJumpPressedTime) <= MovementComp->BHopPreLandBufferTime)
		{
			LastJumpPressedTime = -100.f;
			Jump();
		}
	}
}

void ABaseCharacter::FellOutOfWorld(const UDamageType& DmgType)
{
	if (HasAuthority())
	{
		ULibraryCombat::ApplyDamage(this, 999999.f, Controller, this, TAG_DAMAGE_FALL);
	}

	// Super::FellOutOfWorld(DmgType);
}

#undef LOCTEXT_NAMESPACE
