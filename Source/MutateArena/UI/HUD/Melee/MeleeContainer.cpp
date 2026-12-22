#include "MeleeContainer.h"

#include "MutateArena/UI/HUD/RadialMenu/RadialMenuContainer.h"
#include "MutateArena/UI/HUD/Scoreboard/Scoreboard.h"

UMeleeContainer::UMeleeContainer()
{
	InputConfig = EWidgetInputMode::Game;
}

void UMeleeContainer::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Scoreboard->SetVisibility(ESlateVisibility::Collapsed);
	RadialMenuContainer->SetVisibility(ESlateVisibility::Hidden);
}
