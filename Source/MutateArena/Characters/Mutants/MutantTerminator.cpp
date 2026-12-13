#include "MutantTerminator.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "MutateArena/Characters/Data/CharacterType.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "MutateArena/System/GameplayTags.h"

AMutantTerminator::AMutantTerminator(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void AMutantTerminator::BeginPlay()
{
	Super::BeginPlay();
}

void AMutantTerminator::LightAttackButtonPressed(const FInputActionValue& Value)
{
	Super::LightAttackButtonPressed(Value);
}

void AMutantTerminator::LightAttackButtonReleased(const FInputActionValue& Value)
{
	Super::LightAttackButtonReleased(Value);
}

void AMutantTerminator::HeavyAttackButtonPressed(const FInputActionValue& Value)
{
	Super::HeavyAttackButtonPressed(Value);
}

void AMutantTerminator::HeavyAttackButtonReleased(const FInputActionValue& Value)
{
	Super::HeavyAttackButtonReleased(Value);
}

void AMutantTerminator::ServerApplyDamage_Implementation(AActor* OtherActor, float Damage)
{
	Super::ServerApplyDamage_Implementation(OtherActor, Damage);

	// 仅对存活目标施加流血（避免刚被感染突变的队友吃到流血）
	ABaseCharacter* TargetChar = Cast<ABaseCharacter>(OtherActor);
	if (IsValid(TargetChar) && !TargetChar->bIsDead && BleedEffectClass)
	{
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetChar);
		UAbilitySystemComponent* InstigatorASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(this);

		if (TargetASC && InstigatorASC)
		{
			FGameplayEffectContextHandle ContextHandle = InstigatorASC->MakeEffectContext();
			ContextHandle.AddInstigator(GetPlayerState(), this);

			FGameplayEffectSpecHandle SpecHandle = InstigatorASC->MakeOutgoingSpec(BleedEffectClass, 1.0f, ContextHandle);

			if (SpecHandle.IsValid())
			{
				SpecHandle.Data->AddDynamicAssetTag(TAG_DAMAGE_BLEED);
				TargetASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			}
		}
	}
}
