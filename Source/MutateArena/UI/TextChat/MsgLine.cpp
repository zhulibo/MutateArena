#include "MsgLine.h"

#include "CommonTextBlock.h"
#include "Engine/GameInstance.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

// 保持与现有本地化归档（Content/Localization/Game）一致的命名空间
#define LOCTEXT_NAMESPACE "UTextChat"

void UMsgLine::SetMessage(const FChatMessage& InMessage, ETeam LocalTeam)
{
	MessageData = InMessage;
	MsgTime->SetText(FText::FromString(MessageData.FormattedTime));
	RefreshContent(LocalTeam);
}

void UMsgLine::RefreshContent(ETeam LocalTeam)
{
	const ETeam Team = MessageData.SenderTeam;

	FLinearColor HeaderColor = Colors::White;
	if (LocalTeam != ETeam::NoTeam && Team != ETeam::NoTeam)
	{
		HeaderColor = (LocalTeam == Team) ? Colors::Blue : Colors::Red;
	}

	FText DisplayName = FText::FromString(ULibraryCommon::ObfuscateName(MessageData.SenderName, this));
	if (MessageData.MsgType == EMsgType::Msg && MessageData.Channel == EChatChannel::Team)
	{
		DisplayName = FText::Format(LOCTEXT("TeamPrefix", "[Team] {0}"), DisplayName);
	}

	PlayerName->SetText(DisplayName);
	PlayerName->SetColorAndOpacity(HeaderColor);
	MsgTime->SetColorAndOpacity(HeaderColor);

	switch (MessageData.MsgType)
	{
	case EMsgType::Msg:
		Msg->SetText(FText::FromString(ULibraryCommon::ObfuscateTextChat(MessageData.RawMsg, this)));
		Msg->SetColorAndOpacity(Colors::White);
		break;
	case EMsgType::Radio:
	{
		// 无线电仅在网络上传输索引，由接收端按各自语言查表本地化
		FText RadioText = FText::FromString(MessageData.RawMsg);
		if (MessageData.RawMsg.IsNumeric())
		{
			const int32 RadioIndex = FCString::Atoi(*MessageData.RawMsg);
			if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
			{
				if (AssetSubsystem->CommonAsset && AssetSubsystem->CommonAsset->RadioTexts.IsValidIndex(RadioIndex))
				{
					RadioText = ULibraryCommon::GetLocalizedCommonText(this, AssetSubsystem->CommonAsset->RadioTexts[RadioIndex]);
				}
			}
		}
		Msg->SetText(RadioText);
		Msg->SetColorAndOpacity(HeaderColor);
		break;
	}
	case EMsgType::Join:
		Msg->SetText(LOCTEXT("Joined", "Joined"));
		Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Left:
		Msg->SetText(LOCTEXT("Left", "Left"));
		Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Kicked:
		Msg->SetText(LOCTEXT("Kicked", "Kicked"));
		Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Disconnected:
		Msg->SetText(LOCTEXT("Disconnected", "Disconnected"));
		Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Closed:
		Msg->SetText(LOCTEXT("Closed", "Closed"));
		Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Start:
		Msg->SetText(LOCTEXT("GameStart", "Game starts"));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::HostChange:
		Msg->SetText(LOCTEXT("BecomeHost", "Becomes the host"));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::ServerNameChange:
		Msg->SetText(FText::Format(LOCTEXT("ServerNameChange", "Server name change to {0}"), FText::FromString(ULibraryCommon::ObfuscateServerName(MessageData.RawMsg, this))));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::ModeNameChange:
		Msg->SetText(FText::Format(LOCTEXT("ModeChange", "Mode change to {0}"), ULibraryCommon::GetLocalizedCommonText(this, MessageData.RawMsg)));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::MapNameChange:
		Msg->SetText(FText::Format(LOCTEXT("MapChange", "Map change to {0}"), ULibraryCommon::GetLocalizedCommonText(this, MessageData.RawMsg)));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::MatchRoundChange:
		Msg->SetText(FText::Format(LOCTEXT("MatchRoundChange", "Match round change to {0}"), FText::FromString(MessageData.RawMsg)));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::MatchTimeChange:
		Msg->SetText(FText::Format(LOCTEXT("MatchTimeChange", "Match time change to {0}"), FText::FromString(MessageData.RawMsg)));
		Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	}
}

#undef LOCTEXT_NAMESPACE
