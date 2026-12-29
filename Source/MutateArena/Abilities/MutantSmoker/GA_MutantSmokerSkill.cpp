#include "GA_MutantSmokerSkill.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/Characters/Mutants/MutantSmoker.h"
#include "MutateArena/Equipments/Sub/VoxelSmokeVolume.h"

UGA_MutantSmokerSkill::UGA_MutantSmokerSkill()
{
}

void UGA_MutantSmokerSkill::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	AMutantSmoker* MutantSmoker = Cast<AMutantSmoker>(GetAvatarActorFromActorInfo());
	if (!ASC || !MutantSmoker || !SkillEffectClass)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	
	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingGameplayEffectSpec(SkillEffectClass, MutantSmoker->GetCharacterLevel());
	if (SpecHandle.IsValid())
	{
		ActiveEffectHandle = ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, SpecHandle);
	}

	// 仅在服务端生成可复制的体素烟雾（Smoker 死亡后烟雾继续留场至持续时间结束）
	if (HasAuthority(&ActivationInfo) && GetWorld())
	{
		float SmokeDuration = 10.f;
		if (const FActiveGameplayEffect* ActiveGE = ASC->GetActiveGameplayEffect(ActiveEffectHandle))
		{
			const float GEDuration = ActiveGE->GetDuration();
			if (GEDuration > 0.f)
			{
				SmokeDuration = GEDuration;
			}
		}

		UClass* SmokeClass = VoxelSmokeClass ? VoxelSmokeClass.Get() : AVoxelSmokeVolume::StaticClass();
		const FTransform SpawnTransform(FRotator::ZeroRotator, MutantSmoker->GetActorLocation());
		if (AVoxelSmokeVolume* VoxelSmoke = GetWorld()->SpawnActorDeferred<AVoxelSmokeVolume>(
			SmokeClass,
			SpawnTransform,
			nullptr,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			const AGameStateBase* GS = GetWorld()->GetGameState();
			const float ServerTime = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
			VoxelSmoke->InitSmokeParams(SmokeDuration, ServerTime, FMath::Rand());
			UGameplayStatics::FinishSpawningActor(VoxelSmoke, SpawnTransform);
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
}

void UGA_MutantSmokerSkill::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
