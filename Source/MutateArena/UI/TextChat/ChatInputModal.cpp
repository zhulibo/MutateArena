#include "ChatInputModal.h"

#include "TimerManager.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/CommonUIInputTypes.h"
#include "InputCoreTypes.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Widgets/SWindow.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/UI/TextChat/TextChat.h"

// UTextChat 常驻在 GameStack，而本 Modal 压在 MenuStack 且需 SelfHitTestInvisible 放行下层滚动/输入，
// 两者不在同一父子控件树中，常规 UMG 键鼠事件无法冒泡捕获点外部关闭、Esc 及 EditableTextBox 内的 Tab。
// 因此仅在输入激活期间注册 Slate 预处理器兜底（优先级 0，高于普通控件与视口；仅拦截所属 SWindow 内的输入）。
class FChatInputPreProcessor : public IInputProcessor
{
public:
	explicit FChatInputPreProcessor(UChatInputModal* InOwnerModal)
		: OwnerModal(InOwnerModal)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (!OwnerModal.IsValid() || !OwnerModal->IsActivated() || OwnerModal->HasActiveModalOverlay())
		{
			return false;
		}

		UTextChat* TextChat = OwnerModal->GetTargetTextChat();
		if (!TextChat)
		{
			return false;
		}

		const TSharedPtr<SWindow> ChatWindow = FindChatWindow(SlateApp, TextChat);
		if (!ChatWindow.IsValid())
		{
			return false;
		}

		const FWidgetPath WindowPath = SlateApp.LocateWindowUnderMouse(MouseEvent.GetScreenSpacePosition(), SlateApp.GetInteractiveTopLevelWindows());
		if (!WindowPath.IsValid() || WindowPath.GetWindow() != ChatWindow.ToSharedRef())
		{
			return false;
		}

		// 点击聊天区域外部时关闭聊天输入并吞掉本次点击，防止误开枪
		if (!TextChat->GetCachedGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			OwnerModal->CloseSession();
			return true;
		}

		return false;
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (!OwnerModal.IsValid() || !OwnerModal->IsActivated() || OwnerModal->HasActiveModalOverlay())
		{
			return false;
		}

		UTextChat* TextChat = OwnerModal->GetTargetTextChat();
		if (!TextChat)
		{
			return false;
		}

		const TSharedPtr<SWindow> ChatWindow = FindChatWindow(SlateApp, TextChat);
		if (!ChatWindow.IsValid() || SlateApp.GetActiveTopLevelWindow() != ChatWindow)
		{
			return false;
		}

		// 无论焦点在输入框还是滚动条上，按 ESC 都能稳定关闭聊天
		if (InKeyEvent.GetKey() == EKeys::Escape)
		{
			OwnerModal->CloseSession();
			return true;
		}

		// Tab 切换 全员/队内 频道且不移走输入框焦点
		if (InKeyEvent.GetKey() == EKeys::Tab && !InKeyEvent.IsRepeat())
		{
			TextChat->ToggleChatChannel();
			return true;
		}

		return false;
	}

private:
	TSharedPtr<SWindow> FindChatWindow(FSlateApplication& SlateApp, const UTextChat* TextChat) const
	{
		const TSharedPtr<SWidget> ChatWidget = TextChat->GetCachedWidget();
		return ChatWidget.IsValid() ? SlateApp.FindWidgetWindow(ChatWidget.ToSharedRef()) : nullptr;
	}

	TWeakObjectPtr<UChatInputModal> OwnerModal;
};

UChatInputModal::UChatInputModal(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 禁用自动恢复旧焦点，确保每次激活都严格走 NativeGetDesiredFocusTarget() 聚焦到输入框
	bAutoRestoreFocus = false;
	// 不拦截鼠标命中，使下层 GameStack 中的 UTextChat 仍能正常滚动和输入
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

TOptional<FUIInputConfig> UChatInputModal::GetDesiredInputConfig() const
{
	FUIInputConfig Config(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, EMouseLockMode::DoNotLock, false);
	Config.bIgnoreMoveInput = true;
	Config.bIgnoreLookInput = true;
	return Config;
}

void UChatInputModal::BindTextChat(UTextChat* InTextChat)
{
	TargetTextChat = InTextChat;
	bIsClosing = false;
}

bool UChatInputModal::HasActiveModalOverlay() const
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		if (UCommonActivatableWidgetStack* ModalStack = UISubsystem->GetLayerStack(TAG_UI_LAYER_MODAL))
		{
			return ModalStack->GetActiveWidget() != nullptr;
		}
	}
	return false;
}

void UChatInputModal::CloseSession()
{
	if (bIsClosing)
	{
		return;
	}

	bIsClosing = true;

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		if (UCommonActivatableWidgetStack* MenuStack = UISubsystem->GetLayerStack(TAG_UI_LAYER_MENU))
		{
			MenuStack->RemoveWidget(*this);
			return;
		}
	}

	DeactivateWidget();
}

TSharedRef<SWidget> UChatInputModal::RebuildWidget()
{
	// 纯 C++ 控件无蓝图树，补建 HitTestInvisible 根节点以正常走 CommonUI 激活节点挂载流程
	if (WidgetTree && WidgetTree->RootWidget == nullptr)
	{
		UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("ChatInputModalRoot"));
		RootOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = RootOverlay;
	}

	return Super::RebuildWidget();
}

UWidget* UChatInputModal::NativeGetDesiredFocusTarget() const
{
	// 由 CommonUI 激活流程原生聚焦到输入框，避免手动 SetFocus 被布局重建抢回视口
	return TargetTextChat.IsValid() ? TargetTextChat->GetInputFocusTarget() : nullptr;
}

void UChatInputModal::NativeOnActivated()
{
	Super::NativeOnActivated();

	bIsClosing = false;
	RegisterInputPreProcessor();

	if (ABaseController* BaseController = Cast<ABaseController>(GetOwningPlayer()))
	{
		BaseController->NotifyPlayerActive();
		// 清空已按住的按键状态，防止开启聊天时移动或开火键卡死
		BaseController->FlushPressedKeys();
	}
}

void UChatInputModal::NativeOnDeactivated()
{
	UnregisterInputPreProcessor();

	if (ABaseController* BaseController = Cast<ABaseController>(GetOwningPlayer()))
	{
		// 清空按键状态，防止关闭聊天瞬间残留按键触发误操作
		BaseController->FlushPressedKeys();
	}

	if (UTextChat* TextChat = TargetTextChat.Get())
	{
		TargetTextChat.Reset();
		TextChat->HandleInputSessionClosed();
	}

	// 被其他菜单压栈顶掉时延后一帧移除自身，避免在 CommonUI 栈变更期间重入修改 WidgetList
	if (!bIsClosing)
	{
		ScheduleRemoveFromStack();
	}

	Super::NativeOnDeactivated();
}

void UChatInputModal::NativeDestruct()
{
	UnregisterInputPreProcessor();

	Super::NativeDestruct();
}

void UChatInputModal::RegisterInputPreProcessor()
{
	if (!InputPreProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		InputPreProcessor = MakeShared<FChatInputPreProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputPreProcessor, 0);
	}
}

void UChatInputModal::UnregisterInputPreProcessor()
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

void UChatInputModal::ScheduleRemoveFromStack()
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!IsActivated() && !bIsClosing)
		{
			CloseSession();
		}
	}));
}
