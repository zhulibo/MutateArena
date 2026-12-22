#include "Lobby.h"

#include "CommonTextBlock.h"
#include "MutateArena/PlayerControllers/MenuController.h"
#include "MutateArena/UI/Common/CommonButton.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "PlayerLineButton.h"
#include "CommonHierarchicalScrollBox.h"
#include "TimerManager.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/GameModes/Data/GameModeType.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/UI/Common/CommonComboBox.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "MutateArena/UI/TextChat/TextChat.h"
#include "MutateArena/Utils/LibraryNotify.h"
#include "Components/EditableTextBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Internationalization/StringTable.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/UI/Common/ComboBoxItem.h"
#include "MutateArena/UI/Common/CommonComboBox2.h"

#define LOCTEXT_NAMESPACE "ULobby"

void ULobby::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	ServerNameEditableTextBox->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::OnServerNameCommitted);
	
	ModeComboBox->OnGenerateItemWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	ModeComboBox->OnGenerateContentWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	MapComboBox->OnGenerateItemWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	MapComboBox->OnGenerateContentWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	MatchRoundComboBox->OnGenerateItemWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	MatchRoundComboBox->OnGenerateContentWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	MatchTimeComboBox->OnGenerateItemWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);
	MatchTimeComboBox->OnGenerateContentWidget.BindDynamic(this, &ThisClass::GenerateComboBoxWidget);

	ModeComboBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnModeComboBoxChanged);
	MapComboBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnMapComboBoxChanged);
	MatchRoundComboBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnMatchRoundComboBoxChanged);
	MatchTimeComboBox->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnMatchTimeComboBoxChanged);

	SwitchTeamButton->OnClicked().AddUObject(this, &ThisClass::OnSwitchTeamButtonClicked);

	ReadyButton->OnClicked().AddUObject(this, &ThisClass::OnReadyButtonClicked);
	ReadyButton->ButtonText->SetText(LOCTEXT("Ready", "Ready"));
	JoinServerButton->OnClicked().AddUObject(this, &ThisClass::OnJoinServerButtonClicked);
	StartServerButton->OnClicked().AddUObject(this, &ThisClass::OnStartServerButtonClicked);
	BackButton->OnClicked().AddUObject(this, &ThisClass::OnBackButtonClicked);

	EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>();
	if (EOSSubsystem)
	{
		EOSSubsystem->OnLobbyMemberJoined.AddUObject(this, &ThisClass::OnLobbyMemberJoined);
		EOSSubsystem->OnLobbyMemberLeft.AddUObject(this, &ThisClass::OnLobbyMemberLeft);
		EOSSubsystem->OnLobbyLeaderChanged.AddUObject(this, &ThisClass::OnLobbyLeaderChanged);
		EOSSubsystem->OnModifyLobbyAttrComplete.AddUObject(this, &ThisClass::OnModifyLobbyAttrComplete);
		EOSSubsystem->OnLobbyAttrChanged.AddUObject(this, &ThisClass::OnLobbyAttrChanged);
		EOSSubsystem->OnModifyLobbyMemberAttrComplete.AddUObject(this, &ThisClass::OnModifyLobbyMemberAttrComplete);
		EOSSubsystem->OnLobbyMemberAttrChanged.AddUObject(this, &ThisClass::OnLobbyMemberAttrChanged);
		EOSSubsystem->OnLobbyLeft.AddUObject(this, &ThisClass::OnLobbyLeft);
		EOSSubsystem->OnLeaveLobbyComplete.AddUObject(this, &ThisClass::OnLeaveLobbyComplete);
	}

	if (GEngine) {
		GEngine->TravelFailureEvent.AddUObject(this, &ThisClass::OnTravelFailure);
	}

	if (UISubsystem == nullptr) UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer());
	if (UISubsystem)
	{
		UISubsystem->OnObfuscateSettingChanged.AddUObject(this, &ThisClass::OnObfuscateSettingChanged);
	}
}

UWidget* ULobby::NativeGetDesiredFocusTarget() const
{
	if (EOSSubsystem)
	{
		if (EOSSubsystem->IsLobbyHost())
		{
			return StartServerButton;
		}
		else
		{
			if (EOSSubsystem->GetLobbyStatus() != 0)
			{
				return JoinServerButton;
			}
			else
			{
				return ReadyButton;
			}
		}
	}
	
	return SwitchTeamButton;
}

void ULobby::NativeConstruct()
{
	Super::NativeConstruct();

	TextChat->ResetChat();

	SetUIAttr();
	SetUIButtonState();
	UpdatePlayerList();

	bIsActioning = false;
	bIsExitingLobby = false;
}

