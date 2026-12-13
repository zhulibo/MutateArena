#include "BaseCharacter.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/Storage/StorageSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DamageEvents.h"
#include "MetaSoundSource.h"
#include "CommonInputSubsystem.h"
#include "TimerManager.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/Abilities/GA_Death.h"
#include "MutateArena/Abilities/MAAbilitySystemComponent.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Utils/LibraryCombat.h"
#include "MutateArena/System/PlayerSubsystem.h"
#include "MutateArena/System/Storage/SaveGameSetting.h"
#include "Camera/CameraComponent.h"
#include "Components/AutoHostComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/InteractorComponent.h"
#include "Components/MAMovementComponent.h"
#include "Components/OverheadWidget.h"
#include "Components/WidgetComponent.h"
#include "Data/CharacterAsset.h"
#include "GameFramework/SpringArmComponent.h"
#include "Data/InputAsset.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StateTreeComponent.h"
#include "Data/DNAAsset2.h"
#include "Engine/GameInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/Maps/WaterPool.h"
#include "MutateArena/System/DevSetting.h"
#include "MutateArena/System/Storage/SaveGameLoadout.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/UI/TextChat/TextChat.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"
#include "MutateArena/System/DataAssetManager.h"

#define LOCTEXT_NAMESPACE "ABaseCharacter"

ABaseCharacter::ABaseCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UMAMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	Tags.Add(ActorTags::BaseCharacter);

	GetCapsuleComponent()->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC::Projectile, ECR_Ignore);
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
	StateTreeComp->SetStartLogicAutomatically(false);

	AIPerceptionComp = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComponent"));
	AIPerceptionComp->SetAutoActivate(false);
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 2000.0f; // 视野半径
	SightConfig->LoseSightRadius = 2200.0f; // 丢失视野半径
	SightConfig->PeripheralVisionAngleDegrees = 90.0f; // 视角(90度，即前方180度范围)
	SightConfig->SetMaxAge(3.0f); // 记忆时间 (目标消失5秒后忘记)
	// 让感知系统能检测所有阵营（因为默认只能检测"敌人"，而PlayerController没有默认的TeamID逻辑，可能需实现队伍接口）
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	AIPerceptionComp->ConfigureSense(*SightConfig);
	AIPerceptionComp->SetDominantSense(SightConfig->GetSenseImplementation());

	StimuliSourceComp = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("StimuliSourceComponent"));
	StimuliSourceComp->RegisterForSense(UAISense_Sight::StaticClass());
	StimuliSourceComp->RegisterWithPerceptionSystem();

	AutoHostComp = CreateDefaultSubobject<UAutoHostComponent>(TEXT("AutoHostComponent"));

	// 小地图
	MinimapBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("MinimapBoom"));
	MinimapBoom->SetupAttachment(GetCapsuleComponent()); // 挂载到胶囊体上，避免受角色动画影响
	MinimapBoom->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f)); // 绝对俯视视角
	MinimapBoom->TargetArmLength = GameConstants::MapMaxHeight; // 小地图相机高度 如果相机使用正交投影此值只影响z轴位置
	MinimapBoom->bDoCollisionTest = false; // 必须关闭，防止碰到天花板相机拉近
	MinimapBoom->bInheritPitch = false;
	MinimapBoom->bInheritRoll = false;
	MinimapBoom->bInheritYaw = true; // 如果设为 true，小地图会随着玩家视角旋转；如果设为 false，小地图固定上北下南

	MinimapCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("MinimapCapture"));
	MinimapCapture->SetupAttachment(MinimapBoom, USpringArmComponent::SocketName);
	MinimapCapture->ProjectionType = ECameraProjectionMode::Orthographic; // 小地图使用正交投影
	MinimapCapture->OrthoWidth = GameConstants::MinimapOrthoWidth; // 捕获的范围宽度（视需求调整）
	MinimapCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR; // LDR 颜色直接给 UI 用最好
	MinimapCapture->bCaptureEveryFrame = false;
	MinimapCapture->bCaptureOnMovement = false;
	MinimapCapture->ShowFlags.SetLighting(false);
	MinimapCapture->ShowFlags.SetDynamicShadows(false);
	MinimapCapture->ShowFlags.SetPostProcessing(true);
	MinimapCapture->ShowFlags.SetAtmosphere(false);
	MinimapCapture->ShowFlags.SetFog(false);
	MinimapCapture->ShowFlags.SetParticles(false);
	MinimapCapture->ShowFlags.SetSkeletalMeshes(false);
}

void ABaseCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, bIsDead);
	DOREPLIFETIME(ThisClass, DeathHitDirection);
	DOREPLIFETIME(ThisClass, DeathHitLocation);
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

	GetCapsuleComponent()->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnLadderBeginOverlap);
	GetCapsuleComponent()->OnComponentEndOverlap.AddDynamic(this, &ThisClass::OnLadderEndOverlap);

	// 监听输入设备类型改变
	if (UCommonInputSubsystem* CommonInputSubsystem = UCommonInputSubsystem::Get(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		if (!CommonInputSubsystem->OnInputMethodChangedNative.IsBoundToObject(this))
		{
			CommonInputSubsystem->OnInputMethodChangedNative.AddUObject(this, &ThisClass::OnInputMethodChanged);
		}
	}

	if (OverheadWidgetClass == nullptr) OverheadWidgetClass = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject());
	if (OverheadWidgetClass)
	{
		OverheadWidgetClass->BaseCharacter = this;
	}
	
	// 根据初始化时当前客户端的 ViewTarget 状态，设定初始显隐
	APlayerController* LocalPC = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	bIsCurrentViewTarget = LocalPC && (LocalPC->GetViewTarget() == this);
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
	UpdateHurtEffect(DeltaSeconds);

#if WITH_EDITOR
	if (IsLocallyControlled())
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
	// 只有本地激活感知
	AIPerceptionComp->Activate(true);

	// 检测挂机
	if (AutoHostComp)
	{
		AutoHostComp->StartAFKCheck();
	}

	// 多个客户端 PIE 时，RenderTarget渲染到了同一张图上，造成多张图来回切换闪烁（Standalone和打包版正常），开发阶段保持常闭
	bool bShowMiniMap = true;

#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		bShowMiniMap = GetDefault<UDevSetting>()->bShowMiniMap;
	}
#endif

	if (bShowMiniMap)
	{
		if (MinimapCapture)
		{
			// TODO 每帧开启会导致骨骼网格体开启了Nanite的角色没有动画
			// MinimapCapture->bCaptureEveryFrame = true;

			MinimapCapture->bAlwaysPersistRenderingState = true; // 保留通道信息
			GetWorldTimerManager().SetTimer(MinimapUpdateTimer, this, &ABaseCharacter::UpdateMinimapCapture, 0.05f, true);
		}
	}
}

