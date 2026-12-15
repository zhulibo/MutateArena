#include "MutantMeleeComponent.h"

#include "MetaSoundSource.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

UMutantMeleeComponent::UMutantMeleeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UMutantMeleeComponent::OnRegister()
{
	Super::OnRegister();

	MutantChar = Cast<AMutantCharacter>(GetOwner());
	SetMutantTraceObjectTypes();
}

void UMutantMeleeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const UMutantAsset* MutantAsset = MutantChar->GetMutantAsset();
	if (bIsRightHandAttacking)
	{
		PerformHandTrace(MutantAsset->TraceSockets_R, RightHandPreviousSocketLocations, true);
	}
	if (bIsLeftHandAttacking)
	{
		PerformHandTrace(MutantAsset->TraceSockets_L, LeftHandPreviousSocketLocations, false);
	}
}

void UMutantMeleeComponent::RightHandAttackBegin()
{
	bIsRightHandAttacking = true;
	RightHandHitEnemies.Empty();
	RightHandPreviousSocketLocations.Empty();
	bRightHandHasHitWall = false;

	if (USkeletalMeshComponent* TraceMesh = MutantChar->GetVisibleMesh())
	{
		for (const FName& SocketName : MutantChar->GetMutantAsset()->TraceSockets_R)
		{
			RightHandPreviousSocketLocations.Add(SocketName, TraceMesh->GetSocketLocation(SocketName));
		}
	}

	SetComponentTickEnabled(true);
}

void UMutantMeleeComponent::RightHandAttackEnd()
{
	bIsRightHandAttacking = false;
	if (!bIsLeftHandAttacking)
	{
		SetComponentTickEnabled(false);
	}
}

void UMutantMeleeComponent::LeftHandAttackBegin()
{
	bIsLeftHandAttacking = true;
	LeftHandHitEnemies.Empty();
	LeftHandPreviousSocketLocations.Empty();
	bLeftHandHasHitWall = false;

	if (USkeletalMeshComponent* TraceMesh = MutantChar->GetVisibleMesh())
	{
		for (const FName& SocketName : MutantChar->GetMutantAsset()->TraceSockets_L)
		{
			LeftHandPreviousSocketLocations.Add(SocketName, TraceMesh->GetSocketLocation(SocketName));
		}
	}

	SetComponentTickEnabled(true);
}

void UMutantMeleeComponent::LeftHandAttackEnd()
{
	bIsLeftHandAttacking = false;
	if (!bIsRightHandAttacking)
	{
		SetComponentTickEnabled(false);
	}
}

void UMutantMeleeComponent::ClearHitEnemies()
{
	RightHandHitEnemies.Empty();
	LeftHandHitEnemies.Empty();
	bRightHandHasHitWall = false;
	bLeftHandHasHitWall = false;
}

void UMutantMeleeComponent::SetMutantTraceObjectTypes()
{
	MutantObjectQueryParams = FCollisionObjectQueryParams();

	MutantObjectQueryParams.AddObjectTypesToQuery(ECC::MeshTeam1);
	MutantObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	MutantObjectQueryParams.AddObjectTypesToQuery(ECC_WorldDynamic);
}

void UMutantMeleeComponent::PerformHandTrace(const TArray<FName>& TraceSockets, TMap<FName, FVector>& PreviousSocketLocations, bool bIsRightHand)
{
	USkeletalMeshComponent* TraceMesh = MutantChar->GetVisibleMesh();
	if (!TraceMesh) return;

	const UMutantAsset* MutantAsset = MutantChar->GetMutantAsset();
	for (const FName& SocketName : TraceSockets)
	{
		FVector CurrentLocation = TraceMesh->GetSocketLocation(SocketName);

		if (PreviousSocketLocations.Contains(SocketName))
		{
			FVector PreviousLocation = PreviousSocketLocations[SocketName];
			FVector TraceDirection = (CurrentLocation - PreviousLocation).GetSafeNormal();

			FHitResult HitResult;
			FCollisionQueryParams QueryParams;
			QueryParams.AddIgnoredActor(MutantChar);
			QueryParams.bTraceComplex = true;
			QueryParams.bReturnPhysicalMaterial = true;

			float TraceRadius = bIsRightHand ? MutantAsset->TraceRadius_R : MutantAsset->TraceRadius_L;
			FCollisionShape SphereShape = FCollisionShape::MakeSphere(TraceRadius);

			bool bHit = GetWorld()->SweepSingleByObjectType(
				HitResult,
				PreviousLocation,
				CurrentLocation,
				FQuat::Identity,
				MutantObjectQueryParams,
				SphereShape,
				QueryParams
			);

			if (bHit)
			{
				ProcessMutantHit(HitResult, TraceDirection, bIsRightHand);
			}
		}

		PreviousSocketLocations.Add(SocketName, CurrentLocation);
	}
}