void ULobby::NativeDestruct()
{
	if (UISubsystem)
	{
		UISubsystem->OnObfuscateSettingChanged.RemoveAll(this);
	}

	Super::NativeDestruct();
}

void ULobby::OnObfuscateSettingChanged()
{
	if (EOSSubsystem)
	{
		const FString DisplayServerName = ULibraryCommon::ObfuscateServerName(EOSSubsystem->GetLobbyServerName(), this);
		ServerNameEditableTextBox->SetText(FText::FromString(DisplayServerName));
		LastServerName = FText::FromString(DisplayServerName);
	}

	UpdatePlayerList();
}

// 设置大厅属性
void ULobby::SetUIAttr()
{
	if (EOSSubsystem == nullptr) return;
	
	FString ServerName = ULibraryCommon::ObfuscateServerName(EOSSubsystem->GetLobbyServerName(), this);
	ServerNameEditableTextBox->SetText(FText::FromString(ServerName));
	LastServerName = FText::FromString(ServerName);

	ModeComboBox->ClearOptions();
	const UEnum* ModeEnum = StaticEnum<EGameMode2>();
	for (int32 i = 0; i < static_cast<int32>(EGameMode2::None); ++i)
	{
		FName EnumKey = FName(*ModeEnum->GetNameStringByIndex(i));
		ModeComboBox->AddOption(EnumKey);
	}
	ModeComboBox->SetSelectedOption(FName(*EOSSubsystem->GetLobbyModeName()));

	GetWorld()->GetTimerManager().SetTimerForNextTick([this]() {
		MapComboBox->SetSelectedOption(FName(*EOSSubsystem->GetLobbyMapName()));
	});
	
	MatchRoundComboBox->ClearOptions();
	MatchRoundComboBox->AddOption(FName(FString::FromInt(6)));
	MatchRoundComboBox->AddOption(FName(FString::FromInt(9)));
	MatchRoundComboBox->AddOption(FName(FString::FromInt(GameModes::DefaultMatchRound)));
	MatchRoundComboBox->AddOption(FName(FString::FromInt(15)));
	MatchRoundComboBox->AddOption(FName(FString::FromInt(18)));
	UE_LOG(LogTemp, Warning, TEXT("MatchRound: %lld"), EOSSubsystem->GetLobbyMatchRound()); 
	MatchRoundComboBox->SetSelectedOption(FName(FString::FromInt(EOSSubsystem->GetLobbyMatchRound())));
	
	MatchTimeComboBox->ClearOptions();
	MatchTimeComboBox->AddOption(FName(FString::FromInt(6)));
	MatchTimeComboBox->AddOption(FName(FString::FromInt(8)));
	MatchTimeComboBox->AddOption(FName(FString::FromInt(GameModes::DefaultMatchTime)));
	MatchTimeComboBox->AddOption(FName(FString::FromInt(15)));
	MatchTimeComboBox->AddOption(FName(FString::FromInt(25)));
	UE_LOG(LogTemp, Warning, TEXT("GetLobbyMatchTime: %lld"), EOSSubsystem->GetLobbyMatchTime()); 
	
	MatchTimeComboBox->SetSelectedOption(FName(FString::FromInt(EOSSubsystem->GetLobbyMatchTime())));
}

// 设置按钮状态
void ULobby::SetUIButtonState()
{
	if (EOSSubsystem == nullptr) return;

	UE_LOG(LogTemp, Warning, TEXT("SetUIButton"));
	if (EOSSubsystem->IsLobbyHost())
	{
		ServerNameEditableTextBox->SetIsReadOnly(false);
		ModeComboBox->SetIsEnabled(true);
		MapComboBox->SetIsEnabled(true);
		MatchRoundComboBox->SetIsEnabled(true);
		MatchTimeComboBox->SetIsEnabled(true);

		StartServerButton->SetIsEnabled(true);
		// 如果之前不是房主且焦点在准备或加入按钮上，变成房主后把焦点放在开始按钮上（准备和加入按钮会被禁用）
		if (ReadyButton->HasFocusedDescendants() || JoinServerButton->HasFocusedDescendants())
		{
			StartServerButton->SetFocus();
		}

		ReadyButton->SetIsEnabled(false);
		JoinServerButton->SetIsEnabled(false);
	}
	else
	{
		ServerNameEditableTextBox->SetIsReadOnly(true);
		ModeComboBox->SetIsEnabled(false);
		MapComboBox->SetIsEnabled(false);
		MatchRoundComboBox->SetIsEnabled(false);
		MatchTimeComboBox->SetIsEnabled(false);

		JoinServerButton->SetIsEnabled(EOSSubsystem->GetLobbyStatus() != 0);
		ReadyButton->SetIsEnabled(EOSSubsystem->GetLobbyStatus() == 0);
		// 如果之前焦点在操作区
		if (ReadyButton->HasFocusedDescendants() || JoinServerButton->HasFocusedDescendants() || StartServerButton->HasFocusedDescendants())
		{
			if (EOSSubsystem->GetLobbyStatus() == 0)
			{
				ReadyButton->SetFocus();
			}
			else
			{
				JoinServerButton->SetFocus();
			}
		}

		StartServerButton->SetIsEnabled(false);
	}
}