void ABaseCharacter::UpdateMinimapCapture()
{
	if (MinimapCapture)
	{
		MinimapCapture->CaptureScene();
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
		bIsCurrentViewTarget = true;
		SetFirstPersonViewMode(true);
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

	// 立即切换可见性 UOverheadWidget::TraceOverheadWidget 有延迟（死亡后保持隐藏）
	if (OverheadWidget)
	{
		OverheadWidget->SetVisibility(!bFirstPerson && !bIsDead);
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

		GetWorldTimerManager().ClearTimer(MinimapUpdateTimer);
	}

	Super::Destroyed();
}

bool ABaseCharacter::CanJumpInternal_Implementation() const
{
	// 移除父函数中 !bIsCrouched 限制，允许蹲跳
	return JumpIsAllowedInternal();
}

// 输入设备类型改变
void ABaseCharacter::OnInputMethodChanged(ECommonInputType TempInputType)
{
	// UE_LOG(LogTemp, Warning, TEXT("OnInputMethodChanged: %d"), TempInputType);
	if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
	if (BasePlayerState)
	{
		BasePlayerState->InputType = TempInputType;
	}

	ServerSetInputType(TempInputType);
}

void ABaseCharacter::ServerSetInputType_Implementation(ECommonInputType TempInputType)
{
	if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
	if (BasePlayerState)
	{
		BasePlayerState->InputType = TempInputType;
	}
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

		ASC->RegisterGameplayTagEvent(TAG_STATE_DNA_EnhancedVision, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::OnEnhancedVisionTagChanged);

		// 若属性已就绪（如客机 PlayerState 先同步到达，或重生时移速未变不再触发回调），主动同步一次移速
		if (AttributeSetBase && AttributeSetBase->MaxWalkSpeed.GetBaseValue() > 0.f)
		{
			UpdateMaxWalkSpeed();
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

// EnhancedVision能看穿迷幕
void ABaseCharacter::OnEnhancedVisionTagChanged(FGameplayTag GameplayTag, int NewCount)
{
	if (!IsLocallyControlled()) return;

	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && AssetSubsystem->CharacterCommonAsset->MPC_EnhancedVision)
	{
		if (UMaterialParameterCollectionInstance* MPCI = GetWorld()->GetParameterCollectionInstance(AssetSubsystem->CharacterCommonAsset->MPC_EnhancedVision))
		{
			MPCI->SetScalarParameterValue(TEXT("OpacityMul"), NewCount > 0 ? 0.9f : 1.0f);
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
			LocalPlayOuchSound();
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

float ABaseCharacter::GetMaxWalkSpeed()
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

	if (MovementComp && MovementComp->MovementMode == MOVE_Custom && MovementComp->CustomMovementMode == CMOVE_Ladder)
	{
		// 【梯子移动】：将 Y 轴的输入（W和S键）转换为世界坐标的 Z 轴 (UpVector)
		AddMovementInput(FVector::UpVector, AxisVector.Y);

		// 利用梯子自身的右方向，而不是玩家的右方向
		if (CurrentLadder)
		{
			FVector PlayerRight = GetActorRightVector();
			FVector LadderRight = CurrentLadder->GetActorRightVector();

			// 点乘判断：如果梯子的右方向和玩家视角的右边相反（夹角大于90度），就把向量反转
			// 这保证了无论梯子怎么摆放，你按 D 键永远是往你屏幕的右边走
			if (FVector::DotProduct(PlayerRight, LadderRight) < 0.0f)
			{
				LadderRight = -LadderRight;
			}

			AddMovementInput(LadderRight, AxisVector.X);
		}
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
	if (MovementComp->MovementMode == MOVE_Custom && MovementComp->CustomMovementMode == CMOVE_Ladder)
	{
		ExitLadderAndJump();
		if (!HasAuthority())
		{
			Server_JumpOffLadder();
		}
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

void ABaseCharacter::Die(const FVector& HitLocation, const FVector& HitDirection)
{
	if (bIsDead) return;

	if (HasAuthority())
	{
		DeathHitLocation = HitLocation;
		DeathHitDirection = HitDirection;

		if (ASC && !ASC->HasMatchingGameplayTag(TAG_STATE_DEAD))
		{
			FGameplayEventData Payload;
			ASC->HandleGameplayEvent(TAG_EVENT_DEATH, &Payload);
		}
	}

	bIsDead = true;
	OnDead();
}

void ABaseCharacter::OnDead()
{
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
		GetWorldTimerManager().ClearTimer(MinimapUpdateTimer);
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
	UpdateMaxWalkSpeed();
}

void ABaseCharacter::UpdateMaxWalkSpeed()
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

	const float TempMaxWalkSpeed = GetMaxWalkSpeed();
	GetCharacterMovement()->MaxWalkSpeed = TempMaxWalkSpeed;
	GetCharacterMovement()->MaxWalkSpeedCrouched = TempMaxWalkSpeed * 0.5f;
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

	// 处理摔落伤害
	float DamageRate = CalcFallDamageRate();
	if (DamageRate > 0.f)
	{
		if (HasAuthority())
		{
			if (ASC)
			{
				FGameplayCueParameters CueParams;
				CueParams.Location = GetActorLocation();
				ASC->ExecuteGameplayCue(TAG_GC_CHARACTER_OUCH, CueParams);
			}
			ULibraryCombat::ApplyDamage(this, GetMaxHealth() * DamageRate, Controller, this, TAG_DAMAGE_FALL);
		}
		else if (IsLocallyControlled())
		{
			LocalPlayOuchSound();
		}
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

// 计算跌落伤害比例
float ABaseCharacter::CalcFallDamageRate()
{
	// 获取落地瞬间的绝对速度与重力
	float VelocityZ = FMath::Abs(GetCharacterMovement()->Velocity.Z);
	float Gravity = FMath::Abs(GetCharacterMovement()->GetGravityZ());

	// 根据物理公式 h = v^2 / 2g 计算等效掉落高度
	float FallHeightCm = (VelocityZ * VelocityZ) / (2.f * Gravity);
	// 将高度转换为米
	float DiffHighMeter = FallHeightCm / 100.f;

	float DamageRate = 0.f;

	// 只有当高度大于等于 4.2 米时才计算伤害
	if (DiffHighMeter >= 4.4f)
	{
		FVector2D HeightRange(4.4f, 8.0f);
		FVector2D DamageRange(0.05f, 0.15f);

		DamageRate = FMath::GetMappedRangeValueClamped(HeightRange, DamageRange, DiffHighMeter);
	}

	return DamageRate;
}

void ABaseCharacter::LocalPlayOuchSound()
{
	UGameplayStatics::PlaySoundAtLocation(this, GetCharacterAsset()->OuchSound, GetActorLocation());
}

void ABaseCharacter::PlayFootSound()
{
	FHitResult HitResult;
	FVector Start = GetActorLocation();
	FVector End = Start - FVector(0.f, 0.f, 100.f);

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.bReturnPhysicalMaterial = true;

	GetWorld()->LineTraceSingleByChannel(HitResult, Start, End, ECollisionChannel::ECC_Visibility, Params);
	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (HitResult.bBlockingHit && AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		UMetaSoundSource* Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Concrete;
		bool bIsWater = false;
		switch (UGameplayStatics::GetSurfaceType(HitResult))
		{
		case EPhysicalSurface::SurfaceType1:
			Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Concrete;
			break;
		case EPhysicalSurface::SurfaceType2:
			Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Dirt;
			break;
		case EPhysicalSurface::SurfaceType3:
			Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Metal;
			break;
		case EPhysicalSurface::SurfaceType4:
			Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Wood;
			break;
		case EPhysicalSurface::SurfaceType5:
			Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Water;
			bIsWater = true;
			break;
		default:
			Sound = AssetSubsystem->CharacterCommonAsset->FootSound_Concrete;
		}

		if (bIsWater && CurrentWaterPool.IsValid())
		{
			CurrentWaterPool->SpawnWaterSplash(HitResult.Location, 2.f);
		}

		float VolumeMultiplier;
		USoundAttenuation* DynamicAttenuation;
		GetFootstepAudioSettings(VolumeMultiplier, DynamicAttenuation);

		// 正常播放脚步声（所有人依据衰减听到）
		UGameplayStatics::PlaySoundAtLocation(
			this,
			Sound,
			HitResult.Location,
			VolumeMultiplier,
			1.0f,
			0.0f,
			DynamicAttenuation
		);

		// 判断是否应该显示脚印（水中不留脚印）
		bool bShouldShowFootprint = false;

		// 获取本地玩家控制器
		if (!bIsWater)
		if (APlayerController* LocalPC = GetWorld()->GetFirstPlayerController())
		{
			// 获取本地玩家的 PlayerState
			if (ABasePlayerState* LocalPS = Cast<ABasePlayerState>(LocalPC->PlayerState))
			{
				// 获取本地玩家的 AbilitySystemComponent
				if (UAbilitySystemComponent* LocalASC = LocalPS->GetAbilitySystemComponent())
				{
					// 通过 GameplayTag 判断是否拥有嗅觉增强能力
					if (bool bHasEnhancedSmell = LocalASC->HasMatchingGameplayTag(TAG_STATE_DNA_EnhancedSmell))
					{
						// 获取当前发出脚步声角色（this）的 PlayerState
						if (ABasePlayerState* CurrentCharacterPS = Cast<ABasePlayerState>(GetPlayerState()))
						{
							// 判断是否为敌对阵营（确保双方都不处于 NoTeam 状态且阵营不同）
							if (LocalPS->Team != ETeam::NoTeam &&
								CurrentCharacterPS->Team != ETeam::NoTeam &&
								LocalPS->Team != CurrentCharacterPS->Team)
							{
								bShouldShowFootprint = true;
							}
						}
					}
				}
			}
		}

		// 脚印贴花
		if (bShouldShowFootprint)
		{
			// 1. 设置贴花尺寸 (X: 投影深度, Y: 宽度, Z: 长度)
			FVector DecalSize = FVector(5.f, 30.f, 15.f);

			// 2. 计算贴花旋转
			FVector DecalProjectionDir = -HitResult.ImpactNormal;
			FVector CharacterForward = GetActorForwardVector();

			// 将角色前向向量投影到地面法线平面，防止在斜坡上出现透视变形
			FVector ForwardOnSurface = FVector::VectorPlaneProject(CharacterForward, HitResult.ImpactNormal).
				GetSafeNormal();

			// 在传入 Y 轴参数时加上负号，使贴花水平旋转 180 度修正方向
			FRotator DecalRotation = FRotationMatrix::MakeFromXY(DecalProjectionDir, -ForwardOnSurface).Rotator();

			// 3. 检查被击中的组件是否有效，使用 SpawnDecalAttached
			if (UPrimitiveComponent* HitComponent = HitResult.GetComponent())
			{
				float LifeSpan = 8.0f;
				UDecalComponent* FootprintDecal = UGameplayStatics::SpawnDecalAttached(
					AssetSubsystem->CharacterCommonAsset->MI_Footprint,
					DecalSize,
					HitComponent, // 附着到的目标组件
					HitResult.BoneName, // 附着到特定骨骼
					HitResult.Location, // 生成位置
					DecalRotation, // 生成旋转
					EAttachLocation::KeepWorldPosition, // 保持世界坐标系下的位置和旋转
					LifeSpan
				);

				// 4. 设置渐隐效果
				if (FootprintDecal)
				{
					FootprintDecal->SetFadeOut(LifeSpan - 4.0f, 4.0f, false);
				}
			}
		}
	}
}

void ABaseCharacter::PlayFootLandSound()
{
	FHitResult HitResult;
	FVector Start = GetActorLocation();
	FVector End = Start - FVector(0.f, 0.f, 100.f);

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.bReturnPhysicalMaterial = true;

	GetWorld()->LineTraceSingleByChannel(HitResult, Start, End, ECollisionChannel::ECC_Visibility, Params);
	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (HitResult.bBlockingHit && AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		UMetaSoundSource* Sound = AssetSubsystem->CharacterCommonAsset->FootLandSound_Concrete;
		switch (UGameplayStatics::GetSurfaceType(HitResult))
		{
		case EPhysicalSurface::SurfaceType1:
			Sound = AssetSubsystem->CharacterCommonAsset->FootLandSound_Concrete;
			break;
		case EPhysicalSurface::SurfaceType2:
			Sound = AssetSubsystem->CharacterCommonAsset->FootLandSound_Dirt;
			break;
		case EPhysicalSurface::SurfaceType3:
			Sound = AssetSubsystem->CharacterCommonAsset->FootLandSound_Metal;
			break;
		case EPhysicalSurface::SurfaceType4:
			Sound = AssetSubsystem->CharacterCommonAsset->FootLandSound_Wood;
			break;
		case EPhysicalSurface::SurfaceType5:
			Sound = AssetSubsystem->CharacterCommonAsset->FootLandSound_Water;
			if (CurrentWaterPool.IsValid())
			{
				CurrentWaterPool->SpawnWaterSplash(HitResult.Location, 3.f);
			}
			break;
		}

		float VolumeMultiplier;
		USoundAttenuation* DynamicAttenuation;
		GetFootstepAudioSettings(VolumeMultiplier, DynamicAttenuation);

		UGameplayStatics::PlaySoundAtLocation(
			this,
			Sound,
			HitResult.Location,
			VolumeMultiplier,
			1.0f,
			0.0f,
			DynamicAttenuation
		);
	}
}

void ABaseCharacter::GetFootstepAudioSettings(float& OutVolumeMultiplier, USoundAttenuation*& OutAttenuation)
{
	// 默认值
	OutVolumeMultiplier = 1.0f;
	OutAttenuation = nullptr;

	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		OutAttenuation = AssetSubsystem->CharacterCommonAsset->Atten_Footstep_Normal;
	}

	if (APlayerController* LocalPC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		if (ABaseCharacter* LocalCharacter = Cast<ABaseCharacter>(LocalPC->GetPawn()))
		{
			if (LocalCharacter->GetAbilitySystemComponent() &&
				LocalCharacter->GetAbilitySystemComponent()->HasMatchingGameplayTag(TAG_STATE_DNA_EnhancedHearing))
			{
				if (this != LocalCharacter)
				{
					if (LocalCharacter->BasePlayerState == nullptr) LocalCharacter->BasePlayerState = LocalCharacter->GetPlayerState<ABasePlayerState>();
					if (this->BasePlayerState == nullptr) this->BasePlayerState = this->GetPlayerState<ABasePlayerState>();

					if (LocalCharacter->BasePlayerState && this->BasePlayerState)
					{
						if (LocalCharacter->BasePlayerState->Team != this->BasePlayerState->Team)
						{
							OutVolumeMultiplier = 1.5f;

							if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
							{
								OutAttenuation = AssetSubsystem->CharacterCommonAsset->Atten_Footstep_Enhanced;
							}
						}
					}
				}
			}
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

void ABaseCharacter::SendRadio(int32 RadioIndex)
{
	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (BaseController && BasePlayerState && AssetSubsystem && AssetSubsystem->CommonAsset)
	{
		BaseController->ServerSendMsg(
			EMsgType::Radio,
			BasePlayerState->Team,
			BasePlayerState->GetPlayerName(),
			AssetSubsystem->CommonAsset->RadioTexts[RadioIndex]
		);
	}

	LocalPlayRadioSound(RadioIndex);
	ServerPlayRadioSound(RadioIndex);
}

void ABaseCharacter::ServerPlayRadioSound_Implementation(int32 RadioIndex)
{
	MulticastPlayRadioSound(RadioIndex);
}

void ABaseCharacter::MulticastPlayRadioSound_Implementation(int32 RadioIndex)
{
	if (!IsLocallyControlled())
	{
		LocalPlayRadioSound(RadioIndex);
	}
}

void ABaseCharacter::LocalPlayRadioSound(int32 RadioIndex)
{
	const TArray<UMetaSoundSource*>& RadioSounds = GetCharacterAsset()->RadioSounds;
	if (RadioSounds.IsValidIndex(RadioIndex))
	{
		UGameplayStatics::PlaySoundAtLocation(this, RadioSounds[RadioIndex], GetActorLocation());
	}
}

void ABaseCharacter::SprayPaint(int32 RadioIndex)
{
	if (UAudioComponent* AudioComponent = UGameplayStatics::SpawnSound2D(this, AssetSubsystem->CommonAsset->SprayPaintSound))
	{
		// AudioComponent->SetFloatParameter(TEXT("Index"), 1);
	}

	FVector Start = Camera->GetComponentLocation();
	FVector End = Start + Camera->GetForwardVector() * 400.f;

#if !UE_BUILD_SHIPPING
	DrawDebugLine(GetWorld(), Start, End, FColor::Yellow, false, 7.f);
#endif

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState)
	{
		QueryParams.AddIgnoredActors(BaseGameState->AllEquipments);
	}

	FHitResult OutHit;
	GetWorld()->SweepSingleByChannel(
		OutHit,
		Start,
		End,
		FQuat::Identity,
		ECollisionChannel::ECC_Visibility,
		FCollisionShape::MakeSphere(5.f),
		QueryParams
	);

	if (OutHit.bBlockingHit)
	{
		ServerSprayPaint(RadioIndex, OutHit.ImpactPoint, OutHit.ImpactNormal, OutHit.GetComponent(), OutHit.BoneName);
	}
}

void ABaseCharacter::ServerSprayPaint_Implementation(int32 RadioIndex, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal,
                                                     UPrimitiveComponent* HitComp, FName BoneName)
{
	MulticastSprayPaint(RadioIndex, ImpactPoint, ImpactNormal, HitComp, BoneName);
}

void ABaseCharacter::MulticastSprayPaint_Implementation(int32 RadioIndex, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal,
														UPrimitiveComponent* HitComp, FName BoneName)
{
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CommonAsset)
	{
		// 使用 const 引用，避免每次调用都深拷贝整个 TArray
		const TArray<FSprayPaint>& SprayPaints = AssetSubsystem->CommonAsset->SprayPaints;
		if (SprayPaints.IsValidIndex(RadioIndex))
		{
			if (IsValid(SprayPaintDecal))
			{
				SprayPaintDecal->DestroyComponent();
			}

			// 通过 UDataAssetManager 加载并驻留内存，防止 Decal 销毁后材质被 GC
			UMaterialInterface* DecalMaterial = UDataAssetManager::Get().GetAsset(SprayPaints[RadioIndex].Material);
			if (!DecalMaterial) return;

			// 根据法线计算旋转
			FRotator DecalRotation = FRotationMatrix::MakeFromX(ImpactNormal).Rotator();
			DecalRotation.Roll += 90.f;
			DecalRotation.Yaw += 180.f;

			// 所有客户端（包括发起者）在相同位置生成贴花
			SprayPaintDecal = UGameplayStatics::SpawnDecalAttached(
				DecalMaterial,
				FVector(5.f, 100.f, 100.f),
				HitComp,
				BoneName,
				ImpactPoint,
				DecalRotation,
				EAttachLocation::KeepWorldPosition,
				0.f
			);
		}
	}
}

void ABaseCharacter::NotifyHurt(float TakenDamage, const FVector& CauserLocation)
{
	if (IsLocallyControlled())
	{
		ApplyHurtEffect(TakenDamage, CauserLocation);
	}
	else
	{
		ClientNotifyHurt(TakenDamage, CauserLocation);
	}
}

void ABaseCharacter::ClientNotifyHurt_Implementation(float TakenDamage, FVector_NetQuantize CauserLocation)
{
	ApplyHurtEffect(TakenDamage, CauserLocation);
}

// TODO 改进：血液屏幕方向对应攻击者方向 血液距屏幕边缘距离对应攻击者距离 血液多少对应伤害大小
void ABaseCharacter::ApplyHurtEffect(float TakenDamage, const FVector& CauserLocation)
{
	if (!MID_Hurt)
	{
		UAssetSubsystem* Subsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		if (Subsystem && Subsystem->CharacterCommonAsset && Subsystem->CharacterCommonAsset->MI_Hurt)
		{
			MID_Hurt = UMaterialInstanceDynamic::Create(Subsystem->CharacterCommonAsset->MI_Hurt, this);
			MID_Hurt->SetVectorParameterValue(FName("BloodColor"), BloodColor);
		}
	}
	if (!MID_Hurt) return;

	if (TakenDamage > 0.f)
	{
		// 核心修改：如果当前没有血迹（从无到有），则随机生成 UV 偏移量
		if (CurrentBloodIntensity <= 0.f)
		{
			// 生成 0.0 到 1.0 之间的随机偏移值
			float RandomOffsetX = FMath::RandRange(0.0f, 1.0f);
			float RandomOffsetY = FMath::RandRange(0.0f, 1.0f);
			MID_Hurt->SetScalarParameterValue(FName("OffsetX"), RandomOffsetX);
			MID_Hurt->SetScalarParameterValue(FName("OffsetY"), RandomOffsetY);
		}

		// 根据伤害比例增加血迹强度
		const float MaxHP = GetMaxHealth();
		const float DamageRatio = MaxHP > 0.f ? (TakenDamage / MaxHP) : 1.f;
		float AddedBlood = FMath::Clamp(DamageRatio * 4.f, 0.3f, 1.0f);

		CurrentBloodIntensity = FMath::Clamp(CurrentBloodIntensity + AddedBlood, 0.0f, 1.0f);

		BloodRecoveryDelayTimer = 3.0f;
	}
}

void ABaseCharacter::UpdateHurtEffect(float DeltaSeconds)
{
	if (!IsLocallyControlled() || !MID_Hurt) return;

	if (BloodRecoveryDelayTimer > 0.f)
	{
		BloodRecoveryDelayTimer -= DeltaSeconds;
	}
	else if (CurrentBloodIntensity > 0.f && !bIsDead)
	{
		// 计时器归零后，才开始随着时间衰减血迹
		CurrentBloodIntensity -= BloodRecoveryRate * DeltaSeconds;
		CurrentBloodIntensity = FMath::Max(CurrentBloodIntensity, 0.0f);
	}

	// 褪色
	float HealthRatio = GetMaxHealth() > 0.f ? (GetHealth() / GetMaxHealth()) : 0.f;
	float DesaturationIntensity = 0.f;

	if (HealthRatio <= 0.2f)
	{
		// 基础衰减比例：血量从 20% 降到 0% 时，BaseRatio 从 0 增加到 1
		float BaseRatio = 1.0f - (HealthRatio / 0.2f);
		BaseRatio = FMath::Clamp(BaseRatio, 0.0f, 1.0f);
		// 乘以 0.4，将最大失色程度限制在 40%
		DesaturationIntensity = BaseRatio * 0.4f;
	}

	MID_Hurt->SetScalarParameterValue(FName("BloodIntensity"), CurrentBloodIntensity);
	MID_Hurt->SetScalarParameterValue(FName("DesaturationIntensity"), DesaturationIntensity);

	if (CurrentBloodIntensity <= 0.f && DesaturationIntensity <= 0.f)
	{
		Camera->AddOrUpdateBlendable(MID_Hurt, 0.f);
	}
	else
	{
		Camera->AddOrUpdateBlendable(MID_Hurt, 1.f);
	}
}

void ABaseCharacter::ApplyFlashbangEffect(float InRadius, float InMaxFlashTime, float InMaxCapTime, float InFlashTime, float InDistance, float InAngle)
{
	if (!Camera) return;

	if (!MID_Flashbang)
	{
		UAssetSubsystem* Subsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		if (Subsystem && Subsystem->CharacterCommonAsset && Subsystem->CharacterCommonAsset->MI_Flashbang)
		{
			MID_Flashbang = UMaterialInstanceDynamic::Create(Subsystem->CharacterCommonAsset->MI_Flashbang, this);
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
	Camera->AddOrUpdateBlendable(MID_Flashbang, 1.f);

	// 修复多重闪光弹覆盖 Bug 的核心计算逻辑
	float CurrentTime = GetWorld()->GetTimeSeconds();
	float TotalDuration = InMaxFlashTime + InMaxCapTime; // 取相加适当延长时间，避免效果为执行完就关掉了后处理材质
	float ProposedEndTime = CurrentTime + TotalDuration; // 计算这颗新闪光弹理论上的结束时间

	// 只有当新闪光弹的结束时间 > 当前记录的结束时间时，才去刷新定时器
	if (ProposedEndTime > FlashbangEndTime)
	{
		FlashbangEndTime = ProposedEndTime;

		// 重新设定定时器，剩余等待时间 = 绝对结束时间 - 当前时间
		GetWorldTimerManager().SetTimer(
			TimerHandle_FlashbangEnd,
			this,
			&ABaseCharacter::ClearFlashbangEffect,
			FlashbangEndTime - CurrentTime,
			false
		);
	}
}

void ABaseCharacter::ClearFlashbangEffect()
{
	if (Camera && MID_Flashbang)
	{
		Camera->AddOrUpdateBlendable(MID_Flashbang, 0.f);
	}

	FlashbangEndTime = 0.f;
}

void ABaseCharacter::OnLadderBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                                          bool bFromSweep, const FHitResult& SweepResult)
{
	if (OtherActor && OtherActor->ActorHasTag(ActorTags::Ladder))
	{
		// 如果在冷却期内（刚跳下梯子），拒绝吸附
		if (GetWorld()->GetTimeSeconds() < LadderGrabCooldown)
		{
			return;
		}

		// 防止顶部退后时被吸附的逻辑
		float TriggerTopZ = OtherComp->Bounds.Origin.Z + OtherComp->Bounds.BoxExtent.Z;
		float PlayerBottomZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (PlayerBottomZ >= TriggerTopZ - 10.0f) return;

		if (HasAuthority() || IsLocallyControlled())
		{
			// 【45度掉落修复 1】：记录当前梯子
			CurrentLadder = OtherActor;

			GetCharacterMovement()->SetMovementMode(MOVE_Custom, CMOVE_Ladder);
			GetCharacterMovement()->Velocity = FVector::ZeroVector;
		}
	}
}

void ABaseCharacter::OnLadderEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (OtherActor && OtherActor->ActorHasTag(ActorTags::Ladder))
	{
		if (OtherActor == CurrentLadder)
		{
			CurrentLadder = nullptr;
		}

		if (HasAuthority() || IsLocallyControlled())
		{
			GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			if (GetCharacterMovement()->Velocity.Z > 0)
			{
				FVector PushForward = GetActorForwardVector() * 300.0f;
				GetCharacterMovement()->Velocity += PushForward;
			}
		}
	}
}

void ABaseCharacter::Server_JumpOffLadder_Implementation()
{
	ExitLadderAndJump();
}

void ABaseCharacter::ExitLadderAndJump()
{
	if (MovementComp)
	{
		MovementComp->SetMovementMode(MOVE_Falling);
		// 给一个脱离梯子的初速度
		FVector JumpVelocity = FVector::UpVector * GetJumpZVelocity() + GetActorForwardVector() * -400.f;
		MovementComp->Velocity = JumpVelocity;
	}

	// 设置 0.3 秒的梯子吸附冷却期，这样你的身体在被弹开的瞬间，即使还在 TriggerBox 里，也不会再次触发重叠吸附。
	LadderGrabCooldown = GetWorld()->GetTimeSeconds() + 0.3f;
}

#undef LOCTEXT_NAMESPACE
