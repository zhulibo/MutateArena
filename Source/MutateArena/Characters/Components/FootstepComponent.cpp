#include "FootstepComponent.h"

#include "AbilitySystemComponent.h"
#include "MetaSoundSource.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/Maps/WaterPool.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/GameplayTags.h"

UFootstepComponent::UFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UFootstepComponent::OnRegister()
{
	Super::OnRegister();

	BaseChar = Cast<ABaseCharacter>(GetOwner());
}

void UFootstepComponent::TraceGround(FHitResult& OutHit)
{
	FVector Start = BaseChar->GetActorLocation();
	FVector End = Start - FVector(0.f, 0.f, 100.f);

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(BaseChar);
	Params.bReturnPhysicalMaterial = true;

	GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECollisionChannel::ECC_Visibility, Params);
}

AWaterPool* UFootstepComponent::TraceWaterPool(const FVector& Start, const FVector& End) const
{
	if (!GetWorld() || !BaseChar) return nullptr;

	FHitResult WaterHit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(BaseChar);

	if (GetWorld()->LineTraceSingleByObjectType(WaterHit, Start, End, FCollisionObjectQueryParams(ECC::Chemistry), Params))
	{
		if (AWaterPool* WaterPool = Cast<AWaterPool>(WaterHit.GetActor()))
		{
			if (WaterPool->HasElementTag(TAG_CHEM_ELEMENT_WATER))
			{
				return WaterPool;
			}
		}
	}
	return nullptr;
}

void UFootstepComponent::PlayFootSound()
{
	FHitResult HitResult;
	TraceGround(HitResult);
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (HitResult.bBlockingHit && AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		UCharacterCommonAsset* CharacterCommonAsset = AssetSubsystem->CharacterCommonAsset;
		UMetaSoundSource* Sound = CharacterCommonAsset->FootSound_Concrete;
		bool bIsWater = false;

		if (AWaterPool* WaterPool = TraceWaterPool(BaseChar->GetActorLocation(), HitResult.Location))
		{
			Sound = WaterPool->FootSoundOverride ? WaterPool->FootSoundOverride.Get() : CharacterCommonAsset->FootSound_Water;
			bIsWater = true;
			WaterPool->SpawnWaterSplash(HitResult.Location, 2.f);
		}
		else
		{
			switch (UGameplayStatics::GetSurfaceType(HitResult))
			{
			case EPhysicalSurface::SurfaceType1:
				Sound = CharacterCommonAsset->FootSound_Concrete;
				break;
			case EPhysicalSurface::SurfaceType2:
				Sound = CharacterCommonAsset->FootSound_Dirt;
				break;
			case EPhysicalSurface::SurfaceType3:
				Sound = CharacterCommonAsset->FootSound_Metal;
				break;
			case EPhysicalSurface::SurfaceType4:
				Sound = CharacterCommonAsset->FootSound_Wood;
				break;
			case EPhysicalSurface::SurfaceType5:
				Sound = CharacterCommonAsset->FootSound_Water;
				bIsWater = true;
				break;
			default:
				Sound = CharacterCommonAsset->FootSound_Concrete;
			}
		}

		float VolumeMultiplier;
		USoundAttenuation* DynamicAttenuation;
		GetFootstepAudioSettings(VolumeMultiplier, DynamicAttenuation);

		// 正常播放脚步声（所有人依据衰减听到）
		UGameplayStatics::PlaySoundAtLocation(
			this,
			Sound,
			HitResult.Location,
			VolumeMultiplier,
			1.0f,
			0.0f,
			DynamicAttenuation
		);

		// 水中不留脚印
		if (!bIsWater && ShouldShowFootprint())
		{
			SpawnFootprint(HitResult);
		}
	}
}

void UFootstepComponent::PlayFootLandSound()
{
	FHitResult HitResult;
	TraceGround(HitResult);
	if (AssetSubsystem == nullptr) AssetSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (HitResult.bBlockingHit && AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		UCharacterCommonAsset* CharacterCommonAsset = AssetSubsystem->CharacterCommonAsset;
		UMetaSoundSource* Sound = CharacterCommonAsset->FootLandSound_Concrete;

		if (AWaterPool* WaterPool = TraceWaterPool(BaseChar->GetActorLocation(), HitResult.Location))
		{
			Sound = WaterPool->FootLandSoundOverride ? WaterPool->FootLandSoundOverride.Get() : CharacterCommonAsset->FootLandSound_Water;
			WaterPool->SpawnWaterSplash(HitResult.Location, 3.f);
		}
		else
		{
			switch (UGameplayStatics::GetSurfaceType(HitResult))
			{
			case EPhysicalSurface::SurfaceType1:
				Sound = CharacterCommonAsset->FootLandSound_Concrete;
				break;
			case EPhysicalSurface::SurfaceType2:
				Sound = CharacterCommonAsset->FootLandSound_Dirt;
				break;
			case EPhysicalSurface::SurfaceType3:
				Sound = CharacterCommonAsset->FootLandSound_Metal;
				break;
			case EPhysicalSurface::SurfaceType4:
				Sound = CharacterCommonAsset->FootLandSound_Wood;
				break;
			case EPhysicalSurface::SurfaceType5:
				Sound = CharacterCommonAsset->FootLandSound_Water;
				break;
			}
		}

		float VolumeMultiplier;
		USoundAttenuation* DynamicAttenuation;
		GetFootstepAudioSettings(VolumeMultiplier, DynamicAttenuation);

		UGameplayStatics::PlaySoundAtLocation(
			this,
			Sound,
			HitResult.Location,
			VolumeMultiplier,
			1.0f,
			0.0f,
			DynamicAttenuation
		);
	}
}