// 更新玩家列表
void ULobby::UpdatePlayerList()
{
	if (PlayerLineButtonClass == nullptr || Team1Container == nullptr || Team2Container == nullptr
		|| EOSSubsystem == nullptr || EOSSubsystem->CurLobby == nullptr
		|| GetWorld()->bIsTearingDown) return;

	// 记录焦点所在位置
	UCommonHierarchicalScrollBox* Container = nullptr;
	int32 FocusWidgetIndex = 0;
	if (Team1Container->HasFocusedDescendants())
	{
		Container = Team1Container;
		FocusWidgetIndex = GetFocusedPlayerIndex(Container);
	}
	else if (Team2Container->HasFocusedDescendants())
	{
		Container = Team2Container;
		FocusWidgetIndex = GetFocusedPlayerIndex(Container);
	}

	// 清空玩家列表
	Team1Container->ClearChildren();
	Team2Container->ClearChildren();

	// 重新生成玩家列表
	for (auto& Member : EOSSubsystem->CurLobby->Members)
	{
		UPlayerLineButton* PlayerLineButton = CreateWidget<UPlayerLineButton>(this, PlayerLineButtonClass);
		if (PlayerLineButton == nullptr) continue;

		PlayerLineButton->Member = Member.Value;

		FString PlayerName = EOSSubsystem->GetMemberName(Member.Value);
		PlayerLineButton->PlayerName->SetText(FText::FromString(ULibraryCommon::ObfuscateName(PlayerName, this)));

		FText Status;
		if (EOSSubsystem->IsLobbyHost(PlayerLineButton->Member))
		{
			Status = LOCTEXT("Host", "Host");
		}
		else
		{
			if (EOSSubsystem->GetMemberReady(Member.Value))
			{
				if (EOSSubsystem->GetLobbyStatus() != 0) // 加入游戏时已自动设为准备状态
				{
					Status = LOCTEXT("Playing", "Playing");
				}
				else
				{
					Status = LOCTEXT("Ready", "Ready");
				}
			}
			else
			{
				Status = FText::FromString("");
			}
		}
		PlayerLineButton->Status->SetText(Status);

		if (EOSSubsystem->GetMemberTeam(Member.Value) == ETeam::Team1)
		{
			Team1Container->AddChild(PlayerLineButton);
		}
		else
		{
			Team2Container->AddChild(PlayerLineButton);
		}
	}

	// 重新设置焦点位置
	if (Container && FocusWidgetIndex != 0)
	{
		int32 MaxIndex = Container->GetChildrenCount() - 1;
		if (FocusWidgetIndex > MaxIndex)
		{
			FocusWidgetIndex = MaxIndex;
		}

		if (UWidget* FocusWidget = Container->GetChildAt(FocusWidgetIndex))
		{
			FocusWidget->SetFocus();
		}
		else
		{
			NativeGetDesiredFocusTarget()->SetFocus();
		}
	}
}

int32 ULobby::GetFocusedPlayerIndex(UCommonHierarchicalScrollBox* Container)
{
	for (int i = 0; i < Container->GetChildrenCount(); ++i)
	{
		if (UWidget* FocusWidget = Container->GetChildAt(i))
		{
			if (FocusWidget->HasFocusedDescendants())
			{
				return i;
			}
		}
	}

	return 0;
}

