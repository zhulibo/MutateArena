#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MutateArena/System/TextChat/ChatTypes.h"
#include "BaseController.generated.h"

enum class EHUDState : uint8;
struct FInputActionValue;
enum class ETeam : uint8;
enum class ECommonInputType : uint8;

UCLASS()
class MUTATEARENA_API ABaseController : public APlayerController
{
	GENERATED_BODY()
	
public:
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetPawn (APawn* InPawn) override;
	virtual void OnRep_Pawn() override;
	virtual void SetViewTarget(class AActor* NewViewTarget, FViewTargetTransitionParams TransitionParams) override;
	
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRep_PlayerState() override;
	virtual void SetupInputComponent() override;
	virtual void OnUnPossess() override;
	void SyncLocalPlayerInfoToState();
	void OnInputMethodChanged(ECommonInputType NewInputType);
	UPROPERTY()
	class UStorageSubsystem* StorageSubsystem;

	void LookMouseWhenDead(const FInputActionValue& Value);
	void LookStickWhenDead(const FInputActionValue& Value);

	void ScoreboardButtonPressed(const FInputActionValue& Value);
	void ScoreboardButtonReleased(const FInputActionValue& Value);
	
	void PauseMenuButtonPressed(const FInputActionValue& Value);
	void DebugMenuButtonPressed(const FInputActionValue& Value);

	void RadialMenuButtonPressed(const FInputActionValue& Value);
	void RadialMenuButtonReleased(const FInputActionValue& Value);
	void RadialMenuSwitchButtonPressed(const FInputActionValue& Value);
	void RadialMenuSelect(const FInputActionValue& Value);

	void TextChat(const FInputActionValue& Value);
	
	// Diff between client and server WORLD TIME, not network delay.
	float ServerClientDeltaTime = 0.f;
	void HandleServerClientDeltaTime();
	UFUNCTION(Server, Reliable)
	void RequestServerTime(float ClientTime);
	UFUNCTION(Client, Reliable)
	void ReturnServerTime(float ClientTime, float ServerTime);
	bool bServerClientDeltaTimeHasInit = false;
	float GetServerTime();

	UPROPERTY(EditAnywhere)
	TSubclassOf<class UGameLayout> GameLayoutClass;
	void AddGameLayout();

public:
	// 观战
	UFUNCTION()
	void SetPlayerSpectate();
	UFUNCTION()
	void SetPlayerPlay();
	UFUNCTION(Client, Reliable)
	void ClientHUDStateChanged(EHUDState HUDState);

protected:
	void SetHUDWarmupCountdown(int32 CountdownTime);

	virtual void HandleMatchHasStarted();
	virtual void HandleMatchHasEnded();
	virtual void HandleLeavingMap();

public:
	virtual void SetHUDHealth(float Health) {}

	virtual void InitHUD() {}
protected:
	virtual void SetHUDTime() {}

public:
	UFUNCTION(Server, Reliable)
	void ServerSendChatMsg(EChatChannel Channel, const FString& Msg);
	UFUNCTION(Server, Reliable)
	void ServerSendRadioMsg(int32 RadioIndex);
	UFUNCTION(Client, Reliable)
	void ClientReceiveMsg(const FChatMessage& Message);

	void NotifyPlayerActive();
	
	UFUNCTION()
	void GiveEquipment(FString EquipmentName);
	
	float LastActiveTime;

private:
	FChatRateLimiter ServerChatRateLimiter;
	double LastServerRadioTime = -100.0;
	
};
