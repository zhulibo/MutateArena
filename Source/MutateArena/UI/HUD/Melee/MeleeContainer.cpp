#include "MeleeContainer.h"

#include "MutateArena/UI/HUD/RadialMenu/RadialMenuContainer.h"

UMeleeContainer::UMeleeContainer()
{
	InputConfig = EWidgetInputMode::Game;
}

void UMeleeContainer::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	RadialMenuContainer->SetVisibility(ESlateVisibility::Hidden);
}
