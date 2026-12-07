#include "MutationPlayerState.h"

#include "MetaSoundSource.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/Abilities/MAAbilitySystemComponent.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/PlayerControllers/MutationController.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "Net/UnrealNetwork.h"

AMutationPlayerState::AMutationPlayerState()
{
}

void AMutationPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, Team);
	DOREPLIFETIME(ThisClass, Rage);
	DOREPLIFETIME(ThisClass, bKilledByMelee);
}

void AMutationPlayerState::BeginPlay()
{
	Super::BeginPlay();
}

void AMutationPlayerState::Reset()
{
	Super::Reset();

	Rage = 0.f;
	UnnotifiedDamageCounter = 0.f;
	UnnotifiedRageCounter = 0.f;
	bKilledByMelee = false;
}

void AMutationPlayerState::SetTeam(ETeam TempTeam)
{
	Super::SetTeam(TempTeam);
}

void AMutationPlayerState::OnRep_Team()
{
	Super::OnRep_Team();
}

void AMutationPlayerState::AddDamage(float TempDamage)
{
	Super::AddDamage(TempDamage);
	
	Show1000DamageUI(TempDamage);
}

void AMutationPlayerState::OnRep_Damage(float OldValue)
{
	Super::OnRep_Damage(OldValue);
	
	Show1000DamageUI(Damage - OldValue);
}

void AMutationPlayerState::Show1000DamageUI(float TempDamage)
{
	if (Team != ETeam::Team1) return;
	
	if (MutationController == nullptr) MutationController = Cast<AMutationController>(GetOwner());
	if (MutationController && MutationController->IsLocalController())
	{
		UnnotifiedDamageCounter += TempDamage;
		if (UnnotifiedDamageCounter >= 1000.f)
		{
			UnnotifiedDamageCounter -= 1000.f;

			if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(MutationController->GetLocalPlayer()))
			{
				UISubsystem->OnCause1000Damage.Broadcast();
			}
		}
	}
}

void AMutationPlayerState::AddRage(float TempRage)
{
	Rage = Rage + TempRage;

	if (AttributeSetBase)
	{
		if (Rage >= RageLevel2 && Rage < RageLevel3)
		{
			if (GetCharacterLevel() < 2.f)
			{
				AttributeSetBase->SetCharacterLevel(2.f);

				ApplyLevelUpEffect();
			}
		}
		else if (Rage >= RageLevel3)
		{
			if (GetCharacterLevel() < 3.f)
			{
				AttributeSetBase->SetCharacterLevel(3.f);

				ApplyLevelUpEffect();
			}
		}
	}
    
	ShowRageUI();

	Show1000RageUI(TempRage);
}

void AMutationPlayerState::OnRep_Rage(float OldValue)
{
	ShowRageUI();
	
	Show1000RageUI(Rage - OldValue);
}

void AMutationPlayerState::ShowRageUI()
{
	if (MutationController == nullptr) MutationController = Cast<AMutationController>(GetOwner());
	if (MutationController && MutationController->IsLocalController())
	{
		MutationController->SetHUDRage(Rage);
	}
}

void AMutationPlayerState::Show1000RageUI(float TempRage)
{
	if (Team != ETeam::Team2) return;
	
	if (TempRage == RageLevel3)
	{
		return; // HACK 初始突变时赋予了满级怒气 直接返回
	}
	
	if (MutationController == nullptr) MutationController = Cast<AMutationController>(GetOwner());
	if (MutationController && MutationController->IsLocalController())
	{
		UnnotifiedRageCounter += TempRage;
		if (UnnotifiedRageCounter >= 1000.f)
		{
			UnnotifiedRageCounter = fmodf(UnnotifiedRageCounter, 1000.f);

			if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(MutationController->GetLocalPlayer()))
			{
				UISubsystem->OnCause1000Rage.Broadcast();
			}
		}
	}
}

void AMutationPlayerState::ApplyLevelUpEffect()
{
	if (AMutantCharacter* MutantCharacter = Cast<AMutantCharacter>(GetPawn()))
	{
		FGameplayEffectContextHandle EffectContext = AbilitySystemComponent->MakeEffectContext();
		EffectContext.AddSourceObject(this);
		FGameplayEffectSpecHandle SpecHandle = AbilitySystemComponent->MakeOutgoingSpec(MutantCharacter->GetMutantAsset()->LevelUpEffect, GetCharacterLevel(), EffectContext);
		if (SpecHandle.IsValid())
		{
			AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}
}

void AMutationPlayerState::ClientOnLevelUp_Implementation()
{
	UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr || AssetSubsystem->CommonAsset == nullptr) return;

	if (UAudioComponent* AudioComponent = UGameplayStatics::SpawnSound2D(this, AssetSubsystem->CommonAsset->LevelUpSound))
	{
		// AudioComponent->SetFloatParameter(TEXT("Index"), 1);
	}
}
