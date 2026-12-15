#include "CommunicationComponent.h"

#include "DrawDebugHelpers.h"
#include "MetaSoundSource.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/DataAssetManager.h"
#include "MutateArena/UI/TextChat/TextChat.h"

UCommunicationComponent::UCommunicationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// Server / Multicast RPC 需要组件复制
	SetIsReplicatedByDefault(true);
}

void UCommunicationComponent::OnRegister()
{
	Super::OnRegister();

	BaseChar = Cast<ABaseCharacter>(GetOwner());
}

void UCommunicationComponent::SendRadio(int32 RadioIndex)
{
	ABaseController* BaseController = Cast<ABaseController>(BaseChar->GetController());
	ABasePlayerState* BasePlayerState = BaseChar->GetPlayerState<ABasePlayerState>();
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (BaseController && BasePlayerState && AssetSubsystem && AssetSubsystem->CommonAsset)
	{
		BaseController->ServerSendMsg(
			EMsgType::Radio,
			BasePlayerState->Team,
			BasePlayerState->GetPlayerName(),
			AssetSubsystem->CommonAsset->RadioTexts[RadioIndex]
		);
	}

	LocalPlayRadioSound(RadioIndex);
	ServerPlayRadioSound(RadioIndex);
}

void UCommunicationComponent::ServerPlayRadioSound_Implementation(int32 RadioIndex)
{
	MulticastPlayRadioSound(RadioIndex);
}

void UCommunicationComponent::MulticastPlayRadioSound_Implementation(int32 RadioIndex)
{
	// 主控端已在 SendRadio 中本地播放
	if (!BaseChar->IsLocallyControlled())
	{
		LocalPlayRadioSound(RadioIndex);
	}
}

void UCommunicationComponent::LocalPlayRadioSound(int32 RadioIndex)
{
	const TArray<UMetaSoundSource*>& RadioSounds = BaseChar->GetCharacterAsset()->RadioSounds;
	if (RadioSounds.IsValidIndex(RadioIndex))
	{
		UGameplayStatics::PlaySoundAtLocation(this, RadioSounds[RadioIndex], BaseChar->GetActorLocation());
	}
}

void UCommunicationComponent::SprayPaint(int32 PaintIndex)
{
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	UGameplayStatics::SpawnSound2D(this, AssetSubsystem->CommonAsset->SprayPaintSound);

	FVector Start = BaseChar->Camera->GetComponentLocation();
	FVector End = Start + BaseChar->Camera->GetForwardVector() * 400.f;

#if !UE_BUILD_SHIPPING
	DrawDebugLine(GetWorld(), Start, End, FColor::Yellow, false, 7.f);
#endif

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(BaseChar);
	if (ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>())
	{
		QueryParams.AddIgnoredActors(BaseGameState->AllEquipments);
	}

	FHitResult OutHit;
	GetWorld()->SweepSingleByChannel(
		OutHit,
		Start,
		End,
		FQuat::Identity,
		ECollisionChannel::ECC_Visibility,
		FCollisionShape::MakeSphere(5.f),
		QueryParams
	);

	if (OutHit.bBlockingHit)
	{
		ServerSprayPaint(PaintIndex, OutHit.ImpactPoint, OutHit.ImpactNormal, OutHit.GetComponent(), OutHit.BoneName);
	}
}

void UCommunicationComponent::ServerSprayPaint_Implementation(int32 PaintIndex, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal,
                                                              UPrimitiveComponent* HitComp, FName BoneName)
{
	MulticastSprayPaint(PaintIndex, ImpactPoint, ImpactNormal, HitComp, BoneName);
}

void UCommunicationComponent::MulticastSprayPaint_Implementation(int32 PaintIndex, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal,
                                                                 UPrimitiveComponent* HitComp, FName BoneName)
{
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CommonAsset)
	{
		// 使用 const 引用，避免每次调用都深拷贝整个 TArray
		const TArray<FSprayPaint>& SprayPaints = AssetSubsystem->CommonAsset->SprayPaints;
		if (SprayPaints.IsValidIndex(PaintIndex))
		{
			if (IsValid(SprayPaintDecal))
			{
				SprayPaintDecal->DestroyComponent();
			}

			// 通过 UDataAssetManager 加载并驻留内存，防止 Decal 销毁后材质被 GC
			UMaterialInterface* DecalMaterial = UDataAssetManager::Get().GetAsset(SprayPaints[PaintIndex].Material);
			if (!DecalMaterial) return;

			// 根据法线计算旋转
			FRotator DecalRotation = FRotationMatrix::MakeFromX(ImpactNormal).Rotator();
			DecalRotation.Roll += 90.f;
			DecalRotation.Yaw += 180.f;

			// 所有客户端（包括发起者）在相同位置生成贴花
			SprayPaintDecal = UGameplayStatics::SpawnDecalAttached(
				DecalMaterial,
				FVector(5.f, 100.f, 100.f),
				HitComp,
				BoneName,
				ImpactPoint,
				DecalRotation,
				EAttachLocation::KeepWorldPosition,
				0.f
			);
		}
	}
}
