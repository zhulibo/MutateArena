#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SpectatorPawn.h"
#include "SpectatorCharacter.generated.h"

UENUM(BlueprintType)
enum class EPerspectiveType : uint8
{
	Free,
	FirstPerson,
	ThirdPerson,

	None
};

UCLASS()
class MUTATEARENA_API ASpectatorCharacter : public ASpectatorPawn
{
	GENERATED_BODY()

public:
	ASpectatorCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	EPerspectiveType GetPerspectiveType() const { return PerspectiveType; }

	// 第三人称观战相机与目标的距离（cm）
	UPROPERTY(EditAnywhere, Category = "Spectator|ThirdPerson")
	float ThirdPersonArmLength = 250.f;
	// 第三人称观战相机防穿墙球体检测半径（cm）
	UPROPERTY(EditAnywhere, Category = "Spectator|ThirdPerson")
	float ThirdPersonProbeSize = 12.f;
	// 第三人称观战相机俯仰角下限（度）
	UPROPERTY(EditAnywhere, Category = "Spectator|ThirdPerson")
	float ThirdPersonMinPitch = -90.f;
	// 第三人称观战相机俯仰角上限（度）
	UPROPERTY(EditAnywhere, Category = "Spectator|ThirdPerson")
	float ThirdPersonMaxPitch = 90.f;
	// 切入第三人称或切换观战目标时的默认俯仰角（度）
	UPROPERTY(EditAnywhere, Category = "Spectator|ThirdPerson")
	float ThirdPersonDefaultPitch = -15.f;
	// 第三人称观战相机围绕目标眼高/骨盆的额外偏移
	UPROPERTY(EditAnywhere, Category = "Spectator|ThirdPerson")
	FVector ThirdPersonPivotOffset = FVector::ZeroVector;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;
	UPROPERTY()
	class UStorageSubsystem* StorageSubsystem;
	UPROPERTY()
	class ABaseGameState* BaseGameState;
	UPROPERTY()
	class ABaseController* BaseController;

	void Move(const struct FInputActionValue& Value);
	void MoveUp(const FInputActionValue& Value);
	void MoveDown(const FInputActionValue& Value);
	void LookMouse(const FInputActionValue& Value);
	void LookStick(const FInputActionValue& Value);

	UPROPERTY()
	EPerspectiveType PerspectiveType = EPerspectiveType::Free;
	UPROPERTY()
	EPerspectiveType DesiredPlayerPerspective = EPerspectiveType::FirstPerson;
	void SwitchPerspective(const FInputActionValue& Value);
	void ViewPrevPlayer(const FInputActionValue& Value);
	void ViewNextPlayer(const FInputActionValue& Value);

	void OnViewTargetChange(AActor* NewViewTarget);
	void AlignThirdPersonRotation(AActor* TargetActor);

};
