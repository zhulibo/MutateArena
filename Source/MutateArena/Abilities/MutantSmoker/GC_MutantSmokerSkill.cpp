#include "GC_MutantSmokerSkill.h"

#include "MetaSoundSource.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/Characters/Mutants/MutantSmoker.h"

AGC_MutantSmokerSkill::AGC_MutantSmokerSkill()
{
	PrimaryActorTick.bCanEverTick = false;

	bAutoDestroyOnRemove = true;
}

bool AGC_MutantSmokerSkill::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	if (AMutantSmoker* MutantSmoker = Cast<AMutantSmoker>(MyTarget))
	{
		if (MutantSmoker->IsLocallyControlled() && SkillActivationSound)
		{
			UGameplayStatics::PlaySound2D(MutantSmoker, SkillActivationSound);
		}
	}

	return Super::WhileActive_Implementation(MyTarget, Parameters);
}
