#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameplayCueInterface.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/Character.h"
#include "MutateArena/Interfaces/CombatTarget.h"
#include "BaseCharacter.generated.h"

class USceneCaptureComponent2D;
class UCharacterAsset;

UCLASS(Abstract)
class MUTATEARENA_API ABaseCharacter : public ACharacter, public IAbilitySystemInterface, public IGameplayCueInterface, public ICombatTarget
{
	GENERATED_BODY()

public:
	ABaseCharacter(const FObjectInitializer& ObjectInitializer);
	
	UPROPERTY(VisibleAnywhere)
	class UCameraComponent* Camera;
	UPROPERTY(VisibleAnywhere)
	USkeletalMeshComponent* Mesh1P;
	virtual USkeletalMeshComponent* GetMesh3P() const { return GetMesh(); }
	UPROPERTY()
	class UMAMovementComponent* MovementComp;
	
	UPROPERTY(VisibleAnywhere)
	USceneCaptureComponent2D* SceneCapture;
	UPROPERTY(VisibleAnywhere)
	class UWidgetComponent* OverheadWidget;
	UPROPERTY()
	class UOverheadWidget* OverheadWidgetClass;
	UPROPERTY(VisibleAnywhere)
	class UInteractorComponent* InteractorComp;
	UPROPERTY(VisibleAnywhere)
	class UAutoHostComponent* AutoHostComp;
	// AFK
	UPROPERTY(EditAnywhere)
	class UStateTreeComponent* StateTreeComp;
	UPROPERTY(EditAnywhere)
	class UAIPerceptionComponent* AIPerceptionComp;
	UPROPERTY(EditAnywhere)
	class UAIPerceptionStimuliSourceComponent* StimuliSourceComp;
	UPROPERTY(EditAnywhere)
	class UAISenseConfig_Sight* SightConfig;
	
	UPROPERTY(VisibleAnywhere)
	class USpringArmComponent* MinimapBoom;
	UPROPERTY(VisibleAnywhere)
	USceneCaptureComponent2D* MinimapCapture;
	UPROPERTY(VisibleAnywhere)
	class UMinimapComponent* MinimapComp;
	
	UPROPERTY(VisibleAnywhere)
	class UFootstepComponent* FootstepComp;
	UPROPERTY(VisibleAnywhere)
	class UScreenEffectComponent* ScreenEffectComp;
	UPROPERTY(VisibleAnywhere)
	class UCommunicationComponent* CommunicationComp;
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void Destroyed() override;
	
	virtual bool CanJumpInternal_Implementation() const override;
	
protected:
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;
	UPROPERTY()
	class UStorageSubsystem* StorageSubsystem;
	UPROPERTY()
	class ABaseMode* BaseMode;
	UPROPERTY()
	class ABaseGameState* BaseGameState;
	UPROPERTY()
	class ABasePlayerState* BasePlayerState;
	UPROPERTY()
	class ABaseController* BaseController;
	
public:
	// 标准行走速度参考值，用于计算行走动画播放速度。
	UPROPERTY()
	float Level1MaxWalkSpeed = 500.f;

	bool bIsPlayerStateTeamReady = false;
protected:
	void PollInit_PlayerStateTeam();

	bool bIsControllerAndPSAndTeamReady = false;
	void PollInit_ControllerAndPSAndTeam();
	bool bIsLocallyControllerReady = false;
	virtual void OnLocallyControllerReady();
	
public:
	UPROPERTY()
	float AimPitch = 0.f;
protected:
	void CalcAimPitch();
public:
	float MappingAimPitch(float TempAimPitch);
	bool bIsCurrentViewTarget = false;
	virtual void BecomeViewTarget(APlayerController* PC) override;
	virtual void EndViewTarget(APlayerController* PC) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	bool IsLocalThirdPersonSpectating() const;
	void RefreshFirstPersonViewMode();
protected:
	void UpdateFirstPersonPitch(float DeltaTime);
	virtual void SetFirstPersonViewMode(bool bFirstPerson);

