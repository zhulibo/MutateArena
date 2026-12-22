#include "ChemistrySubsystem.h"
#include "ChemistryComponent.h"
#include "Engine/DataTable.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/System/GameplayTags.h"

void UChemistrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	auto AddRule = [this](const FGameplayTag& SourceTag, const FGameplayTag& TargetTag, const FGameplayTag& ReactionTag, bool bAuthorityOnly)
	{
		FChemistryRule Rule;
		Rule.SourceTag = SourceTag;
		Rule.TargetTag = TargetTag;
		Rule.ReactionTag = ReactionTag;
		Rule.bAuthorityOnly = bAuthorityOnly;
		RegisterRule(Rule);
	};

	// 注册默认涌现规则矩阵
	AddRule(TAG_CHEM_ELEMENT_WATER, TAG_CHEM_ELEMENT_FIRE, TAG_CHEM_REACTION_EXTINGUISH, true);
	AddRule(TAG_CHEM_ELEMENT_SMOKE, TAG_CHEM_ELEMENT_FIRE, TAG_CHEM_REACTION_EXTINGUISH, true);
	AddRule(TAG_CHEM_ELEMENT_WATER, TAG_CHEM_MATERIAL_ELECTRONICS, TAG_CHEM_REACTION_DAMPEN, true);
	AddRule(TAG_CHEM_ELEMENT_EXPLOSION, TAG_CHEM_ELEMENT_SMOKE, TAG_CHEM_REACTION_DISPERSE, true);
	// 子弹穿烟各端本地飞行零 RPC 触发体素烟雾穿孔
	AddRule(TAG_CHEM_ELEMENT_KINETIC, TAG_CHEM_ELEMENT_SMOKE, TAG_CHEM_REACTION_PIERCE, false);
}

void UChemistrySubsystem::RegisterRule(const FChemistryRule& Rule)
{
	if (!Rule.SourceTag.IsValid() || !Rule.TargetTag.IsValid() || !Rule.ReactionTag.IsValid()) return;
	Rules.Add(Rule);
}

void UChemistrySubsystem::LoadRulesFromDataTable(const UDataTable* RuleTable)
{
	if (!RuleTable) return;

	TArray<FChemistryRule*> Rows;
	RuleTable->GetAllRows<FChemistryRule>(TEXT("UChemistrySubsystem::LoadRulesFromDataTable"), Rows);
	for (const FChemistryRule* Row : Rows)
	{
		if (Row)
		{
			RegisterRule(*Row);
		}
	}
}

void UChemistrySubsystem::EvaluateDirectionalInteraction(UChemistryComponent* Source, UChemistryComponent* Target, const FVector& Origin,
                                                         const FVector& Direction, float Radius, float Intensity)
{
	if (!Source || !Target || !Source->bStimulusActive || !Target->bStimulusActive || !GetWorld()) return;

	const bool bIsAuthority = GetWorld()->GetNetMode() != NM_Client;

	for (const FChemistryRule& Rule : Rules)
	{
		if (Rule.bAuthorityOnly && !bIsAuthority) continue;
		if (!Source->ElementTags.HasTag(Rule.SourceTag)) continue;
		if (!Target->HasAnyTag(Rule.TargetTag)) continue;

		FChemistryReactionContext Context;
		Context.ReactionTag = Rule.ReactionTag;
		Context.StimulusTag = Rule.SourceTag;
		Context.SourceActor = Source->GetOwner();
		Context.SourceComp = Source;
		Context.Origin = Origin;
		Context.Direction = Direction;
		Context.Radius = Radius;
		Context.Intensity = Intensity;

		Target->NotifyReaction(Context);
	}
}

void UChemistrySubsystem::TriggerDirectStimulus(FGameplayTag StimulusTag, AActor* SourceActor, UChemistryComponent* Target, const FVector& Origin,
                                                const FVector& Direction, float Radius, float Intensity)
{
	if (!StimulusTag.IsValid() || !Target || !Target->bStimulusActive || !GetWorld()) return;

	const bool bIsAuthority = GetWorld()->GetNetMode() != NM_Client;

	for (const FChemistryRule& Rule : Rules)
	{
		if (Rule.bAuthorityOnly && !bIsAuthority) continue;
		if (!StimulusTag.MatchesTag(Rule.SourceTag)) continue;
		if (!Target->HasAnyTag(Rule.TargetTag)) continue;

		FChemistryReactionContext Context;
		Context.ReactionTag = Rule.ReactionTag;
		Context.StimulusTag = StimulusTag;
		Context.SourceActor = SourceActor;
		Context.SourceComp = nullptr;
		Context.Origin = Origin;
		Context.Direction = Direction;
		Context.Radius = Radius;
		Context.Intensity = Intensity;

		Target->NotifyReaction(Context);
	}
}

void UChemistrySubsystem::BroadcastRadialStimulus(FGameplayTag StimulusTag, AActor* SourceActor, const FVector& Origin, float Radius, float Intensity)
{
	if (!StimulusTag.IsValid() || Radius <= 0.f || !GetWorld()) return;

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams;
	if (SourceActor)
	{
		QueryParams.AddIgnoredActor(SourceActor);
	}
	FCollisionObjectQueryParams ObjectQueryParams(ECC::Chemistry);
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Radius);

	if (!GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, ObjectQueryParams, Sphere, QueryParams))
	{
		return;
	}

	TSet<UChemistryComponent*> VisitedTargets;
	for (const FOverlapResult& Result : Overlaps)
	{
		AActor* OtherActor = Result.GetActor();
		if (!OtherActor) continue;

		UChemistryComponent* TargetChem = OtherActor->FindComponentByClass<UChemistryComponent>();
		if (!TargetChem || !TargetChem->bStimulusActive || VisitedTargets.Contains(TargetChem)) continue;
		VisitedTargets.Add(TargetChem);

		const FVector Direction = (OtherActor->GetActorLocation() - Origin).GetSafeNormal();
		TriggerDirectStimulus(StimulusTag, SourceActor, TargetChem, Origin, Direction, Radius, Intensity);
	}
}
