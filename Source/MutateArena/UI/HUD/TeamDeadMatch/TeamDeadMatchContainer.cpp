#include "TeamDeadMatchContainer.h"

#include "MutateArena/UI/HUD/RadialMenu/RadialMenuContainer.h"

UTeamDeadMatchContainer::UTeamDeadMatchContainer()
{
	InputConfig = EWidgetInputMode::Game;
}

void UTeamDeadMatchContainer::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	RadialMenuContainer->SetVisibility(ESlateVisibility::Hidden);
}