	// GAS
	UPROPERTY()
	class UMAAbilitySystemComponent* ASC;
	UPROPERTY()
	class UAttributeSetBase* AttributeSetBase;
	virtual void InitAbilityActorInfo();
	virtual void OnASCInit();

public:
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void HandleGameplayCue(UObject* Self, FGameplayTag GameplayCueTag, EGameplayCueEvent::Type EventType, const FGameplayCueParameters& Parameters) override;

	// ICombatTarget
	virtual bool IsCombatTargetDead() const override { return bIsDead; }
	virtual void NotifyCombatHurt(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag) override;
	virtual void HandleCombatDeath(const FVector& HitLocation, const FVector& HitDirection, AActor* KillerActor = nullptr, const FVector& SourceLocation = FVector::ZeroVector) override;

	// 原生 TakeDamage 误用哨兵：角色伤害必须走 ULibraryCombat / GAS
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	UAttributeSetBase* GetAttributeSetBase();
	float GetMaxHealth();
	float GetHealth();
	float GetDamageReceivedMul();
	float GetRepelReceivedMul();
	float GetCharacterLevel();
	float GetMaxWalkSpeed() const;
	// 获取角色当前状态下的额外移速倍率（如人类持枪/机瞄倍率，突变体默认 1.f）
	virtual float GetMoveSpeedMultiplier() const { return 1.f; }
	float GetJumpZVelocity();
	float GetBodyResistance();

	UPROPERTY(EditAnywhere, Category = "Hurt")
	FColor BloodColor;
	// 屏幕血滴尺寸映射的单发参考伤害区间 [最小血滴伤害, 最大血滴伤害]
	UPROPERTY(EditAnywhere, Category = "Hurt")
	FVector2D HurtDamageRange = FVector2D(8.f, 65.f);
	// 近战刀伤/爪伤屏幕血痕映射的参考伤害区间 [轻击参考伤害, 重击参考伤害]
	UPROPERTY(EditAnywhere, Category = "Hurt")
	FVector2D MeleeHurtDamageRange = FVector2D(40.f, 400.f);
	// 头部骨骼名称列表（供爆头判定，未命中列表时兼容匹配包含 "head" 的骨骼名）
	UPROPERTY(EditAnywhere, Category = "Hurt")
	TArray<FName> HeadBoneNames = { FName(TEXT("head")) };
	virtual bool IsHeadBone(FName BoneName) const;
	virtual bool IsAimingDownSights() const { return false; }

	// 懒加载角色数据资产（PossessedBy 可能早于 BeginPlay，客户端 Multicast 也可能早于 BeginPlay）
	virtual const UCharacterAsset* GetCharacterAsset() PURE_VIRTUAL(ABaseCharacter::GetCharacterAsset, return nullptr;);
protected:
	// 基础运动
	virtual void MoveStarted(const struct FInputActionValue& Value) {}
	void Move(const FInputActionValue& Value);
	virtual void MoveCompleted(const FInputActionValue& Value) {}
	void LookMouse(const FInputActionValue& Value);
	void LookStick(const FInputActionValue& Value);
	virtual void OnLookInput(float YawInput, float PitchInput) {}
	void JumpButtonPressed(const FInputActionValue& Value);
	void JumpButtonReleased(const FInputActionValue& Value);
	void CrouchButtonPressed(const FInputActionValue& Value);
	void CrouchButtonReleased(const FInputActionValue& Value);

	// 血量与死亡
public:
	UPROPERTY(ReplicatedUsing = OnRep_bIsDead)
	bool bIsDead = false;
	UFUNCTION()
	virtual void OnRep_bIsDead();
	UFUNCTION()
	virtual void OnDead();
	void Die(const FVector& HitLocation = FVector::ZeroVector, const FVector& HitDirection = FVector::ZeroVector, AActor* KillerActor = nullptr, const FVector& SourceLocation = FVector::ZeroVector);
	bool CanManuallyOrbitDeathCamera() const;
	void NotifyDeathCameraManualControl();

protected:
	// 死亡时由服务端写入，用于布娃娃冲量（与 bIsDead 同帧复制，客户端 OnRep_bIsDead 时已就绪）
	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal DeathHitDirection;
	UPROPERTY(Replicated)
	FVector_NetQuantize DeathHitLocation;
	// 死亡时由服务端写入，用于死亡相机初始转向击杀者（与 bIsDead 同帧复制，客户端 OnRep_bIsDead 时已就绪）
	UPROPERTY(Replicated)
	TObjectPtr<AActor> DeathKillerActor = nullptr;
	UPROPERTY(Replicated)
	FVector_NetQuantize DeathSourceLocation = FVector::ZeroVector;

