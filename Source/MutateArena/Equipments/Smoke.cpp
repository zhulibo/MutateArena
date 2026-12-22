#include "Smoke.h"
#include "Data/EquipmentAsset.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MetaSoundSource.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Sub/SmokeBlocker.h"
#include "Sub/VoxelSmokeVolume.h"

ASmoke::ASmoke()
{
}

void ASmoke::BeginPlay()
{
	Super::BeginPlay();

	FragSmoke = EquipmentAsset->FindFragmentByClass<UFragSmoke>();
	check(FragSmoke);
}

void ASmoke::ThrowOut()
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

void ASmoke::ServerExplode()
{
	// 服务端生成可复制的体素烟雾（仅同步初始种子/时间/时长/颜色/材质，各端确定性扩散）
	UClass* SmokeClass = FragSmoke->VoxelSmokeClass ? FragSmoke->VoxelSmokeClass.Get() : AVoxelSmokeVolume::StaticClass();
	const FTransform SpawnTransform(FRotator::ZeroRotator, GetActorLocation());
	if (AVoxelSmokeVolume* VoxelSmoke = GetWorld()->SpawnActorDeferred<AVoxelSmokeVolume>(SmokeClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		const AGameStateBase* GS = GetWorld()->GetGameState();
		const float ServerTime = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		VoxelSmoke->InitSmokeParams(FragSmoke->Duration, ServerTime, FMath::Rand(), FragSmoke->SmokeColor, FragSmoke->VoxelSmokeMaterial);
		UGameplayStatics::FinishSpawningActor(VoxelSmoke, SpawnTransform);
	}

	MulticastExplodeEffects();

	SetLifeSpan(FragSmoke->Duration);
}

void ASmoke::MulticastExplodeEffects_Implementation()
{
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}

	if (CollisionSphere)
	{
		CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (EquipmentMesh)
	{
		EquipmentMesh->SetVisibility(false);
	}

	if (FragThrowable->ExplodeSound)
	{
		SpawnedSmokeSound = UGameplayStatics::SpawnSoundAtLocation(
			this,
			FragThrowable->ExplodeSound,
			GetActorLocation()
		);
	}
}

void ASmoke::ServerDisperse()
{
	if (!HasAuthority() || bHasDispersed) return;

	bHasDispersed = true;
	MulticastDisperseEffects();
	SetLifeSpan(0.5f);
}

void ASmoke::MulticastDisperseEffects_Implementation()
{
	if (SpawnedSmokeEffect)
	{
		SpawnedSmokeEffect->DestroyComponent();
		SpawnedSmokeEffect = nullptr;
	}

	if (SpawnedSmokeSound)
	{
		SpawnedSmokeSound->Stop();
		SpawnedSmokeSound->DestroyComponent();
		SpawnedSmokeSound = nullptr;
	}

	if (SpawnedSmokeBlocker)
	{
		SpawnedSmokeBlocker->Destroy();
		SpawnedSmokeBlocker = nullptr;
	}
}

void ASmoke::Destroyed()
{
	if (SpawnedSmokeEffect)
	{
		SpawnedSmokeEffect->DestroyComponent();
		SpawnedSmokeEffect = nullptr;
	}

	if (SpawnedSmokeSound)
	{
		SpawnedSmokeSound->Stop();
		SpawnedSmokeSound->DestroyComponent();
		SpawnedSmokeSound = nullptr;
	}
	
	if (SpawnedSmokeBlocker)
	{
		SpawnedSmokeBlocker->Destroy();
		SpawnedSmokeBlocker = nullptr;
	}
	
	Super::Destroyed();
}
