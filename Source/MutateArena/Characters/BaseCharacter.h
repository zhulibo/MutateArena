#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameplayCueInterface.h"
#include "GameplayEffectTypes.h"
#include "ModularCharacter.h"
#include "MutateArena/Interfaces/CombatTarget.h"
#include "BaseCharacter.generated.h"

class USceneCaptureComponent2D;
class UCharacterAsset;
class AWaterPool;
enum class ECommonInputType : uint8;

UCLASS(Abstract)
class MUTATEARENA_API ABaseCharacter : public AModularCharacter, public IAbilitySystemInterface, public IGameplayCueInterface, public ICombatTarget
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
	
	UFUNCTION()
	void OnInputMethodChanged(ECommonInputType TempInputType);
	UFUNCTION(Server, Unreliable)
	void ServerSetInputType(ECommonInputType TempInputType);
	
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
	virtual void HandleCombatDeath(const FVector& HitLocation, const FVector& HitDirection) override;

	// 原生 TakeDamage 误用哨兵：角色伤害必须走 ULibraryCombat / GAS
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	UAttributeSetBase* GetAttributeSetBase();
	float GetMaxHealth();
	float GetHealth();
	float GetDamageReceivedMul();
	float GetRepelReceivedMul();
	float GetCharacterLevel();
	float GetMaxWalkSpeed();
	float GetJumpZVelocity();
	float GetBodyResistance();

	UPROPERTY(EditAnywhere, Category = "Hurt")
	FColor BloodColor;
	// 屏幕血滴尺寸映射的单发参考伤害区间 [最小血滴伤害, 最大血滴伤害]
	UPROPERTY(EditAnywhere, Category = "Hurt")
	FVector2D HurtDamageRange = FVector2D(8.f, 65.f);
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
	void Die(const FVector& HitLocation = FVector::ZeroVector, const FVector& HitDirection = FVector::ZeroVector);

protected:
	// 死亡时由服务端写入，用于布娃娃冲量（与 bIsDead 同帧复制，客户端 OnRep_bIsDead 时已就绪）
	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal DeathHitDirection;
	UPROPERTY(Replicated)
	FVector_NetQuantize DeathHitLocation;
	// 布娃娃受击骨骼的速度变化（cm/s）
	UPROPERTY(EditAnywhere, Category = "Dead")
	float DeathImpulse = 2000.f;
	// 需在开启物理模拟后调用
	void ApplyDeathImpulse();

	void OnMaxHealthChanged(const FOnAttributeChangeData& Data);
	virtual void OnHealthChanged(const FOnAttributeChangeData& Data);
	void OnJumpZVelocityChanged(const FOnAttributeChangeData& Data);
	void OnMaxWalkSpeedChanged(const FOnAttributeChangeData& Data);
public:
	virtual void UpdateMaxWalkSpeed();
protected:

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
public:
	// 当前所在水池（由 WaterPool 的水面 Overlap 维护，用于脚步/落地在水面高度生成水花）
	TWeakObjectPtr<AWaterPool> CurrentWaterPool;
protected:
	virtual void FellOutOfWorld(const UDamageType& DmgType) override;
	
};
