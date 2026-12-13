#include "LibraryCombat.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/Abilities/GE_Damage.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/GameplayTags.h"

namespace
{
	FGameplayEffectContextHandle MakeDamageEffectContext(
		UAbilitySystemComponent* TargetASC,
		AController* EventInstigator,
		AActor* DamageCauser,
		UObject* SourceObject)
	{
		FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();

		// 优先使用 PlayerState 作为 Instigator，防止攻击者死亡或更换角色后击杀溯源丢失
		AActor* InstigatorActor = EventInstigator ? static_cast<AActor*>(EventInstigator->GetPlayerState<ABasePlayerState>()) : nullptr;
		if (!InstigatorActor && EventInstigator)
		{
			InstigatorActor = EventInstigator->GetPawn();
		}
		if (!InstigatorActor)
		{
			InstigatorActor = DamageCauser;
		}

		Context.AddInstigator(InstigatorActor, DamageCauser);
		if (SourceObject)
		{
			Context.AddSourceObject(SourceObject);
		}

		return Context;
	}

	void ApplyDamageSpecToASC(
		UAbilitySystemComponent* TargetASC,
		float BaseDamage,
		const FGameplayEffectContextHandle& Context,
		const FGameplayTag& DamageTag)
	{
		FGameplayEffectSpecHandle SpecHandle = TargetASC->MakeOutgoingSpec(UGE_Damage::StaticClass(), 1.f, Context);
		if (SpecHandle.IsValid())
		{
			SpecHandle.Data->SetSetByCallerMagnitude(TAG_DATA_DAMAGE, BaseDamage);
			if (DamageTag.IsValid())
			{
				SpecHandle.Data->AddDynamicAssetTag(DamageTag);
			}
			TargetASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}

	bool IsComponentDamageableFrom(
		UPrimitiveComponent* VictimComp,
		const FVector& Origin,
		const AActor* IgnoredActor,
		const TArray<AActor*>& IgnoreActors,
		ECollisionChannel TraceChannel,
		FHitResult& OutHitResult)
	{
		FCollisionQueryParams LineParams(SCENE_QUERY_STAT(ApplyRadialDamageVisibility), true, IgnoredActor);
		LineParams.AddIgnoredActors(IgnoreActors);

		UWorld* const World = VictimComp->GetWorld();
		const FVector TraceEnd = VictimComp->Bounds.Origin;
		FVector TraceStart = Origin;
		if (Origin == TraceEnd)
		{
			TraceStart.Z += 0.01f;
		}

		if (TraceChannel != ECC_MAX)
		{
			if (World->LineTraceSingleByChannel(OutHitResult, TraceStart, TraceEnd, TraceChannel, LineParams))
			{
				return OutHitResult.Component == VictimComp;
			}
		}

		const FVector FakeHitLoc = VictimComp->GetComponentLocation();
		const FVector FakeHitNorm = (Origin - FakeHitLoc).GetSafeNormal();
		OutHitResult = FHitResult(VictimComp->GetOwner(), VictimComp, FakeHitLoc, FakeHitNorm);
		return true;
	}
}

void ULibraryCombat::ApplyDamage(
	AActor* TargetActor,
	float BaseDamage,
	AController* EventInstigator,
	AActor* DamageCauser,
	FGameplayTag DamageTag,
	UObject* SourceObject)
{
	if (!TargetActor || BaseDamage <= 0.f) return;

	if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor))
	{
		const FGameplayEffectContextHandle Context = MakeDamageEffectContext(TargetASC, EventInstigator, DamageCauser, SourceObject);
		ApplyDamageSpecToASC(TargetASC, BaseDamage, Context, DamageTag);
	}
	else
	{
		UGameplayStatics::ApplyDamage(TargetActor, BaseDamage, EventInstigator, DamageCauser, UDamageType::StaticClass());
	}
}

