#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayTagContainer.h"
#include "EnvironmentManager.generated.h"

class UEnvironmentAsset;
class UAbilitySystemComponent;
class ABaseCharacter;

DECLARE_MULTICAST_DELEGATE(FOnActiveEnvironmentsChanged);

// 用于网络同步的活动环境结构体
USTRUCT(BlueprintType)
struct FActiveEnvironment
{
	GENERATED_BODY()

	UPROPERTY()
	UEnvironmentAsset* EnvAsset;

	FActiveEnvironment() : EnvAsset(nullptr)
	{
	}

	FActiveEnvironment(UEnvironmentAsset* InAsset) : EnvAsset(InAsset)
	{
	}
};

UCLASS(Blueprintable)
class MUTATEARENA_API AEnvironmentManager : public AInfo
{
	GENERATED_BODY()

public:
	AEnvironmentManager();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION()
	bool ActivateEnvironment(FGameplayTag EnvironmentTag);
	UFUNCTION()
	void DeactivateEnvironment(FGameplayTag EnvironmentTag);
	UFUNCTION()
	bool IsEnvironmentActive(FGameplayTag EnvironmentTag) const;

	FOnActiveEnvironmentsChanged OnActiveEnvironmentsChanged;

	// 玩家重生或中途加入时调用，自动补齐当前所有生效的环境效果
	UFUNCTION()
	void ApplyAllActiveEnvironmentsToCharacter(ABaseCharacter* TargetCharacter);
	// 清理指定角色身上的所有环境GE
	void ClearEnvironmentEffectsForASC(UAbilitySystemComponent* ASC);
	
	// 回合重启时清理
	virtual void Reset() override;

protected:
	virtual void BeginPlay() override;

public:
	UPROPERTY(ReplicatedUsing = OnRep_ActiveEnvironments)
	TArray<FActiveEnvironment> ActiveEnvironments;

protected:
	UFUNCTION()
	void OnRep_ActiveEnvironments();

private:
	// 记录每个环境赋予的所有 GE Handle
	TMap<FGameplayTag, TMap<TWeakObjectPtr<UAbilitySystemComponent>, TArray<FActiveGameplayEffectHandle>>> ActiveEnvEffectsMap;

	void RemoveEnvironmentEffects(FGameplayTag EnvironmentTag);
	void ApplyEnvironmentInstanceToCharacter(const FActiveEnvironment& EnvInstance, ABaseCharacter* TargetCharacter);
};
