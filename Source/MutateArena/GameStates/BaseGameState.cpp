#include "BaseGameState.h"

#include "TimerManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Equipments/Equipment.h"
#include "MutateArena/GameModes/MutationMode.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/UI/TextChat/TextChat.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "ABaseGameState"

ABaseGameState::ABaseGameState()
{
}

void ABaseGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, EnvironmentManager);
	DOREPLIFETIME(ThisClass, Team1PlayerStates);
	DOREPLIFETIME(ThisClass, Team2PlayerStates);
}

void ABaseGameState::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		EnvironmentManager = Cast<AEnvironmentManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AEnvironmentManager::StaticClass()));
		if (!EnvironmentManager) UE_LOG(LogTemp, Warning, TEXT("EnvironmentManager is not set!"));
	}
}

void ABaseGameState::AddToPlayerStates(ABasePlayerState* BasePlayerState, ETeam Team)
{
	switch (Team)
	{
	case ETeam::Team1:
		Team1PlayerStates.AddUnique(BasePlayerState);
		break;
	case ETeam::Team2:
		Team2PlayerStates.AddUnique(BasePlayerState);
		break;
	}
	
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.Broadcast();
	}
}

void ABaseGameState::RemoveFromPlayerStates(ABasePlayerState* BasePlayerState, ETeam Team)
{
	switch (Team)
	{
	case ETeam::Team1:
		Team1PlayerStates.Remove(BasePlayerState);
		break;
	case ETeam::Team2:
		Team2PlayerStates.Remove(BasePlayerState);
		break;
	}
	
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.Broadcast();
	}
}

void ABaseGameState::ClearAllTeamStates()
{
	Team1PlayerStates.Empty();
	Team2PlayerStates.Empty();

	if (HasAuthority())
	{
		OnRep_Team1PlayerStates();
		OnRep_Team2PlayerStates();
	}
}

void ABaseGameState::OnRep_Team1PlayerStates()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.Broadcast();
	}
}

void ABaseGameState::OnRep_Team2PlayerStates()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		UISubsystem->OnTeamPlayerStatesUpdated.Broadcast();
	}
}

void ABaseGameState::GetPlayerStates(TOptional<ETeam> Team, TArray<ABasePlayerState*>& OutPlayerStates) const
{
	OutPlayerStates.Reset(); // Reset 会清空数组元素，但不会释放已分配的底层内存

	if (Team.IsSet())
	{
		switch (Team.GetValue())
		{
		case ETeam::Team1:
			OutPlayerStates.Append(Team1PlayerStates);
			break;
		case ETeam::Team2:
			OutPlayerStates.Append(Team2PlayerStates);
			break;
		}
	}
	else
	{
		// 提前分配好总内存，避免 Append 时的二次扩容开销
		OutPlayerStates.Reserve(Team1PlayerStates.Num() + Team2PlayerStates.Num());
		OutPlayerStates.Append(Team1PlayerStates);
		OutPlayerStates.Append(Team2PlayerStates);
	}
}

void ABaseGameState::MulticastAddKillLog_Implementation(ABasePlayerState* AttackerState, const FText& CauserName, ABasePlayerState* DamagedState)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		UISubsystem->OnAddKillLog.Broadcast(AttackerState, CauserName, DamagedState);
	}
}

void ABaseGameState::MulticastMeleeLog_Implementation(const FText& AttackerName, const FText& CauserName, const FText& DamagedName)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(PC->GetLocalPlayer()))
		{
			FText DisplayAttacker = FText::FromString(ULibraryCommon::ObfuscateName(AttackerName.ToString(), this));
			FText DisplayDamaged = FText::FromString(ULibraryCommon::ObfuscateName(DamagedName.ToString(), this));
			FText LogMessage = FText::Format(LOCTEXT("MeleeLog", "{0} {1} {2}"), DisplayAttacker, CauserName, DisplayDamaged);
			UISubsystem->OnAnnouncementChange.Broadcast(LogMessage, 5.f);
		}
	}
}

void ABaseGameState::MulticastSendMsg_Implementation(const EMsgType MsgType, const ETeam Team, const FString& PlayerName, const FString& Msg, const EChatChannel Channel)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		UISubsystem->OnReceiveMsg.Broadcast(MsgType, Team, PlayerName, Msg, Channel);
	}
}

void ABaseGameState::AddEquipment(AEquipment* InEquipment)
{
	if (InEquipment)
	{
		AllEquipments.AddUnique(InEquipment);
	}
}

void ABaseGameState::RemoveEquipment(AEquipment* InEquipment)
{
	if (InEquipment)
	{
		AllEquipments.RemoveSwap(InEquipment);
	}
}

#undef LOCTEXT_NAMESPACE
