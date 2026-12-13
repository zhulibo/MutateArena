#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WaterPool.generated.h"

class UStaticMeshComponent;
class UMaterialParameterCollection;
class UNiagaraSystem;
class UMetaSoundSource;

UCLASS()
class AWaterPool : public AActor
{
	GENERATED_BODY()

public:
	AWaterPool();

	// 编辑器里拖动或缩放水池时实时触发
	virtual void OnConstruction(const FTransform& Transform) override;

	// 供角色、子弹随时获取当前水面的精确世界高度
	UFUNCTION(BlueprintPure, Category = "Water")
	float GetWaterZ() const;

	// 在水面高度生成水花特效（通过 User.SplashScale 控制大小）
	UFUNCTION(BlueprintCallable, Category = "Water")
	void SpawnWaterSplash(const FVector& WorldLocation, float SplashScale = 1.f);

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnWaterBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	                         const FHitResult& SweepResult);

	UFUNCTION()
	void OnWaterEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water")
	TObjectPtr<UStaticMeshComponent> WaterSurfaceMesh;

	// 在蓝图子类中指定 MPC_Water
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	TObjectPtr<UMaterialParameterCollection> WaterMPC;

	// 水花 Niagara 特效（暴露 User.SplashScale 缩放大小）
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	TObjectPtr<UNiagaraSystem> WaterSplashEffect;

	// 子弹/投掷物入水音效
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	TObjectPtr<UMetaSoundSource> ProjectileSplashSound;

	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float ProjectileSplashScale = 1.0f;

private:
	void UpdateWaterZToMPC();
};
