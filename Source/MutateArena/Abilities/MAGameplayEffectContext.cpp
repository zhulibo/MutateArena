#include "MAGameplayEffectContext.h"

FMAGameplayEffectContext* FMAGameplayEffectContext::ExtractEffectContext(FGameplayEffectContextHandle& Handle)
{
	FGameplayEffectContext* BaseEffectContext = Handle.Get();
	if (BaseEffectContext && BaseEffectContext->GetScriptStruct()->IsChildOf(FMAGameplayEffectContext::StaticStruct()))
	{
		return static_cast<FMAGameplayEffectContext*>(BaseEffectContext);
	}
	return nullptr;
}

const FMAGameplayEffectContext* FMAGameplayEffectContext::ExtractEffectContext(const FGameplayEffectContextHandle& Handle)
{
	const FGameplayEffectContext* BaseEffectContext = Handle.Get();
	if (BaseEffectContext && BaseEffectContext->GetScriptStruct()->IsChildOf(FMAGameplayEffectContext::StaticStruct()))
	{
		return static_cast<const FMAGameplayEffectContext*>(BaseEffectContext);
	}
	return nullptr;
}

void FMAGameplayEffectContext::SetShotDirection(const FVector& InShotDirection)
{
	const FVector SafeDir = InShotDirection.GetSafeNormal();
	ShotDirection = SafeDir;
	bHasShotDirection = !SafeDir.IsNearlyZero();
}

bool FMAGameplayEffectContext::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	if (!FGameplayEffectContext::NetSerialize(Ar, Map, bOutSuccess))
	{
		return false;
	}

	uint8 RepBits = 0;
	if (Ar.IsSaving() && bHasShotDirection)
	{
		RepBits |= 1 << 0;
	}

	Ar.SerializeBits(&RepBits, 1);

	if (RepBits & (1 << 0))
	{
		bHasShotDirection = true;
		ShotDirection.NetSerialize(Ar, Map, bOutSuccess);
	}
	else if (Ar.IsLoading())
	{
		bHasShotDirection = false;
		ShotDirection = FVector::ZeroVector;
	}

	return true;
}
