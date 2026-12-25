#include "Scoreboard.h"
#include "CommonHierarchicalScrollBox.h"
#include "CommonTextBlock.h"
#include "ScoreBoardLine.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameMode.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/MutantCharacter.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/EOSSubsystem.h"
#include "MutateArena/System/FrameBudgetSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

UScoreboard::UScoreboard()
{
	InputConfig = EWidgetInputMode::Game;
}

void UScoreboard::NativeOnActivated()
{
	Super::NativeOnActivated();

	// 显式设为可见且不拦截点击（覆盖蓝图根节点可能残留的 Hidden 默认值）
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// 停用期间玩家可能在设置菜单修改过隐私混淆开关，每次激活递增版本号使姓名缓存失效重算
	++ObfuscateRevision;

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnStreamerModeChanged.AddUObject(this, &ThisClass::OnStreamerModeChanged);
	}

	UpdateServerName();

	// 打开首帧立即同步刷新一次，消除闪烁旧数据或蓝图占位符，随后以 10Hz 周期轮询
	RefreshScoreBoard();
	GetWorld()->GetTimerManager().SetTimer(TimerHandle, this, &ThisClass::RefreshScoreBoard, 0.1f, true);
}

void UScoreboard::NativeOnDeactivated()
{
	StopRefresh();
	SetVisibility(ESlateVisibility::Collapsed);

	Super::NativeOnDeactivated();
}

void UScoreboard::NativeDestruct()
{
	StopRefresh();

	Super::NativeDestruct();
}

void UScoreboard::StopRefresh()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->OnStreamerModeChanged.RemoveAll(this);
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle);
	}
}

void UScoreboard::OnStreamerModeChanged()
{
	++ObfuscateRevision;
	UpdateServerName();
	RefreshScoreBoard();
}

void UScoreboard::UpdateServerName()
{
	if (EOSSubsystem == nullptr) EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>();
	if (EOSSubsystem)
	{
		Server->SetText(FText::FromString(ULibraryCommon::ObfuscateServerName(EOSSubsystem->GetLobbyServerName(), this)));
	}
}

void UScoreboard::ConfigureHeaderColumns(EScoreboardMode Mode)
{
	if (bHeaderConfigured && CachedHeaderMode == Mode) return;

	bHeaderConfigured = true;
	CachedHeaderMode = Mode;

	const bool bIsMutation = (Mode == EScoreboardMode::Mutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Mutant, bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Survive, bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Infect, bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Kill, !bIsMutation);
	ScoreboardUtils::SetColumnWidgetVisibility(Death, !bIsMutation);

	if (bIsMutation)
	{
		Team2ScoreBoardContainer->SetVisibility(ESlateVisibility::Collapsed);
	}
}

FScoreboardRowData UScoreboard::BuildRowData(const ABasePlayerState* PlayerState, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode, bool bMatchInProgress) const
{
	FScoreboardRowData Data;
	Data.RawPlayerName = PlayerState->GetPlayerName();
	Data.ObfuscateRevision = ObfuscateRevision;
	Data.bIsLocalPlayer = (PlayerState == LocalPlayerState);

	// 1. 失活半透明判定（行控件据此降低整行不透明度）：观战玩家、角色已死亡、或对局进行中因死亡销毁角色正等待重生的玩家（热身期无角色不降透明）
	const ABaseCharacter* Char = Cast<ABaseCharacter>(PlayerState->GetPawn());
	Data.bIsInactive = PlayerState->IsSpectator() || (Char ? Char->bIsDead : bMatchInProgress);

	// 突变模式下突变体优先取当前场上真实突变体角色类型（避免菜单预选“下回合生效”提前串名）
	if (Mode == EScoreboardMode::Mutation && PlayerState->Team == ETeam::Team2)
	{
		const AMutantCharacter* MutantChar = Cast<AMutantCharacter>(Char);
		Data.MutantName = MutantChar ? MutantChar->MutantName : PlayerState->MutantName;
	}

	// 2. 提取战斗统计与设备网络信息
	Data.DNA1 = PlayerState->DNA1;
	Data.DNA2 = PlayerState->DNA2;
	Data.Damage = FMath::RoundToInt(PlayerState->Damage);
	Data.Kill = PlayerState->Kill;
	Data.Death = PlayerState->Death;
	Data.Survive = PlayerState->Survive;
	Data.Infect = PlayerState->Infect;
	Data.PlatformName = PlayerState->PlatformName;
	Data.InputType = PlayerState->InputType;
	Data.bIsHost = PlayerState->bIsHost;
	Data.Ping = Data.bIsHost ? 0 : FMath::RoundToInt(PlayerState->GetPingInMilliseconds());

	return Data;
}

