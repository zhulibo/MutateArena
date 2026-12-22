#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Scoreboard.generated.h"

class ABaseGameState;
class ABasePlayerState;
class UAssetSubsystem;
class UCommonHierarchicalScrollBox;
class UCommonTextBlock;
class UEOSSubsystem;
class UScoreBoardLineButton;
enum class EScoreboardMode : uint8;

UCLASS()
class MUTATEARENA_API UScoreboard : public UCommonUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	
	UPROPERTY()
	ABaseGameState* BaseGameState;
	
	UPROPERTY()
	UEOSSubsystem* EOSSubsystem;
	UPROPERTY()
	UAssetSubsystem* AssetSubsystem;
	
	void ShowScoreboard(bool bIsShow);
	void HideScoreboard();

	FTimerHandle TimerHandle;
	UPROPERTY(EditAnywhere)
	TSubclassOf<UScoreBoardLineButton> ScoreBoardLineButtonClass;
	UPROPERTY(meta = (BindWidget))
	UCommonHierarchicalScrollBox* Team1ScoreBoardContainer;
	UPROPERTY(meta = (BindWidget))
	UCommonHierarchicalScrollBox* Team2ScoreBoardContainer;

	UPROPERTY(meta = (BindWidget))
	UWidget* Kill;
	UPROPERTY(meta = (BindWidget))
	UWidget* Death;
	UPROPERTY(meta = (BindWidget))
	UWidget* Survive;
	UPROPERTY(meta = (BindWidget))
	UWidget* Infect;

	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Team1Score;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Team2Score;

	UFUNCTION()
	void RefreshScoreBoard();

	EScoreboardMode ResolveScoreboardMode() const;
	void ConfigureHeaderColumns(EScoreboardMode Mode);
	void SetColumnWidgetVisibility(UWidget* Widget, bool bVisible);
	void PopulateContainer(UCommonHierarchicalScrollBox* Container, const TArray<ABasePlayerState*>& Players, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode);

	bool bHeaderConfigured = false;
	EScoreboardMode CachedHeaderMode;

	int32 CachedFPS = INT32_MIN;
	int32 CachedTeam1Score = INT32_MIN;
	int32 CachedTeam2Score = INT32_MIN;
	bool bTeamScoreColorsSet = false;

	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Server;

	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* FPS;

};
