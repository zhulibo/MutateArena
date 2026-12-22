#include "Scoreboard.h"
#include "CommonHierarchicalScrollBox.h"
#include "CommonTextBlock.h"
#include "ScoreBoardLineButton.h"
#include "TimerManager.h"
#include "Components/SizeBox.h"
#include "Engine/GameInstance.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/GameStates/MeleeGameState.h"
#include "MutateArena/GameStates/TeamDeadMatchGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/EOSSubsystem.h"
#include "MutateArena/System/FrameBudgetSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

void UScoreboard::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetVisibility(ESlateVisibility::Collapsed);

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->ShowScoreboard.AddUObject(this, &ThisClass::ShowScoreboard);
		UISubsystem->ShowPauseMenu.AddUObject(this, &ThisClass::HideScoreboard);
		UISubsystem->ShowTextChat.AddUObject(this, &ThisClass::HideScoreboard);
	}
}

void UScoreboard::NativeDestruct()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->ShowScoreboard.RemoveAll(this);
		UISubsystem->ShowPauseMenu.RemoveAll(this);
		UISubsystem->ShowTextChat.RemoveAll(this);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle);
	}

	Super::NativeDestruct();
}

void UScoreboard::HideScoreboard()
{
	ShowScoreboard(false);
}

void UScoreboard::ShowScoreboard(bool bIsShow)
{
	if (bIsShow)
	{
		const ESlateVisibility CurrentVisibility = GetVisibility();
		if (CurrentVisibility == ESlateVisibility::SelfHitTestInvisible || CurrentVisibility == ESlateVisibility::Visible)
		{
			return;
		}

		if (EOSSubsystem == nullptr) EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>();
		if (EOSSubsystem)
		{
			Server->SetText(FText::FromString(ULibraryCommon::ObfuscateServerName(EOSSubsystem->GetLobbyServerName(), this)));
		}

		SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		// 先同步刷新一次，消除打开首帧闪现旧数据或占位文字
		RefreshScoreBoard();

		GetWorld()->GetTimerManager().SetTimer(TimerHandle, this, &ThisClass::RefreshScoreBoard, 0.1f, true);
	}
	else
	{
		SetVisibility(ESlateVisibility::Collapsed);

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimerHandle);
		}
	}
}

EScoreboardMode UScoreboard::ResolveScoreboardMode() const
{
	if (BaseGameState)
	{
		if (BaseGameState->ActorHasTag(ActorTags::GameStateTDM))
		{
			return EScoreboardMode::TeamDeathMatch;
		}
		if (BaseGameState->ActorHasTag(ActorTags::GameStateMelee))
		{
			return EScoreboardMode::Melee;
		}
	}
	return EScoreboardMode::Mutation;
}

void UScoreboard::SetColumnWidgetVisibility(UWidget* Widget, bool bVisible)
{
	if (!Widget) return;

	const ESlateVisibility TargetVisibility = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (USizeBox* ParentSizeBox = Cast<USizeBox>(Widget->GetParent()))
	{
		ParentSizeBox->SetVisibility(TargetVisibility);
	}
	else
	{
		Widget->SetVisibility(TargetVisibility);
	}
}

