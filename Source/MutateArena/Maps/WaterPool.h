#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "ActiveGameplayEffectHandle.h"
#include "WaterPool.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UNiagaraSystem;
class UMetaSoundSource;
class UGameplayEffect;
class UAbilitySystemComponent;
class ABaseCharacter;
class UChemistryComponent;

UCLASS()
class MUTATEARENA_API AWaterPool : public AActor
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

	// 查询是否带有指定化学元素标签（支持层级匹配，如 Acid 会匹配 Water）
	UFUNCTION(BlueprintPure, Category = "Water")
	bool HasElementTag(FGameplayTag Tag) const;

	UMetaSoundSource* GetProjectileSplashSound() const { return ProjectileSplashSound; }
	float GetProjectileSplashScale() const { return ProjectileSplashScale; }

	// 供 BeginPlay 或角色 PossessedBy 时主动为当前重叠水池的角色补挂浸泡 GE
	void ApplyImmersionEffectsToCharacter(ABaseCharacter* Character);

	// 在编辑器内根据水面网格与池底静态几何自动拟合 WaterVolume
	UFUNCTION(CallInEditor, Category = "Water|Volume")
	void FitWaterVolumeToSurfaceAndBottom();

	// 脚步声/落地声覆写（如酸液池腐蚀脚步声；留空则使用默认水声）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Water")
	TObjectPtr<UMetaSoundSource> FootSoundOverride;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Water")
	TObjectPtr<UMetaSoundSource> FootLandSoundOverride;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnWaterBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	                         const FHitResult& SweepResult);

	UFUNCTION()
	void OnWaterEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 纯渲染水面网格
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water")
	TObjectPtr<UStaticMeshComponent> WaterSurfaceMesh;

	// 3D 水体交互体积（ECC::Chemistry）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water")
	TObjectPtr<UBoxComponent> WaterVolume;

	// 化学/元素组件（向水/火/烟/震撼弹等统一广播元素刺激）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water")
	TObjectPtr<UChemistryComponent> ChemistryComp;

	// 化学元素标签（普通水默认 Chem.Element.Water；酸液池设为 Chem.Element.Water.Acid）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Water")
	FGameplayTagContainer ElementTags;

	// 角色浸泡在水中期间由服务端持续赋予的 GameplayEffect 列表
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Water")
	TArray<TSubclassOf<UGameplayEffect>> ImmersionEffects;

	// 水花 Niagara 特效（暴露 User.SplashScale 缩放大小、User.WaterColor 控制颜色）
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	TObjectPtr<UNiagaraSystem> WaterSplashEffect;

	// 水花颜色（传入 Niagara User.WaterColor，可拉高 >1 实现酸液自发光）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Water")
	FLinearColor WaterSplashColor = FLinearColor(0.8f, 0.85f, 0.88f, 1.f);

	// 子弹/投掷物入水音效
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	TObjectPtr<UMetaSoundSource> ProjectileSplashSound;

	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float ProjectileSplashScale = 1.0f;

	// 是否在编辑器 OnConstruction 时自动探测水面与池底
	UPROPERTY(EditAnywhere, Category = "Water|Volume")
	bool bAutoFitBottom = true;

	// 向下探测池底的最大距离（cm）
	UPROPERTY(EditAnywhere, Category = "Water|Volume")
	float MaxProbeDepth = 2000.f;

	// 未探测到池底时的默认水深（cm）
	UPROPERTY(EditAnywhere, Category = "Water|Volume")
	float DefaultWaterDepth = 100.f;

	// 探测到池底后额外向下延伸的余量（cm），防止贴底穿出
	UPROPERTY(EditAnywhere, Category = "Water|Volume")
	float BottomPadding = 20.f;

	// 水平方向探测网格密度（N x N 根射线）
	UPROPERTY(EditAnywhere, Category = "Water|Volume", meta = (ClampMin = "1", ClampMax = "9"))
	int32 ProbeGridCount = 5;

private:
	void SpawnProjectileSplashEffects(AActor* OtherActor, bool bFromSweep, const FHitResult& SweepResult);

	// 服务端维护：每个进入水池的角色 ASC 所对应的持续 GE Handle
	TMap<TWeakObjectPtr<UAbilitySystemComponent>, TArray<FActiveGameplayEffectHandle>> ActiveImmersionEffects;
};
