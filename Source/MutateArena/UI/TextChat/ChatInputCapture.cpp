#include "ChatInputCapture.h"

#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/Overlay.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Input/UIActionBindingHandle.h"
#include "InputCoreTypes.h"
#include "TextChat.h"

class FChatInputPreProcessor : public IInputProcessor
{
public:
	explicit FChatInputPreProcessor(UChatInputCapture* InOwner)
		: Owner(InOwner)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (!Owner.IsValid() || !Owner->IsActivated())
		{
			return false;
		}

		// 点击聊天区域外部时关闭聊天并吞掉本次点击，防止误开枪
		if (!Owner->IsScreenLocationInsideChat(MouseEvent.GetScreenSpacePosition()))
		{
			Owner->DeactivateWidget();
			return true;
		}

		return false;
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (!Owner.IsValid() || !Owner->IsActivated())
		{
			return false;
		}

		// 无论焦点在输入框还是滚动条上，按 ESC 都能稳定关闭聊天
		if (InKeyEvent.GetKey() == EKeys::Escape)
		{
			Owner->DeactivateWidget();
			return true;
		}

		// Tab 切换 全员/队内 频道且不移走输入框焦点
		if (InKeyEvent.GetKey() == EKeys::Tab && !InKeyEvent.IsRepeat())
		{
			Owner->ToggleChatChannel();
			return true;
		}

		return false;
	}

private:
	TWeakObjectPtr<UChatInputCapture> Owner;
};

UChatInputCapture::UChatInputCapture(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = EWidgetInputMode::Menu;
	bIsBackHandler = true;
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UChatInputCapture::InitCapture(UTextChat* InTextChat)
{
	TargetTextChat = InTextChat;
}

bool UChatInputCapture::IsScreenLocationInsideChat(const FVector2D& ScreenPos) const
{
	return TargetTextChat.IsValid() && TargetTextChat->GetCachedGeometry().IsUnderLocation(ScreenPos);
}

void UChatInputCapture::ToggleChatChannel()
{
	if (TargetTextChat.IsValid())
	{
		TargetTextChat->ToggleChatChannel();
	}
}

TSharedRef<SWidget> UChatInputCapture::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget == nullptr)
	{
		UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("ChatInputCaptureRoot"));
		RootOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = RootOverlay;
	}

	return Super::RebuildWidget();
}

UWidget* UChatInputCapture::NativeGetDesiredFocusTarget() const
{
	return TargetTextChat.IsValid() ? TargetTextChat->MsgEditableTextBox : nullptr;
}

TOptional<FUIInputConfig> UChatInputCapture::GetDesiredInputConfig() const
{
	FUIInputConfig Config(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, EMouseLockMode::DoNotLock, false);
	Config.bIgnoreMoveInput = true;
	Config.bIgnoreLookInput = true;
	return Config;
}

void UChatInputCapture::NativeOnActivated()
{
	Super::NativeOnActivated();

	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->FlushPressedKeys();
	}

	RegisterInputPreProcessor();

	if (TargetTextChat.IsValid())
	{
		TargetTextChat->OpenTextChatInput(this);
	}
}

void UChatInputCapture::NativeOnDeactivated()
{
	UnregisterInputPreProcessor();

	if (TargetTextChat.IsValid())
	{
		TargetTextChat->CloseTextChatInput();
	}

	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->FlushPressedKeys();
	}

	Super::NativeOnDeactivated();
}

void UChatInputCapture::NativeDestruct()
{
	UnregisterInputPreProcessor();

	Super::NativeDestruct();
}

bool UChatInputCapture::NativeOnHandleBackAction()
{
	DeactivateWidget();
	return true;
}

void UChatInputCapture::RegisterInputPreProcessor()
{
	if (!InputPreProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		InputPreProcessor = MakeShared<FChatInputPreProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputPreProcessor, 0);
	}
}

void UChatInputCapture::UnregisterInputPreProcessor()
{
	if (InputPreProcessor.IsValid())
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(InputPreProcessor);
		}
		InputPreProcessor.Reset();
	}
}
