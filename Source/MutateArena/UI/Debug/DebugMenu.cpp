#include "DebugMenu.h"

#include "CommonTextBlock.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/UI/HUD/Mutation/MutationContainer.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/UI/Common/CommonButton.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "MutateArena/Utils/LibraryNotify.h"

#define LOCTEXT_NAMESPACE "UDebugMenu"

UDebugMenu::UDebugMenu()
{
	InputConfig = EWidgetInputMode::Menu;
}

void UDebugMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// Environment
	EnvButton_AcidRain->ButtonText->SetText(FText::FromString(TEXT("AcidRain")));
	EnvButton_AcidRain->OnClicked().AddUObject(this, &ThisClass::OnEnvButtonClicked, FGameplayTag(TAG_STATE_ENV_ACIDRAIN));
	
	EnvButton_BloodMoon->ButtonText->SetText(FText::FromString(TEXT("BloodMoon")));
	EnvButton_BloodMoon->OnClicked().AddUObject(this, &ThisClass::OnEnvButtonClicked, FGameplayTag(TAG_STATE_ENV_BLOODMOON));
	
	EnvButton_Fog->ButtonText->SetText(FText::FromString(TEXT("Fog")));
	EnvButton_Fog->OnClicked().AddUObject(this, &ThisClass::OnEnvButtonClicked, FGameplayTag(TAG_STATE_ENV_FOG));
	
	EnvButton_Snow->ButtonText->SetText(FText::FromString(TEXT("Snow")));
	EnvButton_Snow->OnClicked().AddUObject(this, &ThisClass::OnEnvButtonClicked, FGameplayTag(TAG_STATE_ENV_SNOW));
}

UWidget* UDebugMenu::NativeGetDesiredFocusTarget() const
{
	return EnvButton_BloodMoon;
}

void UDebugMenu::OnEnvButtonClicked(FGameplayTag EnvironmentTag)
{
	if (GetOwningPlayer() == nullptr || !GetOwningPlayer()->HasAuthority())
	{
		NOTIFY(this, Colors::Yellow, FText::FromString(TEXT("Only can change environment on host!")));
		return;
	}
	
	if (ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>())
	{
		if (AEnvironmentManager* EnvManager = BaseGameState->EnvironmentManager)
		{
			if (EnvManager->IsEnvironmentActive(EnvironmentTag))
			{
				EnvManager->DeactivateEnvironment(EnvironmentTag);
			}
			else
			{
				EnvManager->ActivateEnvironment(EnvironmentTag);
			}
		}
	}
	
	DeactivateWidget();
}

#undef LOCTEXT_NAMESPACE
