#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "MutateArena/MutateArena.h"
#include "EnvironmentAsset.generated.h"

class UGameplayEffect;

UCLASS()
class MUTATEARENA_API UEnvironmentAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FGameplayTag EnvironmentTag;
	
	UPROPERTY(EditAnywhere)
	FText ShowName;
	
	UPROPERTY(EditAnywhere)
	FText Desc;

	UPROPERTY(EditAnywhere)
	TArray<TSubclassOf<UGameplayEffect>> HumanEffects;

	UPROPERTY(EditAnywhere)
	TArray<TSubclassOf<UGameplayEffect>> MutantEffects;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(DataAsset::Environment, GetFName());
	}
};
