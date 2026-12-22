#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CommunicationComponent.generated.h"

// 无线电与喷漆（本地发起 -> Server RPC -> Multicast）
UCLASS()
class MUTATEARENA_API UCommunicationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCommunicationComponent();

	void SendRadio(int32 RadioIndex);
	void SprayPaint(int32 PaintIndex);

protected:
	virtual void OnRegister() override;

	UPROPERTY()
	class ABaseCharacter* BaseChar;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

	// 无线电
	UFUNCTION(Server, Unreliable)
	void ServerPlayRadioSound(int32 RadioIndex);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayRadioSound(int32 RadioIndex);
	void LocalPlayRadioSound(int32 RadioIndex);
	double LastRadioSendTime = -100.0;

	// 喷漆（每个角色同时只保留一个）
	UPROPERTY()
	UDecalComponent* SprayPaintDecal;
	UFUNCTION(Server, Unreliable)
	void ServerSprayPaint(int32 PaintIndex, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal, UPrimitiveComponent* HitComp, FName BoneName);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSprayPaint(int32 PaintIndex, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal, UPrimitiveComponent* HitComp, FName BoneName);

};