void ULobby::InitMapComboBox()
{
	MapComboBox->ClearOptions();

	if (ModeComboBox->GetSelectedOption() == GameModes::Mutation)
	{
		const UEnum* MapEnum = StaticEnum<EMutationMap>();
		for (int32 i = 0; i < static_cast<int32>(EMutationMap::None); ++i)
		{
			MapComboBox->AddOption(FName(MapEnum->GetNameStringByIndex(i)));
		}

		if (UPanelWidget* ParentWidget = MatchRoundComboBox->GetParent())
		{
			ParentWidget->SetVisibility(ESlateVisibility::Visible);
		}
		if (UPanelWidget* ParentWidget = MatchTimeComboBox->GetParent())
		{
			ParentWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	else if (ModeComboBox->GetSelectedOption() == GameModes::Melee)
	{
		const UEnum* MapEnum = StaticEnum<EMeleeMap>();
		for (int32 i = 0; i < static_cast<int32>(EMeleeMap::None); ++i)
		{
			MapComboBox->AddOption(FName(MapEnum->GetNameStringByIndex(i)));
		}
		
		if (UPanelWidget* ParentWidget = MatchRoundComboBox->GetParent())
		{
			ParentWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (UPanelWidget* ParentWidget = MatchTimeComboBox->GetParent())
		{
			ParentWidget->SetVisibility(ESlateVisibility::Visible);
		}
	}
	else if (ModeComboBox->GetSelectedOption() == GameModes::TeamDeadMatch)
	{
		const UEnum* MapEnum = StaticEnum<ETeamDeadMatchMap>();
		for (int32 i = 0; i < static_cast<int32>(ETeamDeadMatchMap::None); ++i)
		{
			MapComboBox->AddOption(FName(MapEnum->GetNameStringByIndex(i)));
		}
		
		if (UPanelWidget* ParentWidget = MatchRoundComboBox->GetParent())
		{
			ParentWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (UPanelWidget* ParentWidget = MatchTimeComboBox->GetParent())
		{
			ParentWidget->SetVisibility(ESlateVisibility::Visible);
		}
	}
}

// 成员加入大厅事件
void ULobby::OnLobbyMemberJoined(const FLobbyMemberJoined& LobbyMemberJoined)
{
	UpdatePlayerList();

	if (EOSSubsystem)
	{
		TextChat->ShowMsg(
			EMsgType::Join,
			EOSSubsystem->GetMemberTeam(LobbyMemberJoined.Member), 
			EOSSubsystem->GetMemberName(LobbyMemberJoined.Member)
		);
	}
}

void ULobby::OnServerNameCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (Text.ToString() == LastServerName.ToString()) return;

	LastServerName = Text;

	if (EOSSubsystem && EOSSubsystem->IsLobbyHost())
	{
		EOSSubsystem->ModifyLobbyAttr(TMap<FSchemaAttributeId, FSchemaVariant>{
			{ LobbyAttrs::ServerName, Text.ToString() },
		});
	}
}

void ULobby::OnModeComboBoxChanged(FName SelectedItem, ESelectInfo::Type SelectionType)
{
	UE_LOG(LogTemp, Warning, TEXT("OnModeComboBoxChanged, %s"), *SelectedItem.ToString());

	InitMapComboBox();

	if (EOSSubsystem && EOSSubsystem->IsLobbyHost())
	{
		// 代码修改Mode，由赋值处处理
		if (SelectionType != ESelectInfo::Direct)
		{
			FName FirstMapName;
			if (SelectedItem == GameModes::Mutation)
			{
				FirstMapName = FName(StaticEnum<EMutationMap>()->GetNameStringByIndex(0));
			}
			else if (SelectedItem == GameModes::Melee)
			{
				FirstMapName = FName(StaticEnum<EMeleeMap>()->GetNameStringByIndex(0));
			}
			else if (SelectedItem == GameModes::TeamDeadMatch)
			{
				FirstMapName = FName(StaticEnum<ETeamDeadMatchMap>()->GetNameStringByIndex(0));
			}

			// 将焦点设置到获取到的第一项上
			if (!FirstMapName.IsNone())
			{
				MapComboBox->SetSelectedOption(FirstMapName);
			}
		}
	}
}

void ULobby::OnMapComboBoxChanged(FName SelectedItem, ESelectInfo::Type SelectionType)
{
	UE_LOG(LogTemp, Warning, TEXT("OnMapComboBoxChanged, %s"), *SelectedItem.ToString());
	// InitMapComboBox引起OnMapComboBoxChanged时，SelectedItem为空
	if (SelectedItem.IsNone()) return;

	if (EOSSubsystem && EOSSubsystem->IsLobbyHost())
	{
		TMap<FSchemaAttributeId, FSchemaVariant> UpdatedAttributes;
		if (ModeComboBox->GetSelectedOption() != EOSSubsystem->GetLobbyModeName())
		{
			UpdatedAttributes.Add(LobbyAttrs::ModeName, ModeComboBox->GetSelectedOption().ToString());
		}
		if (SelectedItem != EOSSubsystem->GetLobbyMapName())
		{
			UpdatedAttributes.Add(LobbyAttrs::MapName, SelectedItem.ToString());
		}
		if (UpdatedAttributes.Num() > 0)
		{
			// TODO UpdatedAttributes中模式在前地图在后，但OnLobbyAttrChanged中返回的数据却是反向的
			EOSSubsystem->ModifyLobbyAttr(UpdatedAttributes);
		}
	}
}

void ULobby::OnMatchRoundComboBoxChanged(FName SelectedItem, ESelectInfo::Type SelectionType)
{
	UE_LOG(LogTemp, Warning, TEXT("OnMatchRoundComboBoxChanged, %s"), *SelectedItem.ToString());

	if (SelectedItem.IsNone()) return;

	if (EOSSubsystem && EOSSubsystem->IsLobbyHost())
	{
		TMap<FSchemaAttributeId, FSchemaVariant> UpdatedAttributes;
		int64 MatchRound = FCString::Atoi(*SelectedItem.ToString());
		UpdatedAttributes.Add(LobbyAttrs::MatchRound, MatchRound);
		EOSSubsystem->ModifyLobbyAttr(UpdatedAttributes);
	}
}

void ULobby::OnMatchTimeComboBoxChanged(FName SelectedItem, ESelectInfo::Type SelectionType)
{
	UE_LOG(LogTemp, Warning, TEXT("OnMatchTimeComboBoxChanged, %s"), *SelectedItem.ToString());

	if (SelectedItem.IsNone()) return;

	if (EOSSubsystem && EOSSubsystem->IsLobbyHost())
	{
		TMap<FSchemaAttributeId, FSchemaVariant> UpdatedAttributes;
		int64 MatchTime = FCString::Atoi(*SelectedItem.ToString());
		UpdatedAttributes.Add(LobbyAttrs::MatchTime, MatchTime);
		EOSSubsystem->ModifyLobbyAttr(UpdatedAttributes);
	}
}

UWidget* ULobby::GenerateComboBoxWidget(FName ItemName)
{
	UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr || AssetSubsystem->CommonAsset == nullptr) return nullptr;
	
	UComboBoxItem* ItemWidget = CreateWidget<UComboBoxItem>(this, AssetSubsystem->CommonAsset->ComboBoxItemClass);
	if (!ItemWidget) return nullptr;
	
	FText DisplayText;
	FString ItemString = ItemName.ToString();

	// 优先判断是否为纯数字
	if (ItemString.IsNumeric())
	{
		DisplayText = FText::FromString(ItemString);
	}
	else
	{
		// 非数字时，走翻译表逻辑
		if (AssetSubsystem->CommonAsset->ST_Common)
		{
			FText TableText = FText::FromStringTable(AssetSubsystem->CommonAsset->ST_Common->GetStringTableId(), ItemString);
			if (!TableText.IsEmpty())
			{
				DisplayText = TableText;
			}
			else
			{
				DisplayText = FText::FromName(ItemName);
			}
		}
		else
		{
			DisplayText = FText::FromName(ItemName);
		}
	}

	ItemWidget->ItemText->SetText(DisplayText);

	return ItemWidget;
}

// 修改大厅属性完成事件
void ULobby::OnModifyLobbyAttrComplete(bool bWasSuccessful)
{
	if (bWasSuccessful)
	{
	}
	else
	{
		NOTIFY(this, Colors::Red, LOCTEXT("ModifyServerAttrFailed", "Modify server attributes failed"));
	}
}

// 大厅属性改变事件
void ULobby::OnLobbyAttrChanged(const FLobbyAttributesChanged& LobbyAttributesChanged)
{
	FString PlayerName = FString();
	ETeam PlayerTeam = ETeam::NoTeam;
	if (EOSSubsystem)
	{
		PlayerName = EOSSubsystem->GetMemberName(EOSSubsystem->GetLobbyHost());
		PlayerTeam = EOSSubsystem->GetMemberTeam(EOSSubsystem->GetLobbyHost());
	}

	for (auto& ChangedAttribute : LobbyAttributesChanged.ChangedAttributes)
	{
		if (ChangedAttribute.Key == LobbyAttrs::ServerName)
		{
			const FString RawServerName = ChangedAttribute.Value.Value.GetString();
			const FString DisplayServerName = ULibraryCommon::ObfuscateServerName(RawServerName, this);
			ServerNameEditableTextBox->SetText(FText::FromString(DisplayServerName));
			LastServerName = FText::FromString(DisplayServerName);

			TextChat->ShowMsg(EMsgType::ServerNameChange, PlayerTeam, PlayerName, RawServerName);
		}
		else if (ChangedAttribute.Key == LobbyAttrs::ModeName)
		{
			FString ModeName = ChangedAttribute.Value.Value.GetString();
			ModeComboBox->SetSelectedOption(FName(ModeName));

			TextChat->ShowMsg(EMsgType::ModeNameChange, PlayerTeam, PlayerName, ULibraryCommon::GetLocalizedCommonText(this, ModeName).ToString());
		}
		else if (ChangedAttribute.Key == LobbyAttrs::MapName)
		{
			// mode和map同时改变时，等待InitMapComboBox
			FString MapName = ChangedAttribute.Value.Value.GetString();
			GetWorld()->GetTimerManager().SetTimerForNextTick([this, MapName]() {
				MapComboBox->SetSelectedOption(FName(MapName));
			});
			
			TextChat->ShowMsg(EMsgType::MapNameChange, PlayerTeam, PlayerName, ULibraryCommon::GetLocalizedCommonText(this, MapName).ToString());
		}
		else if (ChangedAttribute.Key == LobbyAttrs::MatchRound)
		{
			FString MatchRound = FString::FromInt(ChangedAttribute.Value.Value.GetInt64());
			GetWorld()->GetTimerManager().SetTimerForNextTick([this, MatchRound]() {
				MatchRoundComboBox->SetSelectedOption(FName(MatchRound));
			});

			TextChat->ShowMsg(EMsgType::MatchRoundChange, PlayerTeam, PlayerName, MatchRound);
		}
		else if (ChangedAttribute.Key == LobbyAttrs::MatchTime)
		{
			FString MatchTime = FString::FromInt(ChangedAttribute.Value.Value.GetInt64());
			GetWorld()->GetTimerManager().SetTimerForNextTick([this, MatchTime]() {
				MatchTimeComboBox->SetSelectedOption(FName(MatchTime));
			});

			TextChat->ShowMsg(EMsgType::MatchTimeChange, PlayerTeam, PlayerName, MatchTime);
		}
		else if (ChangedAttribute.Key == LobbyAttrs::Status)
		{
			if (EOSSubsystem && EOSSubsystem->GetLobbyStatus() == 0)
			{
				SetUIButtonState();
			}

			if (EOSSubsystem && EOSSubsystem->GetLobbyStatus() == 1)
			{
				TextChat->ShowMsg(EMsgType::Start, PlayerTeam, PlayerName);

				// 如果玩家处于准备状态，则加入游戏
				if (EOSSubsystem->GetMemberReady(EOSSubsystem->GetLocalMember()))
				{
					OnJoinServerButtonClicked();
				}
				else
				{
					SetUIButtonState();
				}
			}
		}
	}
}

void ULobby::OnSwitchTeamButtonClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("OnSwitchTeamButtonClicked ------------------------------------------"));
	if (EOSSubsystem == nullptr || EOSSubsystem->CurLobby == nullptr) return;
	
	for (auto& Member : EOSSubsystem->CurLobby->Members)
	{
		if (EOSSubsystem->IsLocalMember(Member.Value))
		{
			int64 Team = EOSSubsystem->GetMemberTeam(Member.Value) == ETeam::Team1 ? 2 : 1;
			EOSSubsystem->ModifyLobbyMemberAttr(TMap<FSchemaAttributeId, FSchemaVariant>{
				{ LobbyAttrs::MemberTeam, Team }
			});
			break;
		}
	}
}

