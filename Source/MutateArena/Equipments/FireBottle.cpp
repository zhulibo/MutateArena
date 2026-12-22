#include "FireBottle.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "Camera/CameraComponent.h"
#include "Data/EquipmentAsset.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MetaSoundSource.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/Equipments/Sub/VoxelSmokeVolume.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistryComponent.h"
#include "MutateArena/Utils/LibraryCombat.h"

AFireBottle::AFireBottle()
{
	CollisionSphere->SetNotifyRigidBodyCollision(true);

	FireSphere = CreateDefaultSubobject<USphereComponent>(TEXT("FireSphere")); // 修改了这里的名字以防跟SmokeSphere混淆
	FireSphere->SetupAttachment(RootComponent);
	FireSphere->SetCollisionObjectType(ECC::Chemistry);
	FireSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	FireSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	FireSphere->SetCollisionResponseToChannel(ECC::Chemistry, ECR_Overlap);
	FireSphere->SetGenerateOverlapEvents(true);

	ChemistryComp = CreateDefaultSubobject<UChemistryComponent>(TEXT("ChemistryComp"));
	ChemistryComp->ElementTags.AddTag(TAG_CHEM_ELEMENT_FIRE);
	ChemistryComp->bStimulusActive = false;
}

void AFireBottle::ThrowOut()
{
	Super::ThrowOut();

	if (ChemistryComp)
	{
		ChemistryComp->SetStimulusActive(true);
	}
}

void AFireBottle::BeginPlay()
{
	Super::BeginPlay();

	FragFireBottle = EquipmentAsset->FindFragmentByClass<UFragFireBottle>();
	check(FragFireBottle);

	if (FireSphere)
	{
		FireSphere->SetSphereRadius(FragFireBottle->FireRadius);
	}

	if (ChemistryComp)
	{
		ChemistryComp->BindVolume(CollisionSphere);
		ChemistryComp->BindVolume(FireSphere);
		ChemistryComp->OnReaction.AddDynamic(this, &ThisClass::OnChemistryReaction);
	}

	// 只有服务器需要关心碰撞逻辑来触发爆炸
	if (HasAuthority())
	{
		CollisionSphere->OnComponentHit.AddDynamic(this, &ThisClass::OnHit);
	}
}

void AFireBottle::OnChemistryReaction(const FChemistryReactionContext& Context)
{
	if (Context.ReactionTag.MatchesTag(TAG_CHEM_REACTION_EXTINGUISH))
	{
		// 体素烟雾精筛：确保火点真正被烟雾体素覆盖，防止隔墙灭火
		if (const AVoxelSmokeVolume* VoxelSmoke = Cast<AVoxelSmokeVolume>(Context.SourceActor.Get()))
		{
			if (!VoxelSmoke->IsWorldPointInSmoke(GetActorLocation()))
			{
				return;
			}
		}

		ServerExtinguish();
	}
}

void AFireBottle::ServerExtinguish()
{
	if (!HasAuthority() || bIsExtinguished) return;

	bIsExtinguished = true;
	bHasExploded = true;
	GetWorldTimerManager().ClearTimer(DetectTimerHandle);
	if (FireSphere)
	{
		FireSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	MulticastExtinguishEffects();
	SetLifeSpan(0.5f);
}

void AFireBottle::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (HasAuthority() && !bHasExploded)
	{
		bHasExploded = true;
		if (bIsExtinguished) return;

		FireSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		if (ChemistryComp)
		{
			ChemistryComp->EvaluateCurrentOverlaps();
		}
		if (bIsExtinguished)
		{
			return;
		}

		MulticastExplodeEffects();

		// 开启服务器伤害循环定时器
		GetWorldTimerManager().SetTimer(DetectTimerHandle, this, &ThisClass::ServerDetectActors, 1.f, true);

		SetLifeSpan(FragFireBottle->Duration);
	}
}

