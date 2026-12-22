#include "Grenade.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "Camera/CameraComponent.h"
#include "Data/EquipmentAsset.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MetaSoundSource.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistrySubsystem.h"
#include "MutateArena/Utils/LibraryCombat.h"

AGrenade::AGrenade()
{
}

void AGrenade::BeginPlay()
{
	Super::BeginPlay();

	FragGrenade = EquipmentAsset->FindFragmentByClass<UFragGrenade>();
	check(FragGrenade);
}

void AGrenade::ThrowOut()
{
	Super::ThrowOut();

	if (HasAuthority())
	{
		if (FragThrowable->FuseTime > 0.f)
		{
			FTimerHandle TimerHandle;
			GetWorldTimerManager().SetTimer(TimerHandle, this, &ThisClass::ServerExplode, FragThrowable->FuseTime);
		}
		else
		{
			ServerExplode();
		}
	}
}

void AGrenade::ServerExplode()
{
	TArray<AActor*> IgnoreActors;
	if (OwnerTeam == ETeam::NoTeam) SetOwnerTeam();
	if (ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>())
	{
		TArray<ABasePlayerState*> PlayerStates;
		BaseGameState->GetPlayerStates(OwnerTeam, PlayerStates);
		for (int32 i = 0; i < PlayerStates.Num(); ++i)
		{
			if (PlayerStates[i])
			{
				IgnoreActors.AddUnique(PlayerStates[i]->GetPawn());
			}
		}
	}

	ULibraryCombat::ApplyRadialDamageWithFalloff(
		this,
		FragGrenade->Damage,
		100.f,
		GetActorLocation(),
		FragGrenade->DamageInnerRadius,
		FragGrenade->DamageOuterRadius,
		1.f,
		TAG_DAMAGE_EQUIPMENT_THROWABLE,
		IgnoreActors,
		this,
		InstigatorController.Get(),
		this
	);

	// 广播爆炸化学刺激（如驱散烟雾）
	if (UChemistrySubsystem* ChemSys = GetWorld()->GetSubsystem<UChemistrySubsystem>())
	{
		ChemSys->BroadcastRadialStimulus(TAG_CHEM_ELEMENT_EXPLOSION, this, GetActorLocation(), FragGrenade->DamageOuterRadius, FragGrenade->Damage);
	}

	MulticastExplodeEffects();

	SetLifeSpan(2.0f);
}

void AGrenade::MulticastExplodeEffects_Implementation()
{
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}

	if (FragThrowable->ExplodeEffect)
	{
		ExplodeEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			FragThrowable->ExplodeEffect,
			GetActorLocation(),
			GetActorRotation()
		);
	}

	if (FragThrowable->ExplodeSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FragThrowable->ExplodeSound, GetActorLocation());
	}
}