void ULobby::OnReadyButtonClicked()
{
	if (EOSSubsystem == nullptr || EOSSubsystem->CurLobby == nullptr) return;

	for (auto& Member : EOSSubsystem->CurLobby->Members)
	{
		if (EOSSubsystem->IsLocalMember(Member.Value))
		{
			EOSSubsystem->ModifyLobbyMemberAttr(TMap<FSchemaAttributeId, FSchemaVariant>{
				{ LobbyAttrs::MemberReady, !EOSSubsystem->GetMemberReady(Member.Value)}
			});

			ReadyButton->ButtonText->SetText(EOSSubsystem->GetMemberReady(Member.Value) ? LOCTEXT("Ready", "Ready") : LOCTEXT("CancelReady", "Cancel Ready"));
			break;
		}
	}
}

// 修改大厅成员属性完成事件
void ULobby::OnModifyLobbyMemberAttrComplete(bool bWasSuccessful)
{
	if (bWasSuccessful)
	{
	}
	else
	{
		// TODO 待 UEOSSubsystem::ChangeLobbyMemberTickNum 删除后取消注释
		// NOTIFY(this, Colors::Red, LOCTEXT("ModifyPlayerAttrFailed", "Modify player attribute failed"));
	}
}

// 大厅成员属性改变事件
void ULobby::OnLobbyMemberAttrChanged(const FLobbyMemberAttributesChanged& LobbyMemberAttributesChanged)
{
	if (auto ChangedAttribute = LobbyMemberAttributesChanged.ChangedAttributes.Find(LobbyAttrs::MemberMsg))
	{
		FString RawMsg = ChangedAttribute->Value.GetString();
		FString SeqStr, Body;
		FString DisplayMsg = RawMsg.Split(TEXT(":"), &SeqStr, &Body) ? Body : RawMsg;
		if (!DisplayMsg.IsEmpty() && EOSSubsystem)
		{
			TextChat->ShowMsg(
				EMsgType::Msg,
				EOSSubsystem->GetMemberTeam(LobbyMemberAttributesChanged.Member),
				EOSSubsystem->GetMemberName(LobbyMemberAttributesChanged.Member),
				DisplayMsg
			);
		}
	}

	bool bNeedUpdatePlayerList = false;
	for (const auto& Pair : LobbyMemberAttributesChanged.ChangedAttributes)
	{
		if (Pair.Key != LobbyAttrs::MemberMsg && Pair.Key != LobbyAttrs::MemberTickNum)
		{
			bNeedUpdatePlayerList = true;
			break;
		}
	}
	if (bNeedUpdatePlayerList)
	{
		UpdatePlayerList();
	}
}