	// 死亡第三人称轨道相机参数（在 CalcCamera 中围绕 GetMesh3P()->Bounds.Origin 虚拟轨道计算，无需改动 Camera 挂载）
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraArmLength = 220.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraPivotZOffset = 45.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraProbeSize = 12.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraMinPitch = -75.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraMaxPitch = 75.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraDefaultPitch = -25.f;
	// 自动转向击杀者时的俯仰角上限（保持略微俯视，避免平地击杀时反向拉臂把相机压到地面擦地抖动）
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraAutoMaxPitch = -10.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraArmInterpSpeed = 6.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraPivotInterpSpeed = 5.f;
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraRotInterpSpeed = 8.f;
	// 死亡后短暂宽限期（秒），防止死前最后一帧甩鼠惯性立刻打断自动转向击杀者
	UPROPERTY(EditAnywhere, Category = "Dead|Camera")
	float DeathCameraManualControlDelay = 0.25f;

	bool bDeathCameraManualControl = false;
	double DeathStartTime = -100.0;
	float DeathCameraCurrentArmLength = 0.f;
	FVector DeathCameraPivot = FVector::ZeroVector;
	FRotator DeathCameraRot = FRotator::ZeroRotator;
	FVector DeathCameraForward2D = FVector::ForwardVector;
	// 布娃娃受击骨骼的速度变化（cm/s）
	UPROPERTY(EditAnywhere, Category = "Dead")
	float DeathImpulse = 2000.f;
	// 需在开启物理模拟后调用
	void ApplyDeathImpulse();

	void OnMaxHealthChanged(const FOnAttributeChangeData& Data);
	virtual void OnHealthChanged(const FOnAttributeChangeData& Data);
	void OnJumpZVelocityChanged(const FOnAttributeChangeData& Data);
	void OnMaxWalkSpeedChanged(const FOnAttributeChangeData& Data);
	void RefreshLevel1MaxWalkSpeed();

	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode) override;
	// 更新目标眼高，并计算切换瞬间的胶囊体位移补偿以消除镜头跳变
	void UpdateEyeHeightTarget(float NewTargetEyeHeight, float AdditionalCapsuleOffset = 0.f);
	// 每帧平滑插值消除眼高偏移补偿
	void UpdateEyeHeightOffset(float DeltaSeconds);
	// 将最终计算出的眼高同步应用到 Camera、Mesh1P 和 OverheadWidget
	void ApplyEyeHeightToComponents();
	// 当前目标眼高（站立/空中下蹲为 75.f，地面下蹲为 45.f）
	float TargetEyeHeight = 75.f;
	// 当前平滑过渡中的视线 Z 轴偏移补偿量
	float CurrentCameraZOffset = 0.f;
	// 下蹲/站起时第一人称视角的平滑插值速度
	UPROPERTY()
	float CrouchEyeOffsetInterpSpeed = 12.f;
	// 头顶 UI 相对当前眼高（FinalEyeZ）的额外 Z 轴偏移（紧贴头顶即可），可在蓝图中按角色体型调整
	UPROPERTY(EditAnywhere)
	float OverheadWidgetZOffset = 20.f;
	
	// 连跳 测试结果 跳1.1m 跳蹲1.2m 连跳1.3m 跳跳蹲1.5m
	// 记录在空中按下跳跃键的时间戳
	double LastJumpPressedTime = -100.f;
	// 跌落
	virtual void Landed(const FHitResult& Hit) override;
protected:
	virtual void FellOutOfWorld(const UDamageType& DmgType) override;
	
};