void UScoreboard::ConfigureHeaderColumns(EScoreboardMode Mode)
{
	if (bHeaderConfigured && CachedHeaderMode == Mode) return;

	bHeaderConfigured = true;
	CachedHeaderMode = Mode;

	const bool bIsMutation = (Mode == EScoreboardMode::Mutation);
	SetColumnWidgetVisibility(Survive, bIsMutation);
	SetColumnWidgetVisibility(Infect, bIsMutation);
	SetColumnWidgetVisibility(Kill, !bIsMutation);
	SetColumnWidgetVisibility(Death, !bIsMutation);
	SetColumnWidgetVisibility(Team1Score, !bIsMutation);
	SetColumnWidgetVisibility(Team2Score, !bIsMutation);
	if (bIsMutation)
	{
		Team2ScoreBoardContainer->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UScoreboard::PopulateContainer(UCommonHierarchicalScrollBox* Container, const TArray<ABasePlayerState*>& Players, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode)
{
	if (!Container) return;

	const int32 CurrentPlayerCount = Players.Num();
	const int32 ExistingWidgetCount = Container->GetChildrenCount();

	// 1. 复用或创建 Widget 以匹配当前玩家数量
	for (int32 i = 0; i < CurrentPlayerCount; ++i)
	{
		UScoreBoardLineButton* LineWidget = nullptr;

		if (i < ExistingWidgetCount)
		{
			LineWidget = Cast<UScoreBoardLineButton>(Container->GetChildAt(i));
			if (LineWidget)
			{
				LineWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
		}
		else
		{
			LineWidget = CreateWidget<UScoreBoardLineButton>(this, ScoreBoardLineButtonClass);
			if (LineWidget)
			{
				LineWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				Container->AddChild(LineWidget);
			}
		}

		if (LineWidget)
		{
			LineWidget->UpdatePlayerData(Players[i], LocalPlayerState, Mode, AssetSubsystem);
		}
	}

	// 2. 折叠多余的 Widget
	for (int32 i = CurrentPlayerCount; i < Container->GetChildrenCount(); ++i)
	{
		if (UWidget* ExtraWidget = Container->GetChildAt(i))
		{
			ExtraWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UScoreboard::RefreshScoreBoard()
{
	const ESlateVisibility CurrentVisibility = GetVisibility();
	if (CurrentVisibility != ESlateVisibility::SelfHitTestInvisible && CurrentVisibility != ESlateVisibility::Visible)
	{
		return;
	}

	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState)
	{
		const EScoreboardMode Mode = ResolveScoreboardMode();
		ConfigureHeaderColumns(Mode);

		if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();

		ABasePlayerState* LocalBasePlayerState = GetOwningPlayerState<ABasePlayerState>();

		// 使用 PlayerArray 以覆盖热身期、观战及未分队玩家
		TArray<ABasePlayerState*> PlayerStates;
		PlayerStates.Reserve(BaseGameState->PlayerArray.Num());
		for (APlayerState* PS : BaseGameState->PlayerArray)
		{
			if (ABasePlayerState* BasePS = Cast<ABasePlayerState>(PS))
			{
				PlayerStates.Add(BasePS);
			}
		}

		if (Mode == EScoreboardMode::Mutation)
		{
			Algo::Sort(PlayerStates, [](const ABasePlayerState* A, const ABasePlayerState* B)
			{
				if (A->Damage != B->Damage) return A->Damage > B->Damage;
				if (A->Infect != B->Infect) return A->Infect > B->Infect;
				if (A->Survive != B->Survive) return A->Survive > B->Survive;
				return A->GetPlayerId() < B->GetPlayerId();
			});

			PopulateContainer(Team1ScoreBoardContainer, PlayerStates, LocalBasePlayerState, Mode);
			TArray<ABasePlayerState*> EmptyList;
			PopulateContainer(Team2ScoreBoardContainer, EmptyList, LocalBasePlayerState, Mode);
			Team2ScoreBoardContainer->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			const ETeam PrimaryTeam = (LocalBasePlayerState && LocalBasePlayerState->Team != ETeam::NoTeam)
				? LocalBasePlayerState->Team
				: ETeam::Team1;
			const ETeam SecondaryTeam = (PrimaryTeam == ETeam::Team1) ? ETeam::Team2 : ETeam::Team1;

			// 左侧队伍总比分与右侧 Team1/Team2 容器阵营一一对应
			float Score1 = 0.f;
			float Score2 = 0.f;
			if (ATeamDeadMatchGameState* TDMGS = Cast<ATeamDeadMatchGameState>(BaseGameState))
			{
				Score1 = TDMGS->GetTeamScore(PrimaryTeam);
				Score2 = TDMGS->GetTeamScore(SecondaryTeam);
			}
			else if (AMeleeGameState* MeleeGS = Cast<AMeleeGameState>(BaseGameState))
			{
				Score1 = MeleeGS->GetTeamScore(PrimaryTeam);
				Score2 = MeleeGS->GetTeamScore(SecondaryTeam);
			}
			const int32 Score1Int = FMath::RoundToInt(Score1);
			const int32 Score2Int = FMath::RoundToInt(Score2);
			if (CachedTeam1Score != Score1Int)
			{
				CachedTeam1Score = Score1Int;
				Team1Score->SetText(FText::AsNumber(Score1Int));
			}
			if (CachedTeam2Score != Score2Int)
			{
				CachedTeam2Score = Score2Int;
				Team2Score->SetText(FText::AsNumber(Score2Int));
			}
			if (!bTeamScoreColorsSet)
			{
				bTeamScoreColorsSet = true;
				Team1Score->SetColorAndOpacity(Colors::Blue);
				Team2Score->SetColorAndOpacity(Colors::Red);
			}

			auto TeamMatchSort = [](const ABasePlayerState* A, const ABasePlayerState* B)
			{
				if (A->Kill != B->Kill) return A->Kill > B->Kill;
				if (A->Damage != B->Damage) return A->Damage > B->Damage;
				if (A->Death != B->Death) return A->Death < B->Death;
				return A->GetPlayerId() < B->GetPlayerId();
			};

			TArray<ABasePlayerState*> PrimaryPlayers;
			TArray<ABasePlayerState*> SecondaryPlayers;
			for (ABasePlayerState* PS : PlayerStates)
			{
				if (PS->Team == PrimaryTeam || PS->Team == ETeam::NoTeam)
				{
					PrimaryPlayers.Add(PS);
				}
				else
				{
					SecondaryPlayers.Add(PS);
				}
			}
			Algo::Sort(PrimaryPlayers, TeamMatchSort);
			Algo::Sort(SecondaryPlayers, TeamMatchSort);

			PopulateContainer(Team1ScoreBoardContainer, PrimaryPlayers, LocalBasePlayerState, Mode);
			PopulateContainer(Team2ScoreBoardContainer, SecondaryPlayers, LocalBasePlayerState, Mode);
			Team2ScoreBoardContainer->SetVisibility(SecondaryPlayers.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		}
	}

	// 平滑帧率（复用全局 FrameBudgetSubsystem）
	if (const UFrameBudgetSubsystem* FrameBudget = GetWorld()->GetSubsystem<UFrameBudgetSubsystem>())
	{
		const int32 FPSValue = FrameBudget->GetSmoothedFPS();
		if (CachedFPS != FPSValue)
		{
			CachedFPS = FPSValue;
			FPS->SetText(FText::FromString(FString::Printf(TEXT("%d"), FPSValue)));
		}
	}
}
