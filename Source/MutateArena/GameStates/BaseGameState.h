#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "BaseGameState.generated.h"

class AEquipment;
class AEnvironmentManager;
class ABasePlayerState;
enum class ETeam : uint8;
enum class EScoreboardMode : uint8;

UCLASS()
class MUTATEARENA_API ABaseGameState : public AGameState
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

	// 计分板多态接口：由具体玩法 GameState 覆写视图模式与排序规则
	virtual EScoreboardMode GetScoreboardMode() const;
	virtual void SortScoreboardPlayers(TArray<ABasePlayerState*>& Players) const;
	static void SortTeamMatchPlayers(TArray<ABasePlayerState*>& Players);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastAddKillLog(ABasePlayerState* AttackerState, const FText& CauserName, ABasePlayerState* DamagedState);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMeleeLog(const FText& AttackerName, const FText& CauserName, const FText& DamagedName);
	
	void AddEquipment(AEquipment* InEquipment);
	void RemoveEquipment(AEquipment* InEquipment);
	UPROPERTY(Transient)
	TArray<AActor*> AllEquipments;
	// TArray<AEquipment*> AllEquipments;

	UPROPERTY(Replicated, Transient)
	AEnvironmentManager* EnvironmentManager;
};
