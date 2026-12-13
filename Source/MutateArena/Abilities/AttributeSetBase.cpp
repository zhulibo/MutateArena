#include "AttributeSetBase.h"

#include "GameplayEffectExtension.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/GameModes/BaseMode.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/GameplayTags.h"
#include "Net/UnrealNetwork.h"

UAttributeSetBase::UAttributeSetBase()
{
	InitCharacterLevel(1.f);
	InitDamageReceivedMul(1.f);
	InitRepelReceivedMul(1.f);
}

void UAttributeSetBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, DamageReceivedMul, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, RepelReceivedMul, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, CharacterLevel, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, MaxWalkSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, JumpZVelocity, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAttributeSetBase, BodyResistance, COND_None, REPNOTIFY_Always);
}

void UAttributeSetBase::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);

	ClampAttr(Attribute, NewValue);
}

void UAttributeSetBase::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	ClampAttr(Attribute, NewValue);
}

void UAttributeSetBase::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);

	// if (Attribute == GetHealthAttribute())
	// {
	// 	UE_LOG(LogTemp, Warning, TEXT("Health OldValue %f NewValue %f"), OldValue, NewValue);
	// }

	// if (Attribute == GetMaxHealthAttribute())
	// {
	// 	UE_LOG(LogTemp, Warning, TEXT("MaxHealth OldValue %f NewValue %f"), OldValue, NewValue);
	// }
}

void UAttributeSetBase::ClampAttr(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
}

void UAttributeSetBase::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetDamageAttribute())
	{
		const float RawDamage = GetDamage();
		// 立即清零元属性，防止后续周期性执行累加
		SetDamage(0.f);
		if (RawDamage <= 0.f) return;

		UAbilitySystemComponent* TargetASC = GetOwningAbilitySystemComponent();
		ABaseCharacter* DamagedChar = TargetASC ? Cast<ABaseCharacter>(TargetASC->GetAvatarActor()) : nullptr;
		if (!DamagedChar || !DamagedChar->HasAuthority()) return;

		// 防止同帧多发弹丸或持续伤害重复触发死亡与计分
		if (DamagedChar->bIsDead || TargetASC->HasMatchingGameplayTag(TAG_STATE_DEAD)) return;

		const FGameplayEffectContextHandle& Context = Data.EffectSpec.GetContext();
		AActor* InstigatorActor = Context.GetOriginalInstigator();
		AActor* DamageCauser = Context.GetEffectCauser();
		UObject* SourceObject = Context.GetSourceObject();

		ABasePlayerState* DamagedState = DamagedChar->GetPlayerState<ABasePlayerState>();
		ABasePlayerState* AttackerState = Cast<ABasePlayerState>(InstigatorActor);
		if (!AttackerState && InstigatorActor)
		{
			if (const APawn* InstigatorPawn = Cast<APawn>(InstigatorActor))
			{
				AttackerState = InstigatorPawn->GetPlayerState<ABasePlayerState>();
			}
			else if (const AController* InstigatorCtrl = InstigatorActor->GetInstigatorController())
			{
				AttackerState = InstigatorCtrl->GetPlayerState<ABasePlayerState>();
			}
		}

		FGameplayTagContainer DamageTags;
		Data.EffectSpec.GetAllAssetTags(DamageTags);

		// 统一计算减伤倍率、DNA 抗性与游戏模式倍率
		float ModifiedDamage = RawDamage * GetDamageReceivedMul();
		if (DamageTags.HasTag(TAG_DAMAGE_FALL) && TargetASC->HasMatchingGameplayTag(TAG_STATE_DNA_HighBoneDensity))
		{
			ModifiedDamage *= 0.4f;
		}

		ABaseMode* BaseMode = DamagedChar->GetWorld()->GetAuthGameMode<ABaseMode>();
		if (BaseMode)
		{
			ModifiedDamage = BaseMode->ModifyDamage(DamagedChar, ModifiedDamage, DamageTags);
		}

		ModifiedDamage = FMath::RoundToFloat(ModifiedDamage);
		if (ModifiedDamage <= 0.f) return;

		const float OldHealth = GetHealth();
		const float TakenDamage = FMath::Clamp(ModifiedDamage, 0.f, OldHealth);
		const float NewHealth = OldHealth - TakenDamage;
		SetHealth(NewHealth);

		if (DamagedState)
		{
			DamagedState->ForceNetUpdate();
		}

		const FVector CauserLoc = DamageCauser ? DamageCauser->GetActorLocation() : DamagedChar->GetActorLocation();
		DamagedChar->NotifyHurt(TakenDamage, CauserLoc);

		if (BaseMode)
		{
			BaseMode->OnCharacterDamaged(DamagedChar, DamagedState, AttackerState, RawDamage, TakenDamage, DamageTags, DamageCauser);
		}

		if (NewHealth <= 0.f)
		{
			FVector HitLocation = FVector::ZeroVector;
			FVector HitDirection = FVector::ZeroVector;
			if (const FHitResult* HitResult = Context.GetHitResult())
			{
				HitLocation = HitResult->ImpactPoint;
				HitDirection = (FVector(HitResult->TraceEnd) - FVector(HitResult->TraceStart)).GetSafeNormal();
			}

			// 在 Die() 可能解除控制关系前先缓存 Controller 供模式后续复活/突变使用
			AController* DamagedController = DamagedChar->GetController();
			DamagedChar->Die(HitLocation, HitDirection);

			if (BaseMode)
			{
				BaseMode->OnCharacterKilled(DamagedChar, DamagedController, DamagedState, AttackerState, DamageTags, DamageCauser, SourceObject);
			}
		}
	}
}

void UAttributeSetBase::OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, MaxHealth, OldMaxHealth);
}

void UAttributeSetBase::OnRep_Health(const FGameplayAttributeData& OldHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, Health, OldHealth);
}

void UAttributeSetBase::OnRep_DamageReceivedMul(const FGameplayAttributeData& OldDamageReceivedMul)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, DamageReceivedMul, OldDamageReceivedMul);
}

void UAttributeSetBase::OnRep_RepelReceivedMul(const FGameplayAttributeData& OldRepelReceivedMul)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, RepelReceivedMul, OldRepelReceivedMul);
}

void UAttributeSetBase::OnRep_CharacterLevel(const FGameplayAttributeData& OldCharacterLevel)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, CharacterLevel, OldCharacterLevel);
}

void UAttributeSetBase::OnRep_MaxWalkSpeed(const FGameplayAttributeData& OldMaxWalkSpeed)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, MaxWalkSpeed, OldMaxWalkSpeed);
}

void UAttributeSetBase::OnRep_JumpZVelocity(const FGameplayAttributeData& OldJumpZVelocity)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, JumpZVelocity, OldJumpZVelocity);
}

void UAttributeSetBase::OnRep_BodyResistance(const FGameplayAttributeData& OldBodyResistance)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAttributeSetBase, BodyResistance, OldBodyResistance);
}
