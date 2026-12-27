#include "Stun.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "Data/EquipmentAsset.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "MetaSoundSource.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraShakeBase.h"
#include "Components/SphereComponent.h"
#include "MutateArena/Maps/WaterPool.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistryComponent.h"

AStun::AStun()
{
	ChemistryComp = CreateDefaultSubobject<UChemistryComponent>(TEXT("ChemistryComp"));
	ChemistryComp->MaterialTags.AddTag(TAG_CHEM_MATERIAL_ELECTRONICS);
}

void AStun::BeginPlay()
{
	Super::BeginPlay();

	FragStun = EquipmentAsset->FindFragmentByClass<UFragStun>();
	check(FragStun);

	if (ChemistryComp)
	{
		ChemistryComp->BindVolume(CollisionSphere);
	}
}

void AStun::ThrowOut()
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

void AStun::OnEnterWaterPool(AWaterPool* WaterPool)
{
	if (WaterPool && WaterPool->HasElementTag(TAG_CHEM_ELEMENT_WATER) && ProjectileMovement && ProjectileMovement->IsActive())
	{
		ProjectileMovement->Velocity *= 0.4f;
	}
}

void AStun::ServerExplode()
{
	if (ChemistryComp && ChemistryComp->IsOverlappingElement(TAG_CHEM_ELEMENT_WATER))
	{
		MulticastWaterDudEffects();
		SetLifeSpan(2.0f);
		return;
	}

	APawn* InstigatorPawn = InstigatorController.IsValid() ? InstigatorController->GetPawn().Get() : Cast<APawn>(GetOwner());
	ABasePlayerState* InstigatorPS = InstigatorController.IsValid() ? InstigatorController->GetPlayerState<ABasePlayerState>() : nullptr;
	
	if (OwnerTeam == ETeam::NoTeam) SetOwnerTeam();

	// 寻找影响范围内的目标
	TArray<AActor*> OverlappingActors;
	TArray<AActor*> ActorsToIgnore;
	ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState)
	{
		TArray<ABasePlayerState*> PlayerStates;
		BaseGameState->GetPlayerStates(OwnerTeam, PlayerStates);
		for (int32 i = 0; i < PlayerStates.Num(); ++i)
		{
			if (PlayerStates[i])
			{
				AActor* TeamActor = PlayerStates[i]->GetPawn();
				if (TeamActor && TeamActor != InstigatorPawn)
				{
					ActorsToIgnore.AddUnique(TeamActor);
				}
			}
		}
	}
	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
	UKismetSystemLibrary::SphereOverlapActors(
		this,
		GetActorLocation(),
		FragStun->Radius,
		ObjectTypes,
		ABaseCharacter::StaticClass(),
		ActorsToIgnore,
		OverlappingActors
	);

	// 对OverlappingActors进行墙体阻挡检测
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this); // 忽略震撼弹自身
	if (BaseGameState)
	{
		TArray<ABasePlayerState*> PlayerStates;
		BaseGameState->GetPlayerStates(OwnerTeam, PlayerStates);
		for (APlayerState* PS : PlayerStates)
		{
			if (PS && PS->GetPawn())
			{
				QueryParams.AddIgnoredActor(PS->GetPawn());
			}
		}
		QueryParams.AddIgnoredActors(BaseGameState->AllEquipments);
	}

	for (AActor* Actor : OverlappingActors)
	{
		if (ABaseCharacter* TargetChar = Cast<ABaseCharacter>(Actor))
		{
			FVector TargetTraceLocation = TargetChar->GetActorLocation();
			if (TargetChar->Camera)
			{
				TargetTraceLocation = TargetChar->Camera->GetComponentLocation();
			}
			
			FHitResult HitResult;
			bool bHitWall = GetWorld()->LineTraceSingleByChannel(
				HitResult,
				GetActorLocation(),
				TargetTraceLocation,
				ECollisionChannel::ECC_Visibility,
				QueryParams
			);

			if (bHitWall) continue;

			// 视线无阻挡，应用震撼弹 GE
			if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetChar))
			{
				if (FragStun->StunEffectClass)
				{
					FGameplayEffectContextHandle ContextHandle = TargetASC->MakeEffectContext();
					AActor* InstigatorActor = InstigatorPS ? static_cast<AActor*>(InstigatorPS) : static_cast<AActor*>(InstigatorPawn);
					ContextHandle.AddInstigator(InstigatorActor, this);
					TargetASC->ApplyGameplayEffectToSelf(FragStun->StunEffectClass->GetDefaultObject<UGameplayEffect>(), 1.0f, ContextHandle);
				}
			}
		}
	}

	// 广播特效和震动
	MulticastExplodeEffects();

	SetLifeSpan(2.0f);
}

void AStun::MulticastExplodeEffects_Implementation()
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

	// 播放世界范围的屏幕晃动，引擎会根据距离自动衰减
	if (FragStun->CameraShakeClass)
	{
		UGameplayStatics::PlayWorldCameraShake(
			GetWorld(),
			FragStun->CameraShakeClass,
			GetActorLocation(),
			0.f,
			FragStun->Radius,
			1.f
		);
	}
}

void AStun::MulticastWaterDudEffects_Implementation()
{
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}

	if (AWaterPool* WaterPool = FindOverlappingWaterPool())
	{
		WaterPool->SpawnWaterSplash(GetActorLocation(), 3.f);
		if (UMetaSoundSource* SplashSound = WaterPool->GetProjectileSplashSound())
		{
			UGameplayStatics::PlaySoundAtLocation(this, SplashSound, FVector(GetActorLocation().X, GetActorLocation().Y, WaterPool->GetWaterZ()));
		}
	}
}
