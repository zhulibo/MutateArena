#include "DevEditor/Public/DevEditor.h"

#include "Editor.h"
#include "Engine/Texture.h"
#include "Framework/Notifications/NotificationManager.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptation.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "MutateArena/Maps/TeleportPortal.h"
#include "MutateArena/System/DevSetting.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "FDevEditorModule"

static bool HasPlayWorld()
{
	return GEditor->PlayWorld != nullptr;
}

static bool HasNoPlayWorld()
{
	return !HasPlayWorld();
}

static bool CanShowMaps()
{
	return HasNoPlayWorld() && !GetDefault<UDevSetting>()->EditorMaps.IsEmpty();
}

static void OpenMap_Clicked(const FString MapPath)
{
	if (ensure(MapPath.Len()))
	{
		GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(MapPath);
	}
}

static TSharedRef<SWidget> GetMapsDropdown()
{
	FMenuBuilder MenuBuilder(true, nullptr);

	for (const FSoftObjectPath& Path : GetDefault<UDevSetting>()->EditorMaps)
	{
		if (!Path.IsValid())
		{
			continue;
		}

		const FText DisplayName = FText::FromString(Path.GetAssetName());
		MenuBuilder.AddMenuEntry(
			DisplayName,
			LOCTEXT("MapTip", "Opens this map in the editor"),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateStatic(&OpenMap_Clicked, Path.ToString()),
				FCanExecuteAction::CreateStatic(&HasNoPlayWorld),
				FIsActionChecked(),
				FIsActionButtonVisible::CreateStatic(&HasNoPlayWorld)
			)
		);
	}

	return MenuBuilder.MakeWidget();
}

static void RegisterGameEditorMenus()
{
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
	FToolMenuSection& Section = Menu->AddSection("PlayGameExtensions", TAttribute<FText>(), FToolMenuInsert("Play", EToolMenuInsertType::After));

	FToolMenuEntry MapEntry = FToolMenuEntry::InitComboButton(
		"Maps",
		FUIAction(
			FExecuteAction(),
			FCanExecuteAction::CreateStatic(&HasNoPlayWorld),
			FIsActionChecked(),
			FIsActionButtonVisible::CreateStatic(&CanShowMaps)),
		FOnGetContent::CreateStatic(&GetMapsDropdown),
		LOCTEXT("Maps", "Maps"),
		LOCTEXT("MapsTip", "Dev maps"),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Level")
	);

	MapEntry.StyleNameOverride = "CalloutToolbar";

	Section.AddEntry(MapEntry);
}

