#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BounceFan.generated.h"

class UMetaSoundSource;
class UAudioComponent;
class UDynamicMeshComponent;
class UMaterialInterface;
class UNiagaraComponent;
class UCapsuleComponent;
class UArrowComponent;

UCLASS()
class MUTATEARENA_API ABounceFan : public AActor
{
	GENERATED_BODY()
    
public:
	ABounceFan();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Fan")
	void Generate();

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

public:
	UPROPERTY(VisibleAnywhere)
	USceneComponent* DefaultRootComp;

	UPROPERTY(VisibleAnywhere)
	UDynamicMeshComponent* FanMesh;

	UPROPERTY(VisibleAnywhere)
	UDynamicMeshComponent* FanBladeMesh;

	UPROPERTY(VisibleAnywhere)
	UArrowComponent* LaunchDirectionArrow;

	UPROPERTY(VisibleAnywhere)
	UNiagaraComponent* NS_Wind;

	UPROPERTY(VisibleAnywhere)
	UCapsuleComponent* TriggerCapsule;

	UPROPERTY(EditAnywhere)
	float LaunchSpeed = 1500.f;

	UPROPERTY(EditAnywhere)
	bool bXYOverride = true;

	UPROPERTY(EditAnywhere)
	bool bZOverride = true;
	
	UPROPERTY(VisibleAnywhere)
	UAudioComponent* FanLoopAudioComp;

	UPROPERTY(EditAnywhere)
	UMetaSoundSource* FanLoopSound;

	// 外圈半径（直径 1.4m，与原缩放 1.4 的圆柱一致）
	UPROPERTY(EditAnywhere, Category = "Fan")
	float OuterRadius = 70.f;

	// 风扇总高度（20cm）
	UPROPERTY(EditAnywhere, Category = "Fan")
	float Height = 20.f;

	// 外框圆环壁厚
	UPROPERTY(EditAnywhere, Category = "Fan")
	float FrameThickness = 4.f;

	// 圆柱圆环分段数
	UPROPERTY(EditAnywhere, Category = "Fan")
	int32 RadialSteps = 32;

	// 顶/底防护支架宽度
	UPROPERTY(EditAnywhere, Category = "Fan")
	float GrilleBarWidth = 3.f;

	// 顶/底防护支架高度
	UPROPERTY(EditAnywhere, Category = "Fan")
	float GrilleBarHeight = 2.f;

	// 中心轴半径
	UPROPERTY(EditAnywhere, Category = "Fan")
	float HubRadius = 14.f;

	// 扇叶数量
	UPROPERTY(EditAnywhere, Category = "Fan")
	int32 BladeCount = 5;

	// 扇叶宽度
	UPROPERTY(EditAnywhere, Category = "Fan")
	float BladeWidth = 18.f;

	// 扇叶厚度
	UPROPERTY(EditAnywhere, Category = "Fan")
	float BladeThickness = 2.f;

	// 扇叶倾角（度）
	UPROPERTY(EditAnywhere, Category = "Fan")
	float BladePitchAngle = 25.f;

	// 扇叶旋转速度（度/秒）
	UPROPERTY(EditAnywhere, Category = "Fan")
	float BladeSpinSpeed = 720.f;

	// 外框材质
	UPROPERTY(EditAnywhere, Category = "Fan")
	UMaterialInterface* FrameMaterial = nullptr;

	// 扇叶材质
	UPROPERTY(EditAnywhere, Category = "Fan")
	UMaterialInterface* BladeMaterial = nullptr;
	
};
