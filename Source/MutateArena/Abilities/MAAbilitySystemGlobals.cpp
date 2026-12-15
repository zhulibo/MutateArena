#include "MAAbilitySystemGlobals.h"

#include "MAGameplayEffectContext.h"

FGameplayEffectContext* UMAAbilitySystemGlobals::AllocGameplayEffectContext() const
{
	return new FMAGameplayEffectContext();
}
