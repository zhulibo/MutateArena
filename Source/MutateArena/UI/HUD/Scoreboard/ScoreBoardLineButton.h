#pragma once

#include "CoreMinimal.h"
#include "CommonButtonBase.h"
#include "ScoreBoardLineButton.generated.h"

class ABasePlayerState;
class UAssetSubsystem;
class UCommonLazyImage;
class UCommonTextBlock;
enum class ECommonInputType : uint8;
enum class EDNA2 : uint8;

enum class EScoreboardMode : uint8
{
	Mutation,
	TeamDeathMatch,
	Melee
};

UCLASS()
class MUTATEARENA_API UScoreBoardLineButton : public UCommonButtonBase
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Player;
	UPROPERTY(meta = (BindWidget))
	UCommonLazyImage* DNA1;
	UPROPERTY(meta = (BindWidget))
	UCommonLazyImage* DNA2;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Damage;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Kill;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Death;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Survive;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Infect;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Platform;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Input;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Ping;

	void ConfigureColumns(EScoreboardMode Mode);
	void UpdatePlayerData(const ABasePlayerState* PlayerState, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode, UAssetSubsystem* AssetSubsystem);

protected:
	void SetColumnWidgetVisibility(UWidget* Widget, bool bVisible);
	void UpdateDNAIcon(UCommonLazyImage* ImageWidget, EDNA2 NewDNA, EDNA2& CachedDNA, UAssetSubsystem* AssetSubsystem);

	bool bColumnsConfigured = false;
	EScoreboardMode CachedMode = EScoreboardMode::Mutation;

	bool bRowInitialized = false;
	EDNA2 CachedDNA1;
	EDNA2 CachedDNA2;
	FLinearColor CachedColor = FLinearColor::Transparent;
	bool bCachedInactive = false;
	FString CachedDisplayName;
	int32 CachedDamage = INT32_MIN;
	int32 CachedKill = INT32_MIN;
	int32 CachedDeath = INT32_MIN;
	int32 CachedSurvive = INT32_MIN;
	int32 CachedInfect = INT32_MIN;
	FString CachedPlatformName;
	ECommonInputType CachedInputType;
	bool bCachedIsHost = false;
	int32 CachedPing = INT32_MIN;
};
