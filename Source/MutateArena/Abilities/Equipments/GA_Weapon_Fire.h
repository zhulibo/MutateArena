#pragma once

#include "CoreMinimal.h"
#include "GA_Equipment.h"
#include "GA_Weapon_Fire.generated.h"

USTRUCT(BlueprintType)
struct FGameplayAbilityTargetData_FireInfo : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize SpawnLocation = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantize FinalTarget = FVector::ZeroVector;

	UPROPERTY()
	int32 SpreadSeed = 0;

	UPROPERTY()
	uint8 ShotCount = 1;

	// 返回静态结构体信息
	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FGameplayAbilityTargetData_FireInfo::StaticStruct();
	}

	// 网络序列化（决定了数据怎么在网线中打包传输）
	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess)
	{
		const bool bSpawnSuccess = SpawnLocation.NetSerialize(Ar, Map, bOutSuccess);
		const bool bTargetSuccess = FinalTarget.NetSerialize(Ar, Map, bOutSuccess);
		Ar << SpreadSeed;
		Ar << ShotCount;
		bOutSuccess = bSpawnSuccess && bTargetSuccess && !Ar.IsError();
		return bOutSuccess;
	}
};

// 向 UE 底层注册这个结构体支持网络序列化
template<>
struct TStructOpsTypeTraits<FGameplayAbilityTargetData_FireInfo> : public TStructOpsTypeTraitsBase2<FGameplayAbilityTargetData_FireInfo>
{
	enum { WithNetSerializer = true };
};

UCLASS(Abstract)
class MUTATEARENA_API UGA_Weapon_Fire : public UGA_Equipment
{
	GENERATED_BODY()

public:
	UGA_Weapon_Fire();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	                                const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	                             const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UFUNCTION()
	void LocalFireOnce();
	// 用来接收解包数据的函数
	UFUNCTION()
	void OnTargetDataReceived(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ActivationTag);
	
	UFUNCTION()
	void StartFireLoop();

	UFUNCTION()
	void OnFireIntervalFinished();

private:
	// 本地连发理想下一次击发时间戳（补偿每帧余数，消除高低帧率下的实际射速偏差）
	double NextFireTime = 0.0;
};
