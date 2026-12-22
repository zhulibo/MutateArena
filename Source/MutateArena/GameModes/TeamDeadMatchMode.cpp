#include "TeamDeadMatchMode.h"

#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/PlayerControllers/TeamDeadMatchController.h"
#include "MutateArena/PlayerStates/TeamDeadMatchPlayerState.h"
#include "MutateArena/GameStates/TeamDeadMatchGameState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/DevSetting.h"
#include "MutateArena/System/EOSSubsystem.h"

void ATeamDeadMatchMode::BeginPlay()
{
	Super::BeginPlay();

	if (UEOSSubsystem* EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>())
	{
		if (EOSSubsystem->GetLobbyMatchTime() > 0)
		{
			MatchTime = 60.f * EOSSubsystem->GetLobbyMatchTime();
		}
	}

#if WITH_EDITOR
	// 不包括Standalone
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		if (GetDefault<UDevSetting>()->bUseMutationSettings)
		{
			WarmupTime = GetDefault<UDevSetting>()->WarmupTime;
		}

		// 使用反射获取PIE设置中的玩家数量，避免Runtime模块强依赖UnrealEd导致打包失败
		int32 PIEPlayerCount = 1;
		if (UClass* PlaySettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/UnrealEd.LevelEditorPlaySettings")))
		{
			if (UObject* PlaySettings = PlaySettingsClass->GetDefaultObject())
			{
				if (FIntProperty* NumClientsProp = FindFProperty<FIntProperty>(PlaySettingsClass, TEXT("PlayNumberOfClients")))
				{
					PIEPlayerCount = NumClientsProp->GetPropertyValue_InContainer(PlaySettings);
				}
			}
		}

		WarmupTime += PIEPlayerCount * 0.5f;
	}
#endif
	
}

void ATeamDeadMatchMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 比赛前
	if (MatchState == MatchState::WaitingToStart)
	{
		CountdownTime = LevelStartTime + WarmupTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			StartMatch();
		}
	}
	// 比赛中
	else if (MatchState == MatchState::InProgress)
	{
		CountdownTime = LevelStartTime + WarmupTime + MatchTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			EndMatch();
		}
	}
	// 比赛后
	else if (MatchState == MatchState::WaitingPostMatch)
	{
		CountdownTime = MatchEndTime + CooldownTime - GetWorld()->GetTimeSeconds();
		if (CountdownTime <= 0.f)
		{
			StartToLeaveMap();
		}
	}
}

void ATeamDeadMatchMode::EndMatch()
{
	if (bIsEndingMatch) return;
	bIsEndingMatch = true;

	// 比赛时间结束时结束监视比赛状态
	bWatchMatchState = false;

	MatchEndTime = GetWorld()->GetTimeSeconds();

	Super::EndMatch();
}

// MatchState变化时通知所有Controller
void ATeamDeadMatchMode::OnMatchStateSet()
{
	Super::OnMatchStateSet();

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ATeamDeadMatchController* TeamDeadMatchController = Cast<ATeamDeadMatchController>(*It))
		{
			TeamDeadMatchController->OnMatchStateSet(MatchState);
		}
	}
}

// 游戏开始
void ATeamDeadMatchMode::HandleMatchHasStarted()
{
	Super::HandleMatchHasStarted();

	// 生成角色
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ATeamDeadMatchController* TeamDeadMatchController = Cast<ATeamDeadMatchController>(*It))
		{
			HandleSpawn(TeamDeadMatchController);
		}
	}

	// 角色生成后开始监视比赛状态
	bWatchMatchState = true;

	GetWorld()->GetTimerManager().SetTimer(ChangeLobbyStatusTimerHandle, this, &ThisClass::HandleChangeLobbyStatus,60.f, true);
}

void ATeamDeadMatchMode::HandleSpawn(AController* Controller)
{
	if (TeamDeadMatchGameState == nullptr) TeamDeadMatchGameState = GetGameState<ATeamDeadMatchGameState>();
	if (TeamDeadMatchGameState)
	{
		ETeam Team = ETeam::NoTeam;

		if (UEOSSubsystem* EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>())
		{
			Team = EOSSubsystem->GetMemberTeam(EOSSubsystem->GetMemberByPlayerName(Controller->PlayerState->GetPlayerName()));
		}

		if (Team == ETeam::NoTeam)
		{
			Team = TeamDeadMatchGameState->Team1PlayerStates.Num() > TeamDeadMatchGameState->Team2PlayerStates.Num() ? ETeam::Team2 : ETeam::Team1;
		}

		AssignTeam(Controller, Team);
	}

	SpawnHumanCharacter(Controller);
}

// 中途加入
void ATeamDeadMatchMode::OnPostLogin(AController* Controller)
{
	Super::OnPostLogin(Controller);

	// 生成角色
	if (MatchState == MatchState::InProgress)
	{
		HandleSpawn(Controller);
	}

	BroadcastPlayerJoinMsg(Controller);
}

void ATeamDeadMatchMode::OnCharacterKilled(AActor* DamagedActor, AController* DamagedController, ABasePlayerState* DamagedState,
	ABasePlayerState* AttackerState, const FGameplayTagContainer& DamageTags, AActor* DamageCauser, UObject* SourceObject)
{
	if (AttackerState && AttackerState != DamagedState)
	{
		if (TeamDeadMatchGameState == nullptr) TeamDeadMatchGameState = GetGameState<ATeamDeadMatchGameState>();
		if (TeamDeadMatchGameState)
		{
			TeamDeadMatchGameState->AddTeamScore(AttackerState->Team);
		}

		AttackerState->AddKill();
		AttackerState->AddKillStreak();
	}

	AddKillLog(AttackerState, SourceObject, DamageCauser, DamageTags, DamagedState);

	if (DamagedState)
	{
		DamagedState->AddDeath();
	}

	TWeakObjectPtr<ACharacter> WeakChar(Cast<ACharacter>(DamagedActor));
	TWeakObjectPtr<AController> WeakController(DamagedController);
	FTimerHandle RespawnTimerHandle;
	GetWorldTimerManager().SetTimer(RespawnTimerHandle, [this, WeakChar, WeakController]()
	{
		if (WeakChar.IsValid() && WeakController.IsValid() && WeakController->GetPawn() == WeakChar.Get())
		{
			HumanRespawn(WeakChar.Get(), WeakController.Get());
		}
	}, 3.f, false);
}

// 角色重生
void ATeamDeadMatchMode::HumanRespawn(ACharacter* Character, AController* Controller)
{
	if (Character && Controller)
	{
		Character->Destroy();

		SpawnHumanCharacter(Controller);
	}
}

void ATeamDeadMatchMode::HandleChangeLobbyStatus()
{
	float Time = GetWorld()->GetTimeSeconds() - LevelStartTime - WarmupTime;
	int64 Minute = Time / 60 + 1;
	ChangeLobbyStatus(Minute);
}
