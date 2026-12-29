#include "VoxelSmokeMaterialBuilderCommandlet.h"

#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

UVoxelSmokeMaterialBuilderCommandlet::UVoxelSmokeMaterialBuilderCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UVoxelSmokeMaterialBuilderCommandlet::Main(const FString& Params)
{
	const FString AssetPath = TEXT("/Game/Equipments/a4/Smoke/M_VoxelSmoke.M_VoxelSmoke");
	UMaterial* Material = LoadObject<UMaterial>(nullptr, *AssetPath);
	if (!Material)
	{
		UE_LOG(LogTemp, Error, TEXT("[VoxelSmokeMaterialBuilder] Failed to load material: %s"), *AssetPath);
		return 1;
	}

	UMaterialEditorOnlyData* EditorOnlyData = Material->GetEditorOnlyData();
	if (!EditorOnlyData)
	{
		UE_LOG(LogTemp, Error, TEXT("[VoxelSmokeMaterialBuilder] Material has no EditorOnlyData: %s"), *AssetPath);
		return 1;
	}

	Material->PreEditChange(nullptr);

	// 1. 配置主材质属性
	Material->BlendMode = BLEND_Translucent;
	Material->SetShadingModel(MSM_Unlit);
	Material->TwoSided = true;
	Material->bDisableDepthTest = true;

	// 2. 清空已有节点与输出连线，保证重复执行幂等
	EditorOnlyData->EmissiveColor.Expression = nullptr;
	EditorOnlyData->Opacity.Expression = nullptr;
	Material->GetExpressionCollection().Empty();

	auto SpawnExpr = [Material](UClass* ExprClass, int32 PosX, int32 PosY) -> UMaterialExpression*
	{
		UMaterialExpression* Expr = NewObject<UMaterialExpression>(Material, ExprClass, NAME_None, RF_Transactional);
		Expr->MaterialExpressionEditorX = PosX;
		Expr->MaterialExpressionEditorY = PosY;
		Material->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	};

	auto MakeVecParam = [&SpawnExpr](const TCHAR* Name, const FLinearColor& DefaultVal, int32 PosX, int32 PosY) -> UMaterialExpressionVectorParameter*
	{
		UMaterialExpressionVectorParameter* Param = CastChecked<UMaterialExpressionVectorParameter>(
			SpawnExpr(UMaterialExpressionVectorParameter::StaticClass(), PosX, PosY));
		Param->ParameterName = FName(Name);
		Param->DefaultValue = DefaultVal;
		return Param;
	};

	auto MakeScalarParam = [&SpawnExpr](const TCHAR* Name, float DefaultVal, int32 PosX, int32 PosY) -> UMaterialExpressionScalarParameter*
	{
		UMaterialExpressionScalarParameter* Param = CastChecked<UMaterialExpressionScalarParameter>(
			SpawnExpr(UMaterialExpressionScalarParameter::StaticClass(), PosX, PosY));
		Param->ParameterName = FName(Name);
		Param->DefaultValue = DefaultVal;
		return Param;
	};

	// 3. 创建输入节点（整齐纵向排版）
	UMaterialExpressionTextureObjectParameter* DensityAtlasExpr = CastChecked<UMaterialExpressionTextureObjectParameter>(
		SpawnExpr(UMaterialExpressionTextureObjectParameter::StaticClass(), -900, -560));
	DensityAtlasExpr->ParameterName = TEXT("DensityAtlas");
	if (UTexture2D* DefaultTex = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black")))
	{
		DensityAtlasExpr->Texture = DefaultTex;
	}

	UMaterialExpressionWorldPosition* WorldPosExpr = CastChecked<UMaterialExpressionWorldPosition>(
		SpawnExpr(UMaterialExpressionWorldPosition::StaticClass(), -900, -400));

	UMaterialExpressionCameraPositionWS* CameraPosExpr = CastChecked<UMaterialExpressionCameraPositionWS>(
		SpawnExpr(UMaterialExpressionCameraPositionWS::StaticClass(), -900, -300));

	UMaterialExpressionConstant3Vector* CamFwdLocalExpr = CastChecked<UMaterialExpressionConstant3Vector>(
		SpawnExpr(UMaterialExpressionConstant3Vector::StaticClass(), -1120, -200));
	CamFwdLocalExpr->Constant = FLinearColor(0.f, 0.f, 1.f, 0.f);

	UMaterialExpressionTransform* CameraForwardExpr = CastChecked<UMaterialExpressionTransform>(
		SpawnExpr(UMaterialExpressionTransform::StaticClass(), -900, -200));
	CameraForwardExpr->TransformSourceType = TRANSFORMSOURCE_Camera;
	CameraForwardExpr->TransformType = TRANSFORM_World;
	CameraForwardExpr->Input.Connect(0, CamFwdLocalExpr);

	UMaterialExpressionSceneDepth* SceneDepthExpr = CastChecked<UMaterialExpressionSceneDepth>(
		SpawnExpr(UMaterialExpressionSceneDepth::StaticClass(), -900, -80));

	UMaterialExpressionVectorParameter* GridMinExpr = MakeVecParam(TEXT("GridMin"), FLinearColor(-640.f, -640.f, -224.f, 0.f), -900, 20);
	UMaterialExpressionVectorParameter* GridSizeExpr = MakeVecParam(TEXT("GridSize"), FLinearColor(1280.f, 1280.f, 640.f, 0.f), -900, 180);
	UMaterialExpressionVectorParameter* GridDimExpr = MakeVecParam(TEXT("GridDim"), FLinearColor(32.f, 32.f, 16.f, 0.f), -900, 340);
	UMaterialExpressionVectorParameter* AtlasTilesExpr = MakeVecParam(TEXT("AtlasTiles"), FLinearColor(4.f, 4.f, 0.f, 0.f), -900, 500);
	UMaterialExpressionVectorParameter* LightDirExpr = MakeVecParam(TEXT("LightDir"), FLinearColor(0.4f, 0.3f, 0.85f, 0.f), -900, 660);
	UMaterialExpressionVectorParameter* SmokeColorExpr = MakeVecParam(TEXT("SmokeColor"), FLinearColor(0.28f, 0.30f, 0.32f, 1.f), -900, 820);

	UMaterialExpressionTime* TimeExpr = CastChecked<UMaterialExpressionTime>(
		SpawnExpr(UMaterialExpressionTime::StaticClass(), -900, 980));

	UMaterialExpressionScalarParameter* NoiseScaleExpr = MakeScalarParam(TEXT("NoiseScale"), 0.012f, -900, 1080);
	UMaterialExpressionScalarParameter* DensityMulExpr = MakeScalarParam(TEXT("DensityMul"), 0.045f, -900, 1180);

	UMaterialExpressionScreenPosition* ScreenPosExpr = CastChecked<UMaterialExpressionScreenPosition>(
		SpawnExpr(UMaterialExpressionScreenPosition::StaticClass(), -900, 1280));

	UMaterialExpressionTwoSidedSign* TwoSidedSignExpr = CastChecked<UMaterialExpressionTwoSidedSign>(
		SpawnExpr(UMaterialExpressionTwoSidedSign::StaticClass(), -900, 1380));

	// 4. 创建 Custom HLSL 节点并连接 16 个输入
	UMaterialExpressionCustom* CustomExpr = CastChecked<UMaterialExpressionCustom>(
		SpawnExpr(UMaterialExpressionCustom::StaticClass(), -420, 180));
	CustomExpr->Description = TEXT("RenderVoxelSmoke");
	CustomExpr->OutputType = CMOT_Float4;
	// 关闭节点内嵌代码框，规避 UE 5.8.2 UMaterialGraphNode_Custom::OnCustomHlslTextCommitted 失焦空指针崩溃
	CustomExpr->ShowCode = false;
	CustomExpr->IncludeFilePaths.Add(TEXT("/MutateArena/VoxelSmokeRaymarch.ush"));
	CustomExpr->Code = TEXT(
		"return RenderVoxelSmoke(\n"
		"    DensityAtlas,\n"
		"    DensityAtlasSampler,\n"
		"    WorldPos,\n"
		"    CameraPos,\n"
		"    CameraForward,\n"
		"    SceneDepth,\n"
		"    GridMin,\n"
		"    GridSize,\n"
		"    GridDim,\n"
		"    AtlasTiles.xy,\n"
		"    LightDir,\n"
		"    SmokeColor,\n"
		"    Time,\n"
		"    NoiseScale,\n"
		"    DensityMul,\n"
		"    ScreenPixelPos,\n"
		"    TwoSidedSign\n"
		");"
	);

	CustomExpr->Inputs.Empty();
	auto AddCustomInput = [CustomExpr](const TCHAR* Name, UMaterialExpression* Expr, int32 OutputIndex = 0)
	{
		FCustomInput Input;
		Input.InputName = FName(Name);
		Input.Input.Connect(OutputIndex, Expr);
		CustomExpr->Inputs.Add(Input);
	};

	AddCustomInput(TEXT("DensityAtlas"), DensityAtlasExpr);
	AddCustomInput(TEXT("WorldPos"), WorldPosExpr);
	AddCustomInput(TEXT("CameraPos"), CameraPosExpr);
	AddCustomInput(TEXT("CameraForward"), CameraForwardExpr);
	AddCustomInput(TEXT("SceneDepth"), SceneDepthExpr);
	AddCustomInput(TEXT("GridMin"), GridMinExpr);
	AddCustomInput(TEXT("GridSize"), GridSizeExpr);
	AddCustomInput(TEXT("GridDim"), GridDimExpr);
	AddCustomInput(TEXT("AtlasTiles"), AtlasTilesExpr);
	AddCustomInput(TEXT("LightDir"), LightDirExpr);
	AddCustomInput(TEXT("SmokeColor"), SmokeColorExpr);
	AddCustomInput(TEXT("Time"), TimeExpr);
	AddCustomInput(TEXT("NoiseScale"), NoiseScaleExpr);
	AddCustomInput(TEXT("DensityMul"), DensityMulExpr);
	// UMaterialExpressionScreenPosition Outputs[1] = PixelPosition
	AddCustomInput(TEXT("ScreenPixelPos"), ScreenPosExpr, 1);
	AddCustomInput(TEXT("TwoSidedSign"), TwoSidedSignExpr);

	// 5. 拆分 RGB -> EmissiveColor, A -> Opacity
	UMaterialExpressionComponentMask* MaskRGB = CastChecked<UMaterialExpressionComponentMask>(
		SpawnExpr(UMaterialExpressionComponentMask::StaticClass(), -140, 120));
	MaskRGB->R = true;
	MaskRGB->G = true;
	MaskRGB->B = true;
	MaskRGB->A = false;
	MaskRGB->Input.Connect(0, CustomExpr);

	UMaterialExpressionComponentMask* MaskAlpha = CastChecked<UMaterialExpressionComponentMask>(
		SpawnExpr(UMaterialExpressionComponentMask::StaticClass(), -140, 260));
	MaskAlpha->R = false;
	MaskAlpha->G = false;
	MaskAlpha->B = false;
	MaskAlpha->A = true;
	MaskAlpha->Input.Connect(0, CustomExpr);

	EditorOnlyData->EmissiveColor.Connect(0, MaskRGB);
	EditorOnlyData->Opacity.Connect(0, MaskAlpha);

	// 6. 触发编译与保存
	Material->PostEditChange();
	Material->MarkPackageDirty();

	UPackage* Package = Material->GetOutermost();
	const FString PackageFilename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;

	const bool bSaved = UPackage::SavePackage(Package, Material, *PackageFilename, SaveArgs);
	if (!bSaved)
	{
		UE_LOG(LogTemp, Error, TEXT("[VoxelSmokeMaterialBuilder] Failed to save package: %s"), *PackageFilename);
		return 1;
	}

	UE_LOG(LogTemp, Display, TEXT("[VoxelSmokeMaterialBuilder] Successfully wired and saved: %s"), *PackageFilename);
	return 0;
}
