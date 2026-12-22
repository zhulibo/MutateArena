#include "Throwable.h"

#include "MetaSoundSource.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/EquipmentAsset.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Maps/WaterPool.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/GameplayTags.h"

AThrowable::AThrowable()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere->SetSphereRadius(10.f); // 离地面的距离
	CollisionSphere->SetCollisionResponseToChannel(ECC::Chemistry, ECollisionResponse::ECR_Overlap);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->SetUpdatedComponent(CollisionSphere);
	ProjectileMovement->SetIsReplicated(true);
	ProjectileMovement->bShouldBounce = true;
	ProjectileMovement->SetAutoActivate(false);
}

void AThrowable::BeginPlay()
{
	Super::BeginPlay();

	FragThrowable = EquipmentAsset->FindFragmentByClass<UFragThrowable>();
	check(FragThrowable); // 强制判空，后续不再校验是否为空
	
	if (ProjectileMovement)
	{
		ProjectileMovement->Bounciness = FragThrowable->Bounciness;
		ProjectileMovement->Friction = FragThrowable->Friction;
		ProjectileMovement->OnProjectileBounce.AddDynamic(this, &AThrowable::OnProjectileBounce);
	}
}

void AThrowable::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 投掷飞行中将因网络修正产生的 3P 网格体视觉偏移平滑插值归零，消除客户端回拉抽搐
	if (EquipmentState == EEquipmentState::Thrown && EquipmentMesh)
	{
		const FVector RelLoc = EquipmentMesh->GetRelativeLocation();
		const FRotator RelRot = EquipmentMesh->GetRelativeRotation();

		if (!RelLoc.IsNearlyZero(0.1f) || !RelRot.IsNearlyZero(0.1f))
		{
			EquipmentMesh->SetRelativeLocationAndRotation(
				FMath::VInterpTo(RelLoc, FVector::ZeroVector, DeltaTime, 10.f),
				FMath::RInterpTo(RelRot, FRotator::ZeroRotator, DeltaTime, 10.f)
			);
		}
		else if (!RelLoc.IsZero() || !RelRot.IsZero())
		{
			EquipmentMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}
}

void AThrowable::PostNetReceiveLocationAndRotation()
{
	const bool bShouldSmooth = (EquipmentState == EEquipmentState::Thrown && bHasThrownOut && EquipmentMesh != nullptr);
	const FTransform PreMeshWorldTransform = bShouldSmooth ? EquipmentMesh->GetComponentTransform() : FTransform::Identity;

	Super::PostNetReceiveLocationAndRotation();

	// 物理根组件对齐服务端最新位置后，暂留视觉网格体的原世界变换，交由 Tick 平滑追赶
	if (bShouldSmooth)
	{
		if (FVector::DistSquared(PreMeshWorldTransform.GetLocation(), GetActorLocation()) < FMath::Square(300.f))
		{
			EquipmentMesh->SetWorldLocationAndRotation(
				PreMeshWorldTransform.GetLocation(),
				PreMeshWorldTransform.GetRotation()
			);
		}
	}
}

void AThrowable::ThrowOut()
{
	if (bHasThrownOut)
	{
		return;
	}
	bHasThrownOut = true;

	// 取本机当前可见的网格体作为出手点
	const FTransform StartTransform = GetVisibleEquipmentMesh()->GetComponentTransform();

	EquipmentState = EEquipmentState::Thrown;

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);

	// 将 1P 和 3P 网格体从手上挂回根组件，随投掷物一起飞行
	EquipmentMesh->AttachToComponent(RootComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	EquipmentMesh1P->AttachToComponent(RootComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	SetActorLocationAndRotation(StartTransform.GetLocation(), StartTransform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);

	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

	// 飞行中所有端都显示 3P 网格体
	UpdateViewMode();

	if (AHumanCharacter* HumanCharacter = Cast<AHumanCharacter>(GetOwner()))
	{
		if (HasAuthority())
		{
			InstigatorController = HumanCharacter->GetController();
			if (OwnerTeam == ETeam::NoTeam) SetOwnerTeam();
		}

		if (HumanCharacter->HasAuthority() || HumanCharacter->IsLocallyControlled())
		{
			float ThrowSpeed = FragThrowable->ThrowSpeed;
			if (const UCharacterMovementComponent* MoveComp = HumanCharacter->GetCharacterMovement())
			{
				if (MoveComp->IsFalling() && !HumanCharacter->bIsCrouched)
				{
					// 跳跃/滞空且未按蹲：跳投 1.4 倍力度
					ThrowSpeed *= 1.4f;
				}
				else if (MoveComp->IsMovingOnGround() && HumanCharacter->bIsCrouched)
				{
					// 地面蹲伏：蹲投 0.6 倍力度
					ThrowSpeed *= 0.6f;
				}
			}

			FRotator ThrowRot = HumanCharacter->GetViewRotation();
			ThrowRot.Pitch = FMath::Clamp(FRotator::NormalizeAxis(ThrowRot.Pitch) + 10.f, -89.f, 89.f); // 抬高了点
			ProjectileMovement->Velocity = ThrowRot.Vector() * ThrowSpeed;
			ProjectileMovement->Activate();
		}
	}

	SetReplicateMovement(true);
}

void AThrowable::OnRep_EquipmentState(EEquipmentState OldState)
{
	Super::OnRep_EquipmentState(OldState);
	
	if (EquipmentState == EEquipmentState::Thrown && !bHasThrownOut)
	{
		// 主控端（含本地预测的客机与房主）已由 GA 直接触发 ThrowOut()，仅旁观代理端在此补触发
		const AHumanCharacter* HumanChar = Cast<AHumanCharacter>(GetOwner());
		if (!HumanChar || !HumanChar->IsLocallyControlled())
		{
			ThrowOut();
		}
	}
}

AWaterPool* AThrowable::FindOverlappingWaterPool() const
{
	if (!GetWorld() || !CollisionSphere) return nullptr;

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	FCollisionObjectQueryParams ObjectQueryParams(ECC::Chemistry);

	const FCollisionShape Sphere = FCollisionShape::MakeSphere(CollisionSphere->GetScaledSphereRadius());
	if (GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity, ObjectQueryParams, Sphere, QueryParams))
	{
		for (const FOverlapResult& Result : Overlaps)
		{
			if (AWaterPool* WaterPool = Cast<AWaterPool>(Result.GetActor()))
			{
				if (WaterPool->HasElementTag(TAG_CHEM_ELEMENT_WATER))
				{
					return WaterPool;
				}
			}
		}
	}
	return nullptr;
}

void AThrowable::OnProjectileBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity)
{
	if (!FragThrowable->HitSound || bHasBounced) return;

	bHasBounced = true;

	UGameplayStatics::SpawnSoundAttached(
		FragThrowable->HitSound, 
		GetRootComponent(), 
		NAME_None, 
		FVector::ZeroVector, 
		EAttachLocation::KeepRelativeOffset, 
		true
	);
}