void ULobby::OnStartServerButtonClicked()
{
	if (!CanStartServer()) return;

	if (bIsActioning) return;
	bIsActioning = true;
	
	if (EOSSubsystem && EOSSubsystem->IsLobbyHost())
	{
		EOSSubsystem->ModifyLobbyAttr(TMap<FSchemaAttributeId, FSchemaVariant>{
			{LobbyAttrs::Status, static_cast<int64>(1)},
		});
	}
	
	FString ModeName = EOSSubsystem->GetLobbyModeName();
	if (ModeName == FString("TeamDeadMatch")) ModeName = FString("TDM");
	FString MapName = EOSSubsystem->GetLobbyMapName();
	
	FString MapPath = "/Game/Maps/" + ModeName + "_" + MapName + "/" + MapName + "?listen";

	UE_LOG(LogTemp, Warning, TEXT("ServerTravel ------------------------------------------"));
	GetWorld()->ServerTravel(MapPath, ETravelType::TRAVEL_Absolute);
}

bool ULobby::CanStartServer()
{
	if (EOSSubsystem == nullptr || !EOSSubsystem->IsLobbyHost() || EOSSubsystem->CurLobby == nullptr) return false;

	if (MapComboBox->GetSelectedOption().IsNone())
	{
		NOTIFY(this, Colors::Yellow, LOCTEXT("NeedSelectMap", "Please select map"));
		return false;
	}

	if (ModeComboBox->GetSelectedOption() == GameModes::Mutation)
	{
		int32 ReadyPlayerNum = 0;
		for (auto& Member : EOSSubsystem->CurLobby->Members)
		{
			if (EOSSubsystem->GetMemberReady(Member.Value) && !EOSSubsystem->IsLobbyHost(Member.Value))
			{
				++ReadyPlayerNum;
			}
		}
		if (ReadyPlayerNum == 0)
		{
			NOTIFY(this, Colors::Yellow, LOCTEXT("RequirePlayerReady", "Require at least 1 player to be ready"));
			return false;
		}
	}
	else if (ModeComboBox->GetSelectedOption() == GameModes::TeamDeadMatch || ModeComboBox->GetSelectedOption() == GameModes::Melee)
	{
		ETeam HostTeam = EOSSubsystem->GetMemberTeam(EOSSubsystem->GetLobbyHost());
		
		if (HostTeam == ETeam::NoTeam)
		{
			NOTIFY(this, Colors::Yellow, LOCTEXT("HostTeamNotFound", "Host's team was not found"));
			return false;
		}

		bool bAnotherTeamHasPlayerReady = false;
		for (auto& Member : EOSSubsystem->CurLobby->Members)
		{
			if (EOSSubsystem->GetMemberTeam(Member.Value) != HostTeam && EOSSubsystem->GetMemberReady(Member.Value))
			{
				bAnotherTeamHasPlayerReady = true;
				break;
			}
		}

		if (!bAnotherTeamHasPlayerReady)
		{
			NOTIFY(this, Colors::Yellow, FText::Format(LOCTEXT("RequirePlayerReadyInTeam", "Require at least 1 player to be ready in team {0}"), FText::AsNumber(HostTeam == ETeam::Team1 ? 1 : 2)));
			return false;
		}
	}

	return true;
}

