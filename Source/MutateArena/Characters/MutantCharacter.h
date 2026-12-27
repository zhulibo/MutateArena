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

	UPROPERTY(VisibleAnywhere)
	class UMutantMeleeComponent* MutantMeleeComp;
	
	// 值由 AMutationMode::SpawnMutantCharacter 延迟生成时传入
	UPROPERTY(Replicated)
	EMutantName MutantName;
	const UMutantAsset* GetMutantAsset();
	virtual const UCharacterAsset* GetCharacterAsset() override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;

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
	bool bIsMoveInputActive = false;
	void ResetRestoreTimerIfStill();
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
	
	UFUNCTION(Server, Reliable)
	void ServerApplyDamage(AActor* OtherActor, float Damage);
	virtual void ServerApplyDamage_Implementation(AActor* OtherActor, float Damage);

	virtual void OnDead() override;
	UPROPERTY(Replicated)
	bool bKilledByMelee = false;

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
