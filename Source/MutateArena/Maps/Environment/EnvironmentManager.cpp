#include "EnvironmentManager.h"
#include "EnvironmentAsset.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Net/UnrealNetwork.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/System/GameplayTags.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/AssetSubsystem.h"

AEnvironmentManager::AEnvironmentManager()
{
	bReplicates = true;
	bAlwaysRelevant = true;
}

void AEnvironmentManager::BeginPlay()
{
	Super::BeginPlay();
}

void AEnvironmentManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AEnvironmentManager, ActiveEnvironments);
}

void AEnvironmentManager::Reset()
{
	Super::Reset();

	// 跨回合对局：清空上一局角色的旧 GE Handle 映射，保留环境状态
	if (HasAuthority())
	{
		ActiveEnvEffectsMap.Empty();
	}
}

bool AEnvironmentManager::ActivateEnvironment(FGameplayTag EnvironmentTag)
{
	// 1. 安全检查与权限判断
	if (!HasAuthority() || !EnvironmentTag.IsValid())
	{
		return false;
	}

	// 2. 获取资产并验证
	UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (!AssetSubsystem)
	{
		return false;
	}

	UEnvironmentAsset* NewEnvironment = AssetSubsystem->GetEnvironmentAssetByTag(EnvironmentTag);
	if (!NewEnvironment)
	{
		return false;
	}

	// 3. 查重：如果当前队列中已经存在同 Tag 的环境，直接忽略
	for (const FActiveEnvironment& Env : ActiveEnvironments)
	{
		if (Env.EnvAsset && Env.EnvAsset->EnvironmentTag == EnvironmentTag)
		{
			return false;
		}
	}

	FActiveEnvironment NewInstance(NewEnvironment);

	// 4. 给当前存活玩家应用效果
	if (ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>())
	{
		TArray<ABasePlayerState*> PlayerStates;
		BaseGameState->GetPlayerStates(TOptional<ETeam>(), PlayerStates);

		for (ABasePlayerState* PS : PlayerStates)
		{
			if (PS)
			{
				if (ABaseCharacter* BaseChar = Cast<ABaseCharacter>(PS->GetPawn()))
				{
					if (!BaseChar->bIsDead)
					{
						ApplyEnvironmentInstanceToCharacter(NewInstance, BaseChar);
					}
				}
			}
		}
	}

	// 5. 加入同步队列
	ActiveEnvironments.Add(NewInstance);

	// 6. 手动调用一次视觉更新
	OnRep_ActiveEnvironments();

	return true;
}

// 玩家重生或中途加入(JIP)时调用
void AEnvironmentManager::ApplyAllActiveEnvironmentsToCharacter(ABaseCharacter* TargetCharacter)
{
	if (!HasAuthority() || !TargetCharacter) return;

	for (const FActiveEnvironment& Env : ActiveEnvironments)
	{
		ApplyEnvironmentInstanceToCharacter(Env, TargetCharacter);
	}
}

void AEnvironmentManager::ClearEnvironmentEffectsForASC(UAbilitySystemComponent* ASC)
{
	if (!ASC) return;

	for (auto& EnvMap : ActiveEnvEffectsMap)
	{
		if (TArray<FActiveGameplayEffectHandle>* Handles = EnvMap.Value.Find(ASC))
		{
			for (const FActiveGameplayEffectHandle& Handle : *Handles)
			{
				ASC->RemoveActiveGameplayEffect(Handle);
			}
			EnvMap.Value.Remove(ASC);
		}
	}
}

void AEnvironmentManager::ApplyEnvironmentInstanceToCharacter(const FActiveEnvironment& EnvInstance, ABaseCharacter* TargetCharacter)
{
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetCharacter);
	if (!ASC || !EnvInstance.EnvAsset) return;

	const TArray<TSubclassOf<UGameplayEffect>>* EffectsToApply = nullptr;

	// 使用 Actor 的 FName 标签判定阵营
	if (TargetCharacter->ActorHasTag(ActorTags::HumanCharacter))
	{
		EffectsToApply = &EnvInstance.EnvAsset->HumanEffects;
	}
	else if (TargetCharacter->ActorHasTag(ActorTags::MutantCharacter))
	{
		EffectsToApply = &EnvInstance.EnvAsset->MutantEffects;
	}

	if (EffectsToApply)
	{
		TArray<FActiveGameplayEffectHandle> Handles;
		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddInstigator(this, this);

		for (auto& GEClass : *EffectsToApply)
		{
			if (GEClass)
			{
				FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(GEClass, 1.0f, Context);
				if (SpecHandle.IsValid())
				{
					if (EnvInstance.EnvAsset->EnvironmentTag == TAG_STATE_ENV_ACIDRAIN)
					{
						SpecHandle.Data->AddDynamicAssetTag(TAG_DAMAGE_ACIDRAIN);
					}
					FActiveGameplayEffectHandle ActiveHandle = ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
					if (ActiveHandle.WasSuccessfullyApplied())
					{
						Handles.Add(ActiveHandle);
					}
				}
			}
		}

		if (Handles.Num() > 0)
		{
			// 使用 EnvironmentTag 作为底层映射的主键
			ActiveEnvEffectsMap.FindOrAdd(EnvInstance.EnvAsset->EnvironmentTag).FindOrAdd(ASC).Append(Handles);
		}
	}
}

void AEnvironmentManager::DeactivateEnvironment(FGameplayTag EnvironmentTag)
{
	if (!HasAuthority() || !EnvironmentTag.IsValid()) return;

	for (int32 i = 0; i < ActiveEnvironments.Num(); ++i)
	{
		if (ActiveEnvironments[i].EnvAsset && ActiveEnvironments[i].EnvAsset->EnvironmentTag == EnvironmentTag)
		{
			// 清理并移除该标签环境产生的所有 GE
			RemoveEnvironmentEffects(EnvironmentTag);
			ActiveEnvironments.RemoveAt(i);

			// 触发视觉恢复
			OnRep_ActiveEnvironments();
			break;
		}
	}
}

bool AEnvironmentManager::IsEnvironmentActive(FGameplayTag EnvironmentTag) const
{
	if (!EnvironmentTag.IsValid())
	{
		return false;
	}

	for (const FActiveEnvironment& Env : ActiveEnvironments)
	{
		if (Env.EnvAsset && Env.EnvAsset->EnvironmentTag == EnvironmentTag)
		{
			return true;
		}
	}
	return false;
}

void AEnvironmentManager::RemoveEnvironmentEffects(FGameplayTag EnvironmentTag)
{
	if (auto* ASCMap = ActiveEnvEffectsMap.Find(EnvironmentTag))
	{
		for (auto& Pair : *ASCMap)
		{
			if (UAbilitySystemComponent* ASC = Pair.Key.Get())
			{
				for (const FActiveGameplayEffectHandle& Handle : Pair.Value)
				{
					ASC->RemoveActiveGameplayEffect(Handle);
				}
			}
		}
		ActiveEnvEffectsMap.Remove(EnvironmentTag);
	}
}

void AEnvironmentManager::OnRep_ActiveEnvironments()
{
	// 后续重构新天气系统时在此驱动视觉过渡
	OnActiveEnvironmentsChanged.Broadcast();
}
