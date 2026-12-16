#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ladder.generated.h"

class UBoxComponent;
class UDynamicMeshComponent;
class UMaterialInterface;

UCLASS()
class MUTATEARENA_API ALadder : public AActor
{
	GENERATED_BODY()
	
public:	
	ALadder();

	virtual void OnConstruction(const FTransform& Transform) override;

	UFUNCTION(BlueprintCallable, Category = "Ladder")
	void Generate();

protected:
	virtual void BeginPlay() override;

public:	
	UPROPERTY(VisibleAnywhere)
	USceneComponent* RootAnchor;
	
	UPROPERTY(VisibleAnywhere)
	UBoxComponent* TriggerBox;

	UPROPERTY(VisibleAnywhere)
	UDynamicMeshComponent* LadderMesh;

	// Actor Y 缩放为 1 时的梯子基础宽度
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float BaseWidth = 100.f;

	// Actor Z 缩放为 1 时的梯子基础高度
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float BaseHeight = 100.f;

	// 左右竖杆宽度 (Y 方向)
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float RailWidth = 10.f;

	// 左右竖杆厚度 (X 方向)
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float RailDepth = 10.f;

	// 横杠高度 (Z 方向)
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float RungHeight = 6.f;

	// 横杠厚度 (X 方向)
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float RungDepth = 6.f;

	// 横杠目标间距
	UPROPERTY(EditAnywhere, Category = "Ladder")
	float RungSpacing = 40.f;

	// 梯子材质
	UPROPERTY(EditAnywhere, Category = "Ladder")
	UMaterialInterface* LadderMaterial = nullptr;
	
};