static void RebuildTeleportPortalMaterialAsset()
{
	constexpr const TCHAR* MatObjectPath = TEXT("/Game/Maps/_Props/TeleportPortal/M_TeleportPortal.M_TeleportPortal");
	UMaterial* PortalMat = LoadObject<UMaterial>(nullptr, MatObjectPath);
	if (!PortalMat)
	{
		UE_LOG(LogTemp, Error, TEXT("RebuildTeleportPortalMaterial: Failed to load %s"), MatObjectPath);
		return;
	}

	PortalMat->Modify();
	PortalMat->PreEditChange(nullptr);

	UMaterialEditingLibrary::DeleteAllMaterialExpressions(PortalMat);

	// 实心无光照双面表面：写入真实深度以消除 TSR/DOF 鬼影与体素烟雾穿插问题
	PortalMat->BlendMode = BLEND_Opaque;
	PortalMat->SetShadingModel(MSM_Unlit);
	PortalMat->TwoSided = true;

	auto* PortalTexExpr = Cast<UMaterialExpressionTextureObjectParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionTextureObjectParameter::StaticClass(), -760, -340));
	PortalTexExpr->ParameterName = TEXT("PortalTex");
	PortalTexExpr->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));

	auto* ScreenPosExpr = Cast<UMaterialExpressionScreenPosition>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionScreenPosition::StaticClass(), -760, -180));

	auto* MeshUVExpr = Cast<UMaterialExpressionTextureCoordinate>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionTextureCoordinate::StaticClass(), -760, -60));
	MeshUVExpr->CoordinateIndex = 0;

	auto* PortalParamsVec = Cast<UMaterialExpressionVectorParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionVectorParameter::StaticClass(), -960, 60));
	PortalParamsVec->ParameterName = TEXT("PortalParams");
	// 默认 ActiveAlpha(B)=0，使编辑器预览与未连接状态呈现次元漩涡，运行时由 ATeleportPortal 动态驱动为 (UVScaleX, UVScaleY, ActiveAlpha, Brightness)
	PortalParamsVec->DefaultValue = FLinearColor(1.f, 1.f, 0.f, 1.f);

	auto* PortalParamsRGBA = Cast<UMaterialExpressionAppendVector>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionAppendVector::StaticClass(), -720, 80));
	PortalParamsRGBA->A.Connect(0, PortalParamsVec); // RGB
	PortalParamsRGBA->B.Connect(4, PortalParamsVec); // A

	auto* EyeAdaptExpr = Cast<UMaterialExpressionEyeAdaptation>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionEyeAdaptation::StaticClass(), -760, 220));

	auto* TimeExpr = Cast<UMaterialExpressionTime>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionTime::StaticClass(), -760, 320));

	auto* ArcColorExpr = Cast<UMaterialExpressionVectorParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionVectorParameter::StaticClass(), -760, 420));
	ArcColorExpr->ParameterName = TEXT("ArcColor");
	ArcColorExpr->DefaultValue = FLinearColor(1.0f, 0.76f, 0.20f, 1.0f);

	auto* GlowColorExpr = Cast<UMaterialExpressionVectorParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionVectorParameter::StaticClass(), -760, 600));
	GlowColorExpr->ParameterName = TEXT("GlowColor");
	GlowColorExpr->DefaultValue = FLinearColor(0.25f, 0.78f, 1.0f, 1.0f);

	auto* RimWidthExpr = Cast<UMaterialExpressionScalarParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionScalarParameter::StaticClass(), -760, 780));
	RimWidthExpr->ParameterName = TEXT("RimWidth");
	RimWidthExpr->DefaultValue = 0.14f;

	auto* WarpStrengthExpr = Cast<UMaterialExpressionScalarParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionScalarParameter::StaticClass(), -760, 880));
	WarpStrengthExpr->ParameterName = TEXT("WarpStrength");
	WarpStrengthExpr->DefaultValue = 0.022f;

	auto* FrameWidthExpr = Cast<UMaterialExpressionScalarParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionScalarParameter::StaticClass(), -760, 980));
	FrameWidthExpr->ParameterName = TEXT("FrameWidth");
	FrameWidthExpr->DefaultValue = 0.022f;

	auto* CustomExpr = Cast<UMaterialExpressionCustom>(
		UMaterialEditingLibrary::CreateMaterialExpression(PortalMat, UMaterialExpressionCustom::StaticClass(), -320, 120));
	CustomExpr->Description = TEXT("EvaluateTeleportPortal");
	CustomExpr->OutputType = CMOT_Float3;
	CustomExpr->IncludeFilePaths.Reset();
	CustomExpr->IncludeFilePaths.Add(TEXT("/MutateArena/TeleportPortal.ush"));
	CustomExpr->Code = TEXT(
		"return EvaluateTeleportPortal(\n"
		"    PortalTex, PortalTexSampler,\n"
		"    ScreenUV, MeshUV, PortalParams,\n"
		"    EyeAdaptation, Time,\n"
		"    ArcColor, GlowColor,\n"
		"    RimWidth, WarpStrength, FrameWidth\n"
		");"
	);

	CustomExpr->Inputs.Reset();
	auto AddCustomPin = [&](const TCHAR* PinName, UMaterialExpression* SourceExpr, int32 OutputIndex = 0)
	{
		FCustomInput& Pin = CustomExpr->Inputs.AddDefaulted_GetRef();
		Pin.InputName = FName(PinName);
		Pin.Input.Connect(OutputIndex, SourceExpr);
	};

	AddCustomPin(TEXT("PortalTex"), PortalTexExpr, 0);
	AddCustomPin(TEXT("ScreenUV"), ScreenPosExpr, 0); // 0 = ViewportUV
	AddCustomPin(TEXT("MeshUV"), MeshUVExpr, 0);
	AddCustomPin(TEXT("PortalParams"), PortalParamsRGBA, 0);
	AddCustomPin(TEXT("EyeAdaptation"), EyeAdaptExpr, 0);
	AddCustomPin(TEXT("Time"), TimeExpr, 0);
	AddCustomPin(TEXT("ArcColor"), ArcColorExpr, 0);
	AddCustomPin(TEXT("GlowColor"), GlowColorExpr, 0);
	AddCustomPin(TEXT("RimWidth"), RimWidthExpr, 0);
	AddCustomPin(TEXT("WarpStrength"), WarpStrengthExpr, 0);
	AddCustomPin(TEXT("FrameWidth"), FrameWidthExpr, 0);

	UMaterialEditingLibrary::ConnectMaterialProperty(CustomExpr, TEXT(""), MP_EmissiveColor);
	PortalMat->PostEditChange();
	UMaterialEditingLibrary::RecompileMaterial(PortalMat);

	UPackage* Package = PortalMat->GetOutermost();
	Package->MarkPackageDirty();

	const FString PackageFileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, PortalMat, *PackageFileName, SaveArgs);

	UE_LOG(LogTemp, Log, TEXT("RebuildTeleportPortalMaterial: Rebuilt and saved M_TeleportPortal (%s) -> %s"),
		*PackageFileName, bSaved ? TEXT("OK") : TEXT("SaveFailed"));

	if (FSlateApplication::IsInitialized())
	{
		FNotificationInfo Info(bSaved
			? LOCTEXT("PortalMatRebuilt", "M_TeleportPortal 已自动完成节点配置并保存！")
			: LOCTEXT("PortalMatRebuildDirty", "M_TeleportPortal 已自动配置（请手动保存资产）"));
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
}

void FDevEditorModule::StartupModule()
{
	if (!IsRunningGame())
	{
		ATeleportPortal::OnRebuildPortalMaterial.BindStatic(&RebuildTeleportPortalMaterialAsset);

		RebuildPortalMatCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("Portal.RebuildMaterial"),
			TEXT("Automatically rebuilds and saves /Game/Maps/_Props/TeleportPortal/M_TeleportPortal using /MutateArena/TeleportPortal.ush"),
			FConsoleCommandDelegate::CreateStatic(&RebuildTeleportPortalMaterialAsset),
			ECVF_Default
		);

		if (FSlateApplication::IsInitialized())
		{
			ToolMenusHandle = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterGameEditorMenus));
		}
	}
}

void FDevEditorModule::ShutdownModule()
{
	ATeleportPortal::OnRebuildPortalMaterial.Unbind();

	if (RebuildPortalMatCmd)
	{
		IConsoleManager::Get().UnregisterConsoleObject(RebuildPortalMatCmd);
		RebuildPortalMatCmd = nullptr;
	}

	if (UObjectInitialized() && ToolMenusHandle.IsValid())
	{
		UToolMenus::UnRegisterStartupCallback(ToolMenusHandle);
	}
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FDevEditorModule, DevEditor);
