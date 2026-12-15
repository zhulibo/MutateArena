#include "PickupEquipment.h"

#include "Components/SphereComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Characters/Components/LoadoutComponent.h"
#include "MutateArena/Equipments/Equipment.h"
#include "MutateArena/Equipments/Data/EquipmentAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/DataAssetManager.h"

void APickupEquipment::BeginPlay()
{
	Super::BeginPlay();

	OverlapSphere->SetCollisionResponseToChannel(ECC::MeshTeam1, ECollisionResponse::ECR_Overlap);

	if (HasAuthority() && EquipmentName != EEquipmentName::None)
	{
		UWorld* World = GetWorld();
		UAssetSubsystem* AssetSubsystem = World->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		UEquipmentAsset* Asset = AssetSubsystem->GetEquipmentAssetByName(EquipmentName);
		if (!Asset) return;

		TSubclassOf<AEquipment> EquipClass = UDataAssetManager::Get().GetSubclass(Asset->GetEquipmentClass());
		if (!EquipClass) return;

		// 延迟生成以在 BeginPlay 前设置 EquipmentName，确保装备能正确加载 DataAsset
		Equipment = World->SpawnActorDeferred<AEquipment>(
			EquipClass,
			FTransform::Identity,
			nullptr,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn
		);

		if (Equipment)
		{
			Equipment->EquipmentName = EquipmentName;
			Equipment->FinishSpawning(FTransform::Identity);

			// 放入补给箱中时，将其设为 Holstered 状态以隐藏模型与阴影
			Equipment->SetState(EEquipmentState::Holstered);
		}
	}
}

void APickupEquipment::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
                                       UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority()) return;

	if (AHumanCharacter* OverlapHumanCharacter = Cast<AHumanCharacter>(OtherActor))
	{
		OverlapHumanCharacter->LoadoutComp->GivePickupEquipment(this);
	}
}
