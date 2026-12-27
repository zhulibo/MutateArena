#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "MAGameplayEffectContext.generated.h"

/**
 * 自定义 GameplayEffect 上下文：显式携带受击方向，替代通过 HitResult.TraceStart/TraceEnd 编码的写法
 */
USTRUCT()
struct MUTATEARENA_API FMAGameplayEffectContext : public FGameplayEffectContext
{
	GENERATED_BODY()

public:
	static FMAGameplayEffectContext* ExtractEffectContext(FGameplayEffectContextHandle& Handle);
	static const FMAGameplayEffectContext* ExtractEffectContext(const FGameplayEffectContextHandle& Handle);

	void SetShotDirection(const FVector& InShotDirection);
	FVector GetShotDirection() const { return ShotDirection; }
	bool HasShotDirection() const { return bHasShotDirection; }

	void SetIsHeadshot(bool bInIsHeadshot) { bIsHeadshot = bInIsHeadshot; }
	bool IsHeadshot() const { return bIsHeadshot; }

	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FMAGameplayEffectContext::StaticStruct();
	}

	virtual FGameplayEffectContext* Duplicate() const override
	{
		FMAGameplayEffectContext* NewContext = new FMAGameplayEffectContext();
		*NewContext = *this;
		if (GetHitResult())
		{
			NewContext->AddHitResult(*GetHitResult(), true);
		}
		return NewContext;
	}

	virtual bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess) override;

protected:
	// 归一化射击/受击方向，用于死亡布娃娃冲量
	UPROPERTY()
	FVector_NetQuantizeNormal ShotDirection = FVector::ZeroVector;

	UPROPERTY()
	bool bHasShotDirection = false;

	UPROPERTY()
	bool bIsHeadshot = false;
};

template<>
struct TStructOpsTypeTraits<FMAGameplayEffectContext> : public TStructOpsTypeTraitsBase2<FMAGameplayEffectContext>
{
	enum
	{
		WithNetSerializer = true,
		WithCopy = true
	};
};
