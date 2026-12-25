#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GameFramework/GameMode.h"
#include "MutateArena/System/TextChat/ChatTypes.h"
#include "BaseMode.generated.h"

UCLASS(Abstract)
class MUTATEARENA_API ABaseMode : public AGameMode
{
	GENERATED_BODY()

public:
	ABaseMode();
	
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndMatch() override;
	
	float LevelStartTime = 0.f;

	virtual float ModifyDamage(AActor* DamagedActor, float InDamage, const FGameplayTagContainer& DamageTags) const { return InDamage; }
	virtual void OnCharacterDamaged(AActor* DamagedActor, class ABasePlayerState* DamagedState, ABasePlayerState* AttackerState,
		float RawDamage, float TakenDamage, const FGameplayTagContainer& DamageTags, AActor* DamageCauser);
	virtual void OnCharacterKilled(AActor* DamagedActor, AController* DamagedController, ABasePlayerState* DamagedState,
		ABasePlayerState* AttackerState, const FGameplayTagContainer& DamageTags, AActor* DamageCauser, UObject* SourceObject) {}

	// 局内聊天/无线电/系统消息的服务端统一分发入口（单通道保序与队内过滤）
	void BroadcastChatMessage(EMsgType MsgType, const class ABasePlayerState* SubjectPlayerState, EChatChannel Channel = EChatChannel::All, const FString& Msg = FString());
	
protected:
	virtual void BeginPlay() override;
	virtual void OnPostLogin(AController* NewPlayer) override;
	void BroadcastPlayerJoinMsg(AController* NewPlayer);
	virtual void HandleMatchHasEnded() override;

	virtual void HandleLeavingMap() override;

	UPROPERTY()
	class ABaseGameState* BaseGameState;

	UFUNCTION()
	void SpawnHumanCharacter(AController* Controller);

	UPROPERTY()
	TArray<class APlayerStart*> Team1PlayerStarts;
	UPROPERTY()
	TArray<APlayerStart*> Team2PlayerStarts;
	AActor* FindCharacterPlayerStart(ETeam Team);
	void AssignTeam(AController* Controller, ETeam Team);

	void AddKillLog(ABasePlayerState* AttackerState, UObject* SourceObject, AActor* DamageCauser, const FGameplayTagContainer& DamageTags, ABasePlayerState* DamagedState);

	UFUNCTION()
	void ChangeLobbyStatus(int64 Status);
	
};
