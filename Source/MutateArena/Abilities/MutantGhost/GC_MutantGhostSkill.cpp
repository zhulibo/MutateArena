#include "GC_MutantGhostSkill.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "MetaSoundSource.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MutateArena/Characters/Mutants/MutantGhost.h"
#include "MutateArena/System/GameplayTags.h"

AGC_MutantGhostSkill::AGC_MutantGhostSkill()
{
	PrimaryActorTick.bCanEverTick = false;
	bAutoDestroyOnRemove = true;
}

bool AGC_MutantGhostSkill::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	if (AMutantGhost* MutantGhost = Cast<AMutantGhost>(MyTarget))
	{
		// 更改材质透明度
		float TargetOpacity = .1f; 

		if (APlayerController* LocalPC = MyTarget->GetWorld()->GetFirstPlayerController())
		{
			if (APawn* LocalPawn = LocalPC->GetPawn())
			{
				if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(LocalPawn))
				{
					if (ASC->HasMatchingGameplayTag(TAG_STATE_DNA_EnhancedVision))
					{
						TargetOpacity = .2f; 
					}
				}
			}
		}

		for (USkeletalMeshComponent* MeshComp : { MutantGhost->GetMesh(), MutantGhost->Mesh1P })
		{
			if (!MeshComp) continue;
			TArray<UMaterialInterface*> MaterialInterfaces = MeshComp->GetMaterials();
			for (int32 i = 0; i < MaterialInterfaces.Num(); ++i)
			{
				UMaterialInstanceDynamic* DynamicMaterial = Cast<UMaterialInstanceDynamic>(MaterialInterfaces[i]);
				if (DynamicMaterial == nullptr)
				{
					DynamicMaterial = MeshComp->CreateAndSetMaterialInstanceDynamic(i);
				}
				if (DynamicMaterial)
				{
					DynamicMaterial->SetScalarParameterValue(FName("Opacity"), TargetOpacity);
				}
			}
		}
		
		MutantGhost->ShowOverheadWidget(false);
		
		if (MutantGhost->IsLocallyControlled())
		{
			if (SkillActivationSound)
			{
				UGameplayStatics::PlaySound2D(MutantGhost, SkillActivationSound);
			}
		}
	}

	return Super::WhileActive_Implementation(MyTarget, Parameters);
}

bool AGC_MutantGhostSkill::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	if (AMutantGhost* MutantGhost = Cast<AMutantGhost>(MyTarget))
	{
		for (USkeletalMeshComponent* MeshComp : { MutantGhost->GetMesh(), MutantGhost->Mesh1P })
		{
			if (!MeshComp) continue;
			TArray<UMaterialInterface*> MaterialInterfaces = MeshComp->GetMaterials();
			for (int32 i = 0; i < MaterialInterfaces.Num(); ++i)
			{
				UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(MaterialInterfaces[i]);
				if (MID == nullptr)
				{
					MID = MeshComp->CreateAndSetMaterialInstanceDynamic(i);
				}
				if (MID)
				{
					MID->SetScalarParameterValue(FName("Opacity"), .8f);
				}
			}
		}
		
		if (!MutantGhost->bIsDead)
		{
			MutantGhost->ShowOverheadWidget(true);
		}
	}

	return Super::OnRemove_Implementation(MyTarget, Parameters);
}