void ULobby::OnJoinServerButtonClicked()
{
	if (EOSSubsystem == nullptr || EOSSubsystem->IsLobbyHost() || EOSSubsystem->GetLobbyStatus() < 0) return;
	if (bIsActioning) return;
	
	// 如果未准备，把状态置为已准备。
	if (!EOSSubsystem->GetMemberReady(EOSSubsystem->GetLocalMember()))
	{
		OnReadyButtonClicked();
	}

	if (MenuController == nullptr) MenuController = Cast<AMenuController>(GetOwningPlayer());
	if (MenuController)
	{
		bIsActioning = true;
		
		FString Url;
		EOSSubsystem->GetResolvedConnectString(Url);
		UE_LOG(LogTemp, Warning, TEXT("ClientTravel ------------------------------------------"));
		MenuController->ClientTravel(Url, ETravelType::TRAVEL_Absolute);
	}
}

// 大厅房主改变事件
void ULobby::OnLobbyLeaderChanged(const FLobbyLeaderChanged& LobbyLeaderChanged)
{
	UE_LOG(LogTemp, Warning, TEXT("OnLobbyLeaderChanged"));
	SetUIButtonState();
	
	UpdatePlayerList();
	
	if (EOSSubsystem)
	{
		TextChat->ShowMsg(
			EMsgType::HostChange,
			EOSSubsystem->GetMemberTeam(LobbyLeaderChanged.Leader),
			EOSSubsystem->GetMemberName(LobbyLeaderChanged.Leader)
		);
	}
}

