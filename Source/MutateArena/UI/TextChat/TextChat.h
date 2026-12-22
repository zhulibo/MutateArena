#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "TextChat.generated.h"

enum class ETeam : uint8;
class UChatInputCapture;
class UMsgLineButton;

UENUM(BlueprintType)
enum class EChatChannel : uint8
{
	All,
	Team,
};

UENUM(BlueprintType)
enum class EMsgType : uint8
{
	Msg,
	Radio,
	Join,
	Left,
	Kicked,
	Disconnected,
	Closed,
	Start,
	HostChange,
	ServerNameChange,
	ModeNameChange,
	MapNameChange,
	MatchRoundChange,
	MatchTimeChange,
};

UCLASS()
class MUTATEARENA_API UTextChat : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	void ShowMsg(EMsgType MsgType, ETeam Team, const FString& PlayerName, const FString& Msg = FString(), EChatChannel Channel = EChatChannel::All);
	void OpenTextChatInput(UChatInputCapture* InCapture);
	void CloseTextChatInput();
	void ToggleChatChannel();
	void InitInGameChat();
	void ResetChat();

	UPROPERTY(meta = (BindWidget))
	class UCommonHierarchicalScrollBox* MsgContainer;
	UPROPERTY(meta = (BindWidget))
	class UEditableTextBox* MsgEditableTextBox;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	UPROPERTY()
	class UEOSSubsystem* EOSSubsystem;
	UPROPERTY()
	class ABaseController* BaseController;
	UPROPERTY()
	class ABasePlayerState* BasePlayerState;

	UPROPERTY(meta = (BindWidget))
	class UCommonButtonBase* MsgContainerHoverButton;
	UPROPERTY(meta = (BindWidget))
	class UCommonTextBlock* ChannelText;

	void ShowTextChat();
	bool IsInGameChat();
	ETeam GetLocalTeam();
	FString GetLocalPlayerName();
	void NotifyPlayerActive();
	void UpdateChannelDisplay();
	void FocusEditableTextBoxNextTick();

	UPROPERTY(EditAnywhere)
	TSubclassOf<UMsgLineButton> MsgLineButtonClass;
	UFUNCTION()
	void OnMsgTextChanged(const FText& Text);
	UFUNCTION()
	void OnMsgCommitted(const FText& Text, ETextCommit::Type CommitMethod);
	bool SendMsg();

	void ApplyMsgLineContent(UMsgLineButton* MsgLineButton);
	void RefreshAllMsgLines();
	void OnMsgLineClicked(UMsgLineButton* ClickedLine);

	void ScheduleFadeOut();
	void ClearFadeTimers();
	void StartFadeOutStep();
	void TickFadeOut();

	TWeakObjectPtr<UChatInputCapture> ActiveInputCapture;
	EChatChannel CurrentChannel = EChatChannel::All;
	bool bIsClampingText = false;
	TArray<double> RecentSendTimestamps;
	double SendMutedUntil = -100.0;

	FTimerHandle FadeOutDelayTimerHandle;
	FTimerHandle FadeOutTickTimerHandle;
	float CurrentFadeAlpha = 1.f;
};
