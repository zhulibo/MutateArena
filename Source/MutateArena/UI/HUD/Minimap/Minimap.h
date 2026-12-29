#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "Styling/SlateBrush.h"
#include "Minimap.generated.h"

class UImage;
class USizeBox;
class ABasePlayerState;
class ABaseGameState;
class AEnvironmentManager;
class ABaseCharacter;
class AHumanCharacter;

UCLASS()
class MUTATEARENA_API UMinimap : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	USizeBox* MinimapSizeBox;

	UPROPERTY(meta = (BindWidget))
	UImage* MinimapImage;

	// 图标纯白外阴影画刷（配置静态材质实例 MI_MinimapIcon_Shadow，材质最终颜色固定输出 1，不透明度输出 shadowMask）
	UPROPERTY(EditAnywhere, Category = "Minimap")
	FSlateBrush IconShadowBrush;

	// 同层实心图标画刷（配置静态材质实例 MI_MinimapIcon_Solid，材质最终颜色固定输出 1，不透明度输出 bodyMask；无需连 VertexColor）
	UPROPERTY(EditAnywhere, Category = "Minimap")
	FSlateBrush SameFloorIconBrush;

	// 异层空心图标画刷（配置静态材质实例 MI_MinimapIcon_Hollow，材质最终颜色固定输出 1，不透明度输出 bodyMask；无需连 VertexColor）
	UPROPERTY(EditAnywhere, Category = "Minimap")
	FSlateBrush DiffFloorIconBrush;

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

private:
	struct FMinimapTeammateCache
	{
		TWeakObjectPtr<ABasePlayerState> PlayerState;
		TWeakObjectPtr<APawn> LastPawn;
		TWeakObjectPtr<ABaseCharacter> CachedChar;
		TWeakObjectPtr<AHumanCharacter> CachedHumanChar;
	};

	struct FMinimapIconDrawData
	{
		FVector2f OffsetFromCenter = FVector2f::ZeroVector;
		float AngleRadians = 0.f;
		FLinearColor Tint = FLinearColor::White;
	};

	void UpdateTeammateList();
	void TryBindEnvironmentManager();
	void OnEnvironmentsChanged();
	void RefreshIconData();

	TArray<FMinimapTeammateCache> CachedTeammates;
	// 异层空心批次（先绘）
	TArray<FMinimapIconDrawData> DiffFloorDrawList;
	// 同层实心批次（后绘，含本地玩家图标）
	TArray<FMinimapIconDrawData> SameFloorDrawList;

	TWeakObjectPtr<ABaseGameState> CachedGameState;
	TWeakObjectPtr<AEnvironmentManager> CachedEnvManager;
	TWeakObjectPtr<APawn> CachedLocalPawn;
	TWeakObjectPtr<ABaseCharacter> CachedLocalChar;
	TWeakObjectPtr<AHumanCharacter> CachedLocalHumanChar;

	bool bIsFogActive = false;
	bool bForceRefreshIcons = true;
	float IconUpdateAccumulator = 0.f;
};
