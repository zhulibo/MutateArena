#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TeleportPortal.generated.h"

class UAudioComponent;
class UMetaSoundSource;
class UBoxComponent;
class UArrowComponent;
class UStaticMeshComponent;
class USceneComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UMaterialInstanceDynamic;

UCLASS()
class MUTATEARENA_API ATeleportPortal : public AActor
{
	GENERATED_BODY()

public:
	ATeleportPortal();

	virtual void Tick(float DeltaTime) override;

	// 核心传送逻辑接口，供 Overlap（角色）和 Hit（子弹）共同调用
	bool TryTeleportActor(AActor* ActorToTeleport);

	// 获取传送门平面的几何中心与朝向基准（供跨门相机映射与裁剪平面使用）
	FTransform GetPortalSurfaceTransform() const;

	// 编辑器内一键自动配置并保存 M_TeleportPortal 材质节点（接入 /MutateArena/TeleportPortal.ush）
	UFUNCTION(CallInEditor, Category = "Portal")
	void RebuildPortalMaterial();

#if WITH_EDITOR
	DECLARE_DELEGATE(FOnRebuildPortalMaterialDelegate);
	static FOnRebuildPortalMaterialDelegate OnRebuildPortalMaterial;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 触发器重叠事件（供角色使用）
	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	                    const FHitResult& SweepResult);

private:
	void InitPortalRenderResources();
	void UpdatePortalCapture();

public:
	UPROPERTY(VisibleAnywhere)
	USceneComponent* SceneRoot;

	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* PortalMesh;

	// 触发区域
	UPROPERTY(VisibleAnywhere)
	UBoxComponent* TriggerBox;

	// 传送出口标记（位置与朝向）
	UPROPERTY(VisibleAnywhere)
	UArrowComponent* ExitPoint;

	// 实时捕获对侧视角的虚拟相机组件
	UPROPERTY(VisibleAnywhere, Category = "Portal|Render")
	TObjectPtr<USceneCaptureComponent2D> PortalCapture;

	// 目标传送门（在关卡中相互指定）
	UPROPERTY(EditAnywhere)
	ATeleportPortal* TargetPortal;

	// 传送冷却时间，防止两扇门之间无限循环
	UPROPERTY(EditAnywhere)
	float TeleportCooldown = 0.5f;

	// 记录每个对象上次传送的时间，使用弱指针防止子弹/弹壳销毁后产生悬指针
	TMap<TWeakObjectPtr<AActor>, float> ActorTeleportCooldowns;

	UPROPERTY(VisibleAnywhere)
	UAudioComponent* PortalLoopAudioComp;

	UPROPERTY(EditAnywhere)
	UMetaSoundSource* PortalLoopSound;

	// 每个传送门实例独立创建的 HDR RenderTarget 分辨率
	UPROPERTY(EditAnywhere, Category = "Portal|Render")
	int32 RenderTargetWidth = 1280;

	UPROPERTY(EditAnywhere, Category = "Portal|Render")
	int32 RenderTargetHeight = 720;

	// 对侧实时画面最大渲染距离（超出后平滑过渡至次元漩涡并停止 SceneCapture）
	UPROPERTY(EditAnywhere, Category = "Portal|Render")
	float MaxRenderDistance = 4000.f;

	// 开始向次元漩涡平滑过渡的距离
	UPROPERTY(EditAnywhere, Category = "Portal|Render")
	float FadeStartDistance = 3200.f;

	// 对侧近裁剪平面沿出口方向前推余量（cm），用于干净裁掉紧贴目标传送门背后的墙体与贴花
	UPROPERTY(EditAnywhere, Category = "Portal|Render")
	float ClipPlaneOffset = 2.f;

	// 对侧画面亮度系数
	UPROPERTY(EditAnywhere, Category = "Portal|Render")
	float SceneBrightness = 1.f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> PortalRenderTarget;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PortalMID;

	float LastActiveAlpha = -1.f;
	float LastOccludedCaptureTime = -100.f;
};
