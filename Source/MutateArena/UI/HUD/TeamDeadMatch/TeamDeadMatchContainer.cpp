#include "TeamDeadMatchContainer.h"

#include "MutateArena/UI/HUD/RadialMenu/RadialMenuContainer.h"
#include "MutateArena/UI/HUD/Scoreboard/Scoreboard.h"

UTeamDeadMatchContainer::UTeamDeadMatchContainer()
{
	InputConfig = EWidgetInputMode::Game;
}

void UTeamDeadMatchContainer::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Scoreboard->SetVisibility(ESlateVisibility::Collapsed);
	RadialMenuContainer->SetVisibility(ESlateVisibility::Hidden);
}
