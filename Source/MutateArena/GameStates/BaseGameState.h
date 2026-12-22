#pragma once

#include "CoreMinimal.h"
#include "ModularGameState.h"
#include "BaseGameState.generated.h"

class AEquipment;
class AEnvironmentManager;
class ABasePlayerState;
enum class ETeam : uint8;
enum class EMsgType : uint8;
enum class EChatChannel : uint8;

UCLASS()
class MUTATEARENA_API ABaseGameState : public AModularGameState
{
	GENERATED_BODY()

public:
	ABaseGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	UPROPERTY(ReplicatedUsing = OnRep_Team1PlayerStates)
	TArray<ABasePlayerState*> Team1PlayerStates;
	UPROPERTY(ReplicatedUsing = OnRep_Team2PlayerStates)
	TArray<ABasePlayerState*> Team2PlayerStates;

protected:
	UFUNCTION()
	virtual void OnRep_Team1PlayerStates();
	UFUNCTION()
	virtual void OnRep_Team2PlayerStates();

public:
	void GetPlayerStates(TOptional<ETeam> Team, TArray<ABasePlayerState*>& OutPlayerStates) const;
	virtual void AddToPlayerStates(ABasePlayerState* BasePlayerState, ETeam Team);
	virtual void RemoveFromPlayerStates(ABasePlayerState* BasePlayerState, ETeam Team);
	void ClearAllTeamStates();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastAddKillLog(ABasePlayerState* AttackerState, const FText& CauserName, ABasePlayerState* DamagedState);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMeleeLog(const FText& AttackerName, const FText& CauserName, const FText& DamagedName);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastSendMsg(EMsgType MsgType, ETeam Team, const FString& PlayerName, const FString& Msg, EChatChannel Channel);
	
	void AddEquipment(AEquipment* InEquipment);
	void RemoveEquipment(AEquipment* InEquipment);
	UPROPERTY(Transient)
	TArray<AActor*> AllEquipments;
	// TArray<AEquipment*> AllEquipments;

	UPROPERTY(Replicated, Transient)
	AEnvironmentManager* EnvironmentManager;
};