// 离开大厅
void ULobby::OnBackButtonClicked()
{
	if (EOSSubsystem)
	{
		bIsExitingLobby = true;

		EOSSubsystem->LeaveLobby();
	}
}

// 离开大厅完成事件
void ULobby::OnLeaveLobbyComplete(bool bWasSuccessful)
{
	if (bWasSuccessful)
	{
	}
	else
	{
		NOTIFY(this, Colors::Red, LOCTEXT("LeaveServerFailed", "Leave server failed"));
	}
}

// 成员离开大厅事件
void ULobby::OnLobbyMemberLeft(const FLobbyMemberLeft& LobbyMemberLeft)
{
	UpdatePlayerList();

	if (EOSSubsystem)
	{
		EMsgType MsgType = EMsgType::Left;
		switch (LobbyMemberLeft.Reason)
		{
		case ELobbyMemberLeaveReason::Left:
			MsgType = EMsgType::Left;
			break;
		case ELobbyMemberLeaveReason::Kicked:
			MsgType = EMsgType::Kicked;
			break;
		case ELobbyMemberLeaveReason::Disconnected:
			MsgType = EMsgType::Disconnected;
			break;
		case ELobbyMemberLeaveReason::Closed:
			MsgType = EMsgType::Closed;
			break;
		}
		TextChat->ShowMsg(
			MsgType,
			EOSSubsystem->GetMemberTeam(LobbyMemberLeft.Member),
			EOSSubsystem->GetMemberName(LobbyMemberLeft.Member)
		);
	}
}

// 被踢出大厅事件
void ULobby::OnLobbyLeft(const FLobbyLeft& LobbyLeft)
{
	UE_LOG(LogTemp, Warning, TEXT("OnLobbyLeft"));
	
	if (UISubsystem == nullptr) UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer());
	if (UISubsystem)
	{
		if (auto Layer = UISubsystem->GetLayerStack(TAG_UI_LAYER_SERVER))
		{
			Layer->RemoveWidget(*Layer->GetActiveWidget());
		}
	}
	
	if (!bIsExitingLobby)
	{
		NOTIFY(this, Colors::White, LOCTEXT("GotKicked", "Got kicked"));
	}
}

void ULobby::OnTravelFailure(UWorld* World, ETravelFailure::Type Arg, const FString& String)
{
	bIsActioning = false;

	FString Msg = StaticEnum<ETravelFailure::Type>()->GetNameStringByValue(static_cast<int64>(Arg));
	
	NOTIFY(this, Colors::Red, FText::Format(LOCTEXT("TravelFailure", "Travel failed: Type {0} Error {1}"), FText::FromString(Msg), FText::FromString(String)));
}

#undef LOCTEXT_NAMESPACE
