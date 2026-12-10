#pragma once

#include "CoreMinimal.h"
#include "BaseCharacter.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "MutateArena/Interfaces/Interactable.h"
#include "MutantCharacter.generated.h"

class UMutantAsset;
enum class EMutantName : uint8;
enum class ESpawnMutantReason : uint8;

UCLASS(Abstract)
class MUTATEARENA_API AMutantCharacter : public ABaseCharacter, public IInteractable
{
	GENERATED_BODY()

public:
	AMutantCharacter(const FObjectInitializer& ObjectInitializer);
	
	// 值由 AMutationMode::SpawnMutantCharacter 延迟生成时传入
	UPROPERTY(Replicated)
	EMutantName MutantName;
	const UMutantAsset* GetMutantAsset();
	virtual const UCharacterAsset* GetCharacterAsset() override;

	float LastRepelTime = 0.f;
	UPROPERTY()
	float RepelCooldown = 0.2f;
	void ApplySuppressionForce(FVector HitDirection, float PushStrength);
	UFUNCTION(Client, Reliable)
	void Client_PredictSuppressionForce(FVector HitDirection, float PushStrength);
	void ExecuteRootMotionPush(FVector HitDirection, float PushStrength, float Duration);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void Destroyed() override;

protected:
	UPROPERTY(Transient)
	TObjectPtr<const UMutantAsset> MutantAsset = nullptr;
	UPROPERTY()
	class AMutationMode* MutationMode;
	UPROPERTY()
	class AMutationController* MutationController;
	UPROPERTY()
	class UAnimInstMutant* AnimInstMutant;
	UPROPERTY()
	class UAnimInstMutant1P* AnimInstMutant1P;

public:
	// 获取当前视角下用于攻击检测的可见网格体（1P 视角优先使用 Mesh1P，3P 视角使用 GetMesh()）
	USkeletalMeshComponent* GetVisibleMesh() const;

protected:
	virtual void OnLocallyControllerReady() override;
	
public:
	// GAS
	UPROPERTY()
	ESpawnMutantReason SpawnMutantReason;
protected:
	virtual void OnASCInit() override;
	void OnLocalSkillCooldownTagChanged(FGameplayTag GameplayTag, int32 TagCount);
	void OnLocalCharacterLevelChanged(const FOnAttributeChangeData& Data);
	virtual void OnHealthChanged(const FOnAttributeChangeData& Data) override;
	void SkillButtonPressed(const FInputActionValue& Value);
	virtual void MoveStarted(const FInputActionValue& Value) override;
	virtual void MoveCompleted(const FInputActionValue& Value) override;
	UPROPERTY()
	FTimerHandle StillTimerHandle;
	bool bHasActivateRestoreAbility = false;
	void ActivateRestoreAbility();
	void EndRestoreAbility();

	// 攻击
public:
	virtual void LightAttackButtonPressed(const FInputActionValue& Value);
	virtual void LightAttackButtonReleased(const FInputActionValue& Value);
	virtual void HeavyAttackButtonPressed(const FInputActionValue& Value);
	virtual void HeavyAttackButtonReleased(const FInputActionValue& Value);
	UPROPERTY(Replicated)
	bool bIsLightAttack = false;
	UPROPERTY()
	TArray<AActor*> RightHandHitEnemies;
	UPROPERTY()
	TArray<AActor*> LeftHandHitEnemies;
	virtual void RightHandAttackBegin();
	virtual void RightHandAttackEnd();
	virtual void LeftHandAttackBegin();
	virtual void LeftHandAttackEnd();
	void ClearHitEnemies();
protected:
	bool bIsRightHandAttacking = false;
	bool bIsLeftHandAttacking = false;
	TMap<FName, FVector> RightHandPreviousSocketLocations;
	TMap<FName, FVector> LeftHandPreviousSocketLocations;
	FCollisionObjectQueryParams MutantObjectQueryParams;
	void SetMutantTraceObjectTypes();
	// 统一处理手的扫掠
	void PerformHandTrace(const TArray<FName>& TraceSockets, TMap<FName, FVector>& PreviousSocketLocations, bool bIsRightHand);
	// 处理检测击中
	void ProcessMutantHit(const FHitResult& HitResult, const FVector& TraceDirection, bool bIsRightHand);
	// 播放击中墙体/静态物体的贴花与音效
	void SpawnHitWallEffects(const FHitResult& HitResult, const FVector& TraceDirection);
	// 记录单次右手挥击中是否已经击中过墙壁
	bool bRightHandHasHitWall = false;
	// 记录单次左手挥击中是否已经击中过墙壁
	bool bLeftHandHasHitWall = false;
	
public:
	UFUNCTION(Server, Reliable)
	void ServerApplyDamage(AActor* OtherActor, float Damage);
	virtual void ServerApplyDamage_Implementation(AActor* OtherActor, float Damage);
protected:
	UFUNCTION()
	virtual void DropBlood(USkeletalMeshComponent* MeshComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, float Damage, const FHitResult& TraceHitResult);

	UFUNCTION()
	void MutantReceiveDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* AttackerController, AActor* DamageCauser);
public:
	virtual void OnRep_bIsDead() override;
	virtual void OnDead() override;
	UPROPERTY(Replicated)
	bool bKilledByMelee = false;
	void MutantDead(bool bTempKilledByMelee);
protected:
	void RemoveMappingContext();

public:
	UFUNCTION(Server, Reliable)
	void ServerSelectMutant(EMutantName TempMutantName);

	// 交互
	virtual bool CanInteract(ABaseCharacter* Interactor) override;
	virtual void OnInteract_Server(ABaseCharacter* Interactor) override;
protected:
	void AddRageOnSuck();
	UPROPERTY(ReplicatedUsing = OnRep_bSuckedDry)
	bool bSuckedDry = false;
	void SetIsSuckedDry(bool TempBSuckedDry);
	UFUNCTION()
	void OnRep_bSuckedDry();
	void SetDeadMaterial();
	
};