void UScoreboard::PopulateContainer(UCommonHierarchicalScrollBox* Container, const TArray<ABasePlayerState*>& Players, const ABasePlayerState* LocalPlayerState, EScoreboardMode Mode, bool bMatchInProgress)
{
	const int32 CurrentPlayerCount = Players.Num();
	const int32 ExistingWidgetCount = Container->GetChildrenCount();

	// 1. 按序复用已有行控件，不足时创建新行，避免高频刷新时反复销毁重建
	for (int32 i = 0; i < CurrentPlayerCount; ++i)
	{
		UScoreBoardLine* LineWidget = nullptr;
		if (i < ExistingWidgetCount)
		{
			LineWidget = CastChecked<UScoreBoardLine>(Container->GetChildAt(i));
		}
		else
		{
			LineWidget = CreateWidget<UScoreBoardLine>(this, ScoreBoardLineClass);
			Container->AddChild(LineWidget);
		}

		LineWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		LineWidget->UpdateRowData(BuildRowData(Players[i], LocalPlayerState, Mode, bMatchInProgress), Mode, AssetSubsystem);
	}

	// 2. 玩家退出或换队导致人数减少时，折叠尾部多余行控件留作后续复用
	for (int32 i = CurrentPlayerCount; i < Container->GetChildrenCount(); ++i)
	{
		Container->GetChildAt(i)->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UScoreboard::RefreshScoreBoard()
{
	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState)
	{
		const EScoreboardMode Mode = BaseGameState->GetScoreboardMode();
		ConfigureHeaderColumns(Mode);

		if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();

		const ABasePlayerState* LocalBasePlayerState = GetOwningPlayerState<ABasePlayerState>();
		const bool bMatchInProgress = (BaseGameState->GetMatchState() == MatchState::InProgress);

		// 遍历 GameState->PlayerArray（而非已分队数组），确保热身期、观战及未分队玩家均能显示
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
			BaseGameState->SortScoreboardPlayers(PlayerStates);
			PopulateContainer(Team1ScoreBoardContainer, PlayerStates, LocalBasePlayerState, Mode, bMatchInProgress);
		}
		else
		{
			// 本地已有阵营则置顶己方队伍，未分队/观战时默认以 Team1 作为第一列表
			const ETeam PrimaryTeam = (LocalBasePlayerState && LocalBasePlayerState->Team != ETeam::NoTeam)
				? LocalBasePlayerState->Team
				: ETeam::Team1;

			// 按阵营分桶（未分队玩家暂归入第一列表，由排序器统一排在有阵营队员末尾）
			TArray<ABasePlayerState*> PrimaryPlayers;
			TArray<ABasePlayerState*> SecondaryPlayers;
			PrimaryPlayers.Reserve(PlayerStates.Num());
			SecondaryPlayers.Reserve(PlayerStates.Num());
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
			BaseGameState->SortScoreboardPlayers(PrimaryPlayers);
			BaseGameState->SortScoreboardPlayers(SecondaryPlayers);

			PopulateContainer(Team1ScoreBoardContainer, PrimaryPlayers, LocalBasePlayerState, Mode, bMatchInProgress);
			PopulateContainer(Team2ScoreBoardContainer, SecondaryPlayers, LocalBasePlayerState, Mode, bMatchInProgress);
			Team2ScoreBoardContainer->SetVisibility(SecondaryPlayers.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		}
	}

	// 刷新平滑帧率（复用全局 FrameBudgetSubsystem）
	if (const UFrameBudgetSubsystem* FrameBudget = GetWorld()->GetSubsystem<UFrameBudgetSubsystem>())
	{
		const int32 FPSValue = FrameBudget->GetSmoothedFPS();
		if (CachedFPS != FPSValue)
		{
			CachedFPS = FPSValue;
			FPS->SetText(FText::AsNumber(FPSValue, &FNumberFormattingOptions::DefaultNoGrouping()));
		}
	}
}