void UFootstepComponent::PlayOuchSound()
{
	UGameplayStatics::PlaySoundAtLocation(this, BaseChar->GetCharacterAsset()->OuchSound, BaseChar->GetActorLocation());
}

void UFootstepComponent::GetFootstepAudioSettings(float& OutVolumeMultiplier, USoundAttenuation*& OutAttenuation)
{
	// 默认值
	OutVolumeMultiplier = 1.0f;
	OutAttenuation = nullptr;

	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
	{
		OutAttenuation = AssetSubsystem->CharacterCommonAsset->Atten_Footstep_Normal;
	}

	if (APlayerController* LocalPC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		if (ABaseCharacter* LocalCharacter = Cast<ABaseCharacter>(LocalPC->GetPawn()))
		{
			if (LocalCharacter->GetAbilitySystemComponent() &&
				LocalCharacter->GetAbilitySystemComponent()->HasMatchingGameplayTag(TAG_STATE_DNA_EnhancedHearing))
			{
				if (BaseChar != LocalCharacter)
				{
					ABasePlayerState* LocalPS = LocalCharacter->GetPlayerState<ABasePlayerState>();
					ABasePlayerState* OwnerPS = BaseChar->GetPlayerState<ABasePlayerState>();

					if (LocalPS && OwnerPS)
					{
						if (LocalPS->Team != OwnerPS->Team)
						{
							OutVolumeMultiplier = 1.5f;

							if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset)
							{
								OutAttenuation = AssetSubsystem->CharacterCommonAsset->Atten_Footstep_Enhanced;
							}
						}
					}
				}
			}
		}
	}
}

bool UFootstepComponent::ShouldShowFootprint()
{
	// 获取本地玩家控制器
	APlayerController* LocalPC = GetWorld()->GetFirstPlayerController();
	if (LocalPC == nullptr) return false;

	// 获取本地玩家的 PlayerState
	ABasePlayerState* LocalPS = Cast<ABasePlayerState>(LocalPC->PlayerState);
	if (LocalPS == nullptr) return false;

	// 通过 GameplayTag 判断本地玩家是否拥有嗅觉增强能力
	UAbilitySystemComponent* LocalASC = LocalPS->GetAbilitySystemComponent();
	if (LocalASC == nullptr || !LocalASC->HasMatchingGameplayTag(TAG_STATE_DNA_EnhancedSmell)) return false;

	// 获取当前发出脚步声角色的 PlayerState
	ABasePlayerState* OwnerPS = BaseChar->GetPlayerState<ABasePlayerState>();
	if (OwnerPS == nullptr) return false;

	// 判断是否为敌对阵营（确保双方都不处于 NoTeam 状态且阵营不同）
	return LocalPS->Team != ETeam::NoTeam &&
		OwnerPS->Team != ETeam::NoTeam &&
		LocalPS->Team != OwnerPS->Team;
}

void UFootstepComponent::SpawnFootprint(const FHitResult& HitResult)
{
	UPrimitiveComponent* HitComponent = HitResult.GetComponent();
	if (HitComponent == nullptr) return;

	// 贴花尺寸 (X: 投影深度, Y: 宽度, Z: 长度)
	FVector DecalSize = FVector(5.f, 30.f, 15.f);

	FVector DecalProjectionDir = -HitResult.ImpactNormal;
	// 将角色前向向量投影到地面法线平面，防止在斜坡上出现透视变形
	FVector ForwardOnSurface = FVector::VectorPlaneProject(BaseChar->GetActorForwardVector(), HitResult.ImpactNormal).GetSafeNormal();
	// 在传入 Y 轴参数时加上负号，使贴花水平旋转 180 度修正方向
	FRotator DecalRotation = FRotationMatrix::MakeFromXY(DecalProjectionDir, -ForwardOnSurface).Rotator();

	float LifeSpan = 8.0f;
	UDecalComponent* FootprintDecal = UGameplayStatics::SpawnDecalAttached(
		AssetSubsystem->CharacterCommonAsset->MI_Footprint,
		DecalSize,
		HitComponent, // 附着到的目标组件
		HitResult.BoneName, // 附着到特定骨骼
		HitResult.Location, // 生成位置
		DecalRotation, // 生成旋转
		EAttachLocation::KeepWorldPosition, // 保持世界坐标系下的位置和旋转
		LifeSpan
	);

	// 渐隐
	if (FootprintDecal)
	{
		FootprintDecal->SetFadeOut(LifeSpan - 4.0f, 4.0f, false);
	}
}