void ULibraryCombat::ApplyPointDamage(
	AActor* TargetActor,
	float BaseDamage,
	const FVector& HitFromDirection,
	const FHitResult& HitInfo,
	AController* EventInstigator,
	AActor* DamageCauser,
	FGameplayTag DamageTag,
	UObject* SourceObject)
{
	if (!TargetActor || BaseDamage <= 0.f) return;

	if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor))
	{
		FGameplayEffectContextHandle Context = MakeDamageEffectContext(TargetASC, EventInstigator, DamageCauser, SourceObject);

		// 通过原生 HitResult 的 TraceStart -> TraceEnd 编码受击方向，供死亡布娃娃冲量使用
		FHitResult ContextHit = HitInfo;
		if (ContextHit.ImpactPoint.IsNearlyZero())
		{
			ContextHit.ImpactPoint = TargetActor->GetActorLocation();
		}
		const FVector SafeDir = HitFromDirection.GetSafeNormal();
		ContextHit.TraceStart = FVector(ContextHit.ImpactPoint) - SafeDir * 100.f;
		ContextHit.TraceEnd = ContextHit.ImpactPoint;
		Context.AddHitResult(ContextHit, true);

		ApplyDamageSpecToASC(TargetASC, BaseDamage, Context, DamageTag);
	}
	else
	{
		UGameplayStatics::ApplyPointDamage(TargetActor, BaseDamage, HitFromDirection, HitInfo, EventInstigator, DamageCauser, UDamageType::StaticClass());
	}
}

bool ULibraryCombat::ApplyRadialDamageWithFalloff(
	const UObject* WorldContextObject,
	float BaseDamage,
	float MinimumDamage,
	const FVector& Origin,
	float DamageInnerRadius,
	float DamageOuterRadius,
	float DamageFalloff,
	FGameplayTag DamageTag,
	const TArray<AActor*>& IgnoreActors,
	AActor* DamageCauser,
	AController* InstigatedByController,
	UObject* SourceObject,
	ECollisionChannel DamagePreventionChannel)
{
	UWorld* const World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World) return false;

	FCollisionQueryParams SphereParams(SCENE_QUERY_STAT(ApplyRadialDamage), false, DamageCauser);
	SphereParams.AddIgnoredActors(IgnoreActors);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(
		Overlaps,
		Origin,
		FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::InitType::AllDynamicObjects),
		FCollisionShape::MakeSphere(DamageOuterRadius),
		SphereParams
	);

	TMap<AActor*, TArray<FHitResult>> OverlapComponentMap;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* const OverlapActor = Overlap.OverlapObjectHandle.FetchActor();
		if (OverlapActor &&
			OverlapActor->CanBeDamaged() &&
			OverlapActor != DamageCauser &&
			Overlap.Component.IsValid())
		{
			FHitResult Hit;
			if (IsComponentDamageableFrom(Overlap.Component.Get(), Origin, DamageCauser, IgnoreActors, DamagePreventionChannel, Hit))
			{
				OverlapComponentMap.FindOrAdd(OverlapActor).Add(Hit);
			}
		}
	}

	bool bAppliedDamage = false;
	for (const auto& Pair : OverlapComponentMap)
	{
		AActor* const Victim = Pair.Key;
		const TArray<FHitResult>& ComponentHits = Pair.Value;

		if (UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim))
		{
			float MinDist = TNumericLimits<float>::Max();
			for (const FHitResult& Hit : ComponentHits)
			{
				MinDist = FMath::Min(MinDist, FVector::Distance(Origin, Hit.ImpactPoint));
			}

			float FinalDamage = BaseDamage;
			if (MinDist >= DamageOuterRadius)
			{
				FinalDamage = MinimumDamage;
			}
			else if (MinDist > DamageInnerRadius)
			{
				const float Alpha = 1.f - (MinDist - DamageInnerRadius) / FMath::Max(1.f, DamageOuterRadius - DamageInnerRadius);
				FinalDamage = FMath::Lerp(MinimumDamage, BaseDamage, FMath::Pow(Alpha, DamageFalloff));
			}

			ApplyDamage(Victim, FinalDamage, InstigatedByController, DamageCauser, DamageTag, SourceObject);
		}
		else
		{
			FRadialDamageEvent DmgEvent;
			DmgEvent.DamageTypeClass = UDamageType::StaticClass();
			DmgEvent.Origin = Origin;
			DmgEvent.Params = FRadialDamageParams(BaseDamage, MinimumDamage, DamageInnerRadius, DamageOuterRadius, DamageFalloff);
			DmgEvent.ComponentHits = ComponentHits;
			Victim->TakeDamage(BaseDamage, DmgEvent, InstigatedByController, DamageCauser);
		}

		bAppliedDamage = true;
	}

	return bAppliedDamage;
}
