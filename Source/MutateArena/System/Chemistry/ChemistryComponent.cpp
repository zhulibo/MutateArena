#include "ChemistryComponent.h"
#include "ChemistrySubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"

UChemistryComponent::UChemistryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UChemistryComponent::BindVolume(UPrimitiveComponent* InVolume)
{
	if (!InVolume) return;

	BoundVolumes.AddUnique(InVolume);
	InVolume->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnVolumeBeginOverlap);
}

void UChemistryComponent::SetStimulusActive(bool bActive)
{
	if (bStimulusActive == bActive) return;

	bStimulusActive = bActive;
	if (bStimulusActive)
	{
		EvaluateCurrentOverlaps();
	}
}

void UChemistryComponent::EvaluateCurrentOverlaps()
{
	if (!bStimulusActive || !GetWorld()) return;

	UChemistrySubsystem* ChemSys = GetWorld()->GetSubsystem<UChemistrySubsystem>();
	if (!ChemSys) return;

	TSet<UChemistryComponent*> EvaluatedTargets;
	const FVector MyLoc = GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;

	for (const TWeakObjectPtr<UPrimitiveComponent>& WeakVolume : BoundVolumes)
	{
		UPrimitiveComponent* Volume = WeakVolume.Get();
		if (!Volume) continue;

		TArray<UPrimitiveComponent*> OverlappingComps;
		Volume->GetOverlappingComponents(OverlappingComps);

		for (UPrimitiveComponent* OtherComp : OverlappingComps)
		{
			if (!OtherComp) continue;
			AActor* OtherActor = OtherComp->GetOwner();
			if (!OtherActor || OtherActor == GetOwner()) continue;

			UChemistryComponent* OtherChem = OtherActor->FindComponentByClass<UChemistryComponent>();
			if (!OtherChem || OtherChem == this || EvaluatedTargets.Contains(OtherChem)) continue;
			if (OtherChem->BoundVolumes.Num() > 0 && !OtherChem->BoundVolumes.Contains(OtherComp)) continue;

			EvaluatedTargets.Add(OtherChem);

			const FVector OtherLoc = OtherActor->GetActorLocation();
			const FVector MidPoint = (MyLoc + OtherLoc) * 0.5f;

			// 双向各评估一次（如烟雾生成在火堆上时，同时确保烟->火和火->烟都能触发）
			ChemSys->EvaluateDirectionalInteraction(OtherChem, this, MidPoint, OtherActor->GetVelocity().GetSafeNormal());
			ChemSys->EvaluateDirectionalInteraction(this, OtherChem, MidPoint, GetOwner() ? GetOwner()->GetVelocity().GetSafeNormal() : FVector::ZeroVector);
		}
	}
}

bool UChemistryComponent::HasAnyTag(FGameplayTag Tag) const
{
	if (!Tag.IsValid()) return false;
	return MaterialTags.HasTag(Tag) || ElementTags.HasTag(Tag) || StateTags.HasTag(Tag);
}

bool UChemistryComponent::HasElementTag(FGameplayTag Tag) const
{
	if (!bStimulusActive || !Tag.IsValid()) return false;
	return ElementTags.HasTag(Tag);
}

bool UChemistryComponent::IsOverlappingElement(FGameplayTag ElementTag, UChemistryComponent** OutSourceComp) const
{
	if (!ElementTag.IsValid()) return false;

	for (const TWeakObjectPtr<UPrimitiveComponent>& WeakVolume : BoundVolumes)
	{
		UPrimitiveComponent* Volume = WeakVolume.Get();
		if (!Volume) continue;

		TArray<UPrimitiveComponent*> OverlappingComps;
		Volume->GetOverlappingComponents(OverlappingComps);

		for (UPrimitiveComponent* OtherComp : OverlappingComps)
		{
			if (!OtherComp) continue;
			AActor* OtherActor = OtherComp->GetOwner();
			if (!OtherActor || OtherActor == GetOwner()) continue;

			UChemistryComponent* OtherChem = OtherActor->FindComponentByClass<UChemistryComponent>();
			if (!OtherChem || OtherChem == this) continue;
			if (OtherChem->BoundVolumes.Num() > 0 && !OtherChem->BoundVolumes.Contains(OtherComp)) continue;

			if (OtherChem->HasElementTag(ElementTag))
			{
				if (OutSourceComp)
				{
					*OutSourceComp = OtherChem;
				}
				return true;
			}
		}
	}

	return false;
}

void UChemistryComponent::NotifyReaction(const FChemistryReactionContext& Context)
{
	OnReaction.Broadcast(Context);
}

void UChemistryComponent::OnVolumeBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                                               bool bFromSweep, const FHitResult& SweepResult)
{
	if (!bStimulusActive || !OtherActor || OtherActor == GetOwner() || !GetWorld()) return;

	UChemistryComponent* OtherChem = OtherActor->FindComponentByClass<UChemistryComponent>();
	if (!OtherChem || OtherChem == this) return;
	if (OtherChem->BoundVolumes.Num() > 0 && !OtherChem->BoundVolumes.Contains(OtherComp)) return;

	UChemistrySubsystem* ChemSys = GetWorld()->GetSubsystem<UChemistrySubsystem>();
	if (!ChemSys) return;

	const FVector ContactOrigin = (bFromSweep && !SweepResult.bStartPenetrating && !SweepResult.ImpactPoint.IsNearlyZero())
		? FVector(SweepResult.ImpactPoint)
		: GetOwner()->GetActorLocation();
	const FVector StimulusDir = OtherActor->GetVelocity().GetSafeNormal();

	// 仅单向结算 (OtherChem -> this)：Overlap 双方各会收到一次回调，避免重复触发
	ChemSys->EvaluateDirectionalInteraction(OtherChem, this, ContactOrigin, StimulusDir);
}