void AFireBottle::MulticastExplodeEffects_Implementation()
{
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}

	if (FragThrowable->ExplodeSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FragThrowable->ExplodeSound, GetActorLocation());
	}

	if (FragThrowable->ExplodeEffect)
	{
		SpawnedFireEffect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			FragThrowable->ExplodeEffect,
			GetActorLocation(),
			FRotator::ZeroRotator
		);
		if (SpawnedFireEffect)
		{
			SpawnedFireEffect->SetVariableFloat(TEXT("FireRadius"), FragFireBottle->FireRadius);
			SpawnedFireEffect->SetVariableFloat(TEXT("Time"), FragFireBottle->Duration);
		}
	}

	if (FragFireBottle->BurnSound)
	{
		SpawnedFireSound = UGameplayStatics::SpawnSoundAttached(
			FragFireBottle->BurnSound,
			GetRootComponent(),
			NAME_None,
			GetActorLocation(),
			EAttachLocation::KeepWorldPosition
		);
	}
}

void AFireBottle::ServerDetectActors()
{
	if (!HasAuthority() || bIsExtinguished) return;

	TArray<AActor*> OverlappingActors;
	FireSphere->GetOverlappingActors(OverlappingActors, AActor::StaticClass());

	// 酸雨灭火
	if (ABaseGameState* GameState = GetWorld()->GetGameState<ABaseGameState>())
	{
		if (GameState->EnvironmentManager && GameState->EnvironmentManager->IsEnvironmentActive(TAG_STATE_ENV_ACIDRAIN))
		{
			FVector StartLoc = GetActorLocation();
			FVector EndLoc = StartLoc + FVector(0.0f, 0.0f, 10000.0f);

			FHitResult HitResult;
			FCollisionQueryParams QueryParams;
			QueryParams.AddIgnoredActor(this);

			// 使用世界静态通道判断上方是否有遮挡物 (屋顶等)
			bool bIsIndoors = GetWorld()->LineTraceSingleByObjectType(
				HitResult,
				StartLoc,
				EndLoc,
				FCollisionObjectQueryParams(ECC_WorldStatic), 
				QueryParams
			);

			if (!bIsIndoors)
			{
				GetWorldTimerManager().ClearTimer(DetectTimerHandle);
				MulticastExtinguishEffects();
				SetLifeSpan(0.5f);
				return;
			}
		}
	}
	
	// 赋予火焰伤害
	for (AActor* OverlapActor : OverlappingActors)
	{
		if (OverlapActor == nullptr) continue;

		if (OverlapActor->ActorHasTag(ActorTags::MutantCharacter))
		{
			if (ABaseCharacter* BaseCharacter = Cast<ABaseCharacter>(OverlapActor))
			{
				ULibraryCombat::ApplyDamage(
					BaseCharacter,
					BaseCharacter->GetMaxHealth() * 0.05f,
					InstigatorController.Get(),
					this,
					TAG_DAMAGE_EQUIPMENT_THROWABLE,
					this
				);
			}
		}
		else if (OverlapActor->ActorHasTag(ActorTags::HumanCharacter))
		{
			if (ABaseCharacter* BaseCharacter = Cast<ABaseCharacter>(OverlapActor))
			{
				ULibraryCombat::ApplyDamage(
					BaseCharacter,
					BaseCharacter->GetMaxHealth() * 0.02f,
					InstigatorController.Get(),
					this,
					TAG_DAMAGE_EQUIPMENT_THROWABLE,
					this
				);
			}
		}
	}
}

void AFireBottle::MulticastExtinguishEffects_Implementation()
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

	if (FragFireBottle->ExtinguishSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FragFireBottle->ExtinguishSound, GetActorLocation());
	}
}

void AFireBottle::Destroyed()
{
	// 清理定时器
	GetWorldTimerManager().ClearTimer(DetectTimerHandle);

	if (SpawnedFireEffect)
	{
		SpawnedFireEffect->DestroyComponent();
		SpawnedFireEffect = nullptr;
	}
	
	// 平滑淡出燃烧音效
	if (SpawnedFireSound)
	{
		SpawnedFireSound->FadeOut(1.f, 0.f);
	}

	Super::Destroyed();
}
