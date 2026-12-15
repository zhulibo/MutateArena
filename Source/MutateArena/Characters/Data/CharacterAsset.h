#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MutateArena/Characters/Data/CharacterType.h"
#include "MutateArena/MutateArena.h"
#include "CharacterAsset.generated.h"

class UGameplayEffect;
class AHumanCharacter;
class UTextureRenderTarget2D;
class UMaterialParameterCollection;
class UMaterialInterface;

UCLASS()
class MUTATEARENA_API UCharacterCommonAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// 脚步声
	UPROPERTY(EditAnywhere, Category = "FootSound")
	class UMetaSoundSource* FootSound_Concrete;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootSound_Dirt;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootSound_Metal;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootSound_Wood;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootSound_Water;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootLandSound_Concrete;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootLandSound_Dirt;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootLandSound_Metal;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootLandSound_Wood;
	UPROPERTY(EditAnywhere, Category = "FootSound")
	UMetaSoundSource* FootLandSound_Water;

	// GAS
	UPROPERTY(EditAnywhere, Category = "GAS")
	TArray<TSubclassOf<class UGameplayAbilityBase>> HumanDefaultAbilities;
	
	UPROPERTY(EditAnywhere, Category = "GAS")
	TArray<TSubclassOf<UGameplayAbilityBase>> MutantDefaultAbilities;
	
	// Character
	UPROPERTY(EditAnywhere, Category = "Character")
	UMaterialInterface* MI_Overlay_Dead;
	UPROPERTY(EditAnywhere, Category = "Audio")
	
	class USoundAttenuation* Atten_Footstep_Normal;
	UPROPERTY(EditAnywhere, Category = "Audio")
	class USoundAttenuation* Atten_Footstep_Enhanced;

	// 受伤
	UPROPERTY(EditAnywhere, Category = "Hurt")
	UMaterialInterface* MI_Hurt;

	UPROPERTY(EditAnywhere, Category = "Blood")
	class UNiagaraSystem* BloodEffect;

	// 闪光弹
	UPROPERTY(EditAnywhere, Category = "Flashbang")
	UTextureRenderTarget2D* RT_Flashbang;
	UPROPERTY(EditAnywhere, Category = "Flashbang")
	UMaterialInterface* MI_Flashbang;

	// 小地图
	UPROPERTY(EditAnywhere, Category = "Minimap")
	UTextureRenderTarget2D* RT_Minimap;
	
	// DNA
	UPROPERTY(EditAnywhere, Category = "DNA")
	UMaterialParameterCollection* MPC_EnhancedVision;
	
	// 脚印贴花
	UPROPERTY(EditAnywhere)
	TObjectPtr<UMaterialInterface> MI_Footprint;

	// AMutantCharacter击墙
	UPROPERTY(EditAnywhere, Category = "HitWall")
	UMaterialInterface* WallMarkDecal;
	UPROPERTY(EditAnywhere, Category = "HitWall")
	UMetaSoundSource* HitWall_Concrete;
	UPROPERTY(EditAnywhere, Category = "HitWall")
	UMetaSoundSource* HitWall_Dirt;
	UPROPERTY(EditAnywhere, Category = "HitWall")
	UMetaSoundSource* HitWall_Metal;
	UPROPERTY(EditAnywhere, Category = "HitWall")
	UMetaSoundSource* HitWall_Wood;
	
	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(DataAsset::CharacterCommon, GetFName());
	}

};

UCLASS(Abstract)
class MUTATEARENA_API UCharacterAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FText ShowName;

	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UTexture2D> ShowImg;

	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UTexture2D> ShowImgFullBody;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UGameplayEffect> DefaultAttrEffect;

	// 跌落受伤语音
	UPROPERTY(EditAnywhere)
	class UMetaSoundSource* OuchSound;

	// 无线电语音，索引与 UCommonAsset::RadioTexts 对应
	// https://aistudio.google.com/generate-speech 提示语：我在制作一款射击游戏，我需要生成游戏中的无线电语音，类似于cs中的无线电
	// 文本：Storm the front / Good job / Affirmative / Enemy spotted / Keep front line team / Stick together team / Negative / Follow me
	// 嗓音：Solider 萨达奇比亚 Tank 土卫二 Ghost 带领
	UPROPERTY(EditAnywhere)
	TArray<UMetaSoundSource*> RadioSounds;
};

UCLASS()
class MUTATEARENA_API UHumanAsset : public UCharacterAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	EHumanName CharacterName = EHumanName::None;

	UPROPERTY(EditAnywhere)
	TSoftClassPtr<AHumanCharacter> CharacterClass;

	/**
	 * Must be the same as the OfferId in dev portal,
	 * Used to determine the button type in the UShop::OnQueryOffersComplete.
	 */
	UPROPERTY(EditAnywhere)
	FString OfferId;

	/**
	 * Must be same as the audience item ID in dev portal,
	 * Used to determine whether player's account owns the product.
	 */
	UPROPERTY(EditAnywhere)
	FString AudienceItemId;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(DataAsset::Human, GetFName());
	}
	
};

UCLASS()
class MUTATEARENA_API UMutantAsset : public UCharacterAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	EMutantName CharacterName = EMutantName::None;

	UPROPERTY(EditAnywhere)
	TSoftClassPtr<class AMutantCharacter> CharacterClass;

	UPROPERTY(EditAnywhere)
	FText Attribute;
	UPROPERTY(EditAnywhere)
	FText Skill;
	UPROPERTY(EditAnywhere)
	FText Desc;

	UPROPERTY(EditAnywhere)
	float LightAttackDamage = 0.f;
	UPROPERTY(EditAnywhere)
	float HeavyAttackDamage = 0.f;
	
	UPROPERTY(EditAnywhere)
	TArray<FName> TraceSockets_R;
	UPROPERTY(EditAnywhere)
	float TraceRadius_R = 10.f;
	UPROPERTY(EditAnywhere)
	TArray<FName> TraceSockets_L;
	UPROPERTY(EditAnywhere)
	float TraceRadius_L = 10.f;
	
	UPROPERTY(EditAnywhere)
	UMetaSoundSource* BornSound;

	UPROPERTY(EditAnywhere)
	TObjectPtr<UAnimMontage> LightAttackMontage1P;
	UPROPERTY(EditAnywhere)
	TObjectPtr<UAnimMontage> HeavyAttackMontage1P;
	UPROPERTY(EditAnywhere)
	TObjectPtr<UAnimMontage> LightAttackMontage;
	UPROPERTY(EditAnywhere)
	TObjectPtr<UAnimMontage> HeavyAttackMontage;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UGameplayAbilityBase> SkillAbility;
	UPROPERTY(EditAnywhere)
	TSubclassOf<UGameplayEffect> LevelUpEffect;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(DataAsset::Mutant, GetFName());
	}

};