void UMutantMeleeComponent::ProcessMutantHit(const FHitResult& HitResult, const FVector& TraceDirection, bool bIsRightHand)
{
	AActor* OtherActor = HitResult.GetActor();
	UPrimitiveComponent* OtherComp = HitResult.GetComponent();

	// 防止重复检测
	TArray<AActor*>& TargetHitEnemies = bIsRightHand ? RightHandHitEnemies : LeftHandHitEnemies;
	if (TargetHitEnemies.Contains(OtherActor)) return;

	TargetHitEnemies.Add(OtherActor);

	const UMutantAsset* MutantAsset = MutantChar->GetMutantAsset();
	float Damage = MutantChar->bIsLightAttack ? MutantAsset->LightAttackDamage : MutantAsset->HeavyAttackDamage;

	if (OtherActor->ActorHasTag(ActorTags::HumanCharacter))
	{
		DropBlood(OtherActor, Damage, HitResult);
	}
	else if (OtherComp && (OtherComp->GetCollisionObjectType() == ECC_WorldStatic || OtherComp->GetCollisionObjectType() == ECC_WorldDynamic))
	{
		// 区分左右手，确保单次挥击只触发一次击墙效果
		if (bIsRightHand && !bRightHandHasHitWall)
		{
			bRightHandHasHitWall = true;
			SpawnHitWallEffects(HitResult, TraceDirection);
		}
		else if (!bIsRightHand && !bLeftHandHasHitWall)
		{
			bLeftHandHasHitWall = true;
			SpawnHitWallEffects(HitResult, TraceDirection);
		}
	}

	if (MutantChar->IsLocallyControlled())
	{
		MutantChar->ServerApplyDamage(OtherActor, Damage);
	}
}

void UMutantMeleeComponent::SpawnHitWallEffects(const FHitResult& HitResult, const FVector& TraceDirection)
{
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		// 生成墙壁刀痕贴花
		if (AssetSubsystem->CharacterCommonAsset->WallMarkDecal)
		{
			FVector ProjectionDirection = -HitResult.ImpactNormal;
			FVector SurfaceTangent = FVector::VectorPlaneProject(TraceDirection, HitResult.ImpactNormal).GetSafeNormal();

			FRotator DecalRotation = FRotationMatrix::MakeFromXY(ProjectionDirection, SurfaceTangent).Rotator();

			UGameplayStatics::SpawnDecalAttached(
				AssetSubsystem->CharacterCommonAsset->WallMarkDecal,
				FVector(10.f, 20.f, 20.f),
				HitResult.GetComponent(),
				NAME_None,
				HitResult.ImpactPoint,
				DecalRotation,
				EAttachLocation::KeepWorldPosition,
				10.f
			);
		}

		// 根据物理材质播放对应的击打音效
		UMetaSoundSource* HitSound = nullptr;
		switch (UGameplayStatics::GetSurfaceType(HitResult))
		{
		case EPhysicalSurface::SurfaceType1:
			HitSound = AssetSubsystem->CharacterCommonAsset->HitWall_Concrete;
			break;
		case EPhysicalSurface::SurfaceType2:
			HitSound = AssetSubsystem->CharacterCommonAsset->HitWall_Dirt;
			break;
		case EPhysicalSurface::SurfaceType3:
			HitSound = AssetSubsystem->CharacterCommonAsset->HitWall_Metal;
			break;
		case EPhysicalSurface::SurfaceType4:
			HitSound = AssetSubsystem->CharacterCommonAsset->HitWall_Wood;
			break;
		}

		if (HitSound)
		{
			UGameplayStatics::PlaySoundAtLocation(GetWorld(), HitSound, HitResult.ImpactPoint);
		}
	}
}

void UMutantMeleeComponent::DropBlood(AActor* OtherActor, float Damage, const FHitResult& TraceHitResult)
{
	ABaseCharacter* OverlappedCharacter = Cast<ABaseCharacter>(OtherActor);
	if (OverlappedCharacter == nullptr) return;

	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	UCharacterCommonAsset* CharacterCommonAsset = AssetSubsystem->CharacterCommonAsset;

	auto BloodEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(),
		CharacterCommonAsset->BloodEffect,
		TraceHitResult.ImpactPoint,
		TraceHitResult.ImpactNormal.Rotation()
	);
	if (BloodEffectComponent)
	{
		BloodEffectComponent->SetVariableInt(TEXT("Count"), ULibraryCommon::GetBloodParticleCount(Damage));
		BloodEffectComponent->SetVariableLinearColor(TEXT("Color"), OverlappedCharacter->BloodColor);
	}
}
