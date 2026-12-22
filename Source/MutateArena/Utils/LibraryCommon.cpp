#include "LibraryCommon.h"

#include "ObfuscateWords.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Internationalization/Culture.h"
#include "Internationalization/StringTable.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/Storage/SaveGameSetting.h"
#include "MutateArena/System/Storage/StorageSubsystem.h"
#include "Kismet/KismetMathLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"

FString ULibraryCommon::GetProjectVersion()
{
	FString ProjectVersion;
	GConfig->GetString(
		TEXT("/Script/EngineSettings.GeneralProjectSettings"),
		TEXT("ProjectVersion"),
		ProjectVersion,
		GGameIni
	);
	return ProjectVersion;
}

int32 ULibraryCommon::GetBloodParticleCount(float Damage)
{
	return UKismetMathLibrary::MapRangeClamped(Damage, 1, 100, 1, 10);
}

FString ULibraryCommon::GetFormatTime(int32 CountdownTime)
{
	if (CountdownTime < 0) CountdownTime = 0;
	
	int32 Minutes = FMath::FloorToInt(CountdownTime / 60.f);
	int32 Seconds = CountdownTime - Minutes * 60;
	return  FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds);
}

FString ULibraryCommon::GetNowFormatTime()
{
	FDateTime Time = FDateTime::Now();
	int32 Hour = Time.GetHour();
	int32 Minute = Time.GetMinute();
	int32 Second = Time.GetSecond();
	return FString::Printf(TEXT("%02d:%02d:%02d"), Hour, Minute, Second);
}

FString ULibraryCommon::GetHashPrefix(const FString& Name)
{
	// 会话级随机盐：AdjNoun 称呼在每次重开游戏后随机变化，同一会话内保持一致，方便队友称呼
	static const uint32 SessionSalt = FMath::Rand();
	const uint32 NameHash = FCrc::StrCrc32(*Name, SessionSalt);

	const int32 AdjIndex = NameHash % ObfuscateDict::Adjectives.Num();
	const int32 NounIndex = (NameHash / ObfuscateDict::Adjectives.Num()) % ObfuscateDict::Nouns.Num();

	return ObfuscateDict::Adjectives[AdjIndex] + ObfuscateDict::Nouns[NounIndex];
}

FString ULibraryCommon::ObfuscateName(const FString& Name, const UObject* Context)
{
	if (Context == nullptr || Name.IsEmpty()) return Name;

	UWorld* World = Context->GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (!GameInstance) return Name;

	UStorageSubsystem* StorageSubsystem = GameInstance->GetSubsystem<UStorageSubsystem>();
	// 已开启混淆
	if (!StorageSubsystem || !StorageSubsystem->CacheSetting || !StorageSubsystem->CacheSetting->bObfuscateName)
	{
		return Name;
	}

	// 优先比对本地 PlayerState（兼容 PIE / 离线），再回退 EOS 昵称
	if (APlayerController* LocalPC = World->GetFirstPlayerController())
	{
		if (APlayerState* LocalPS = LocalPC->PlayerState)
		{
			if (LocalPS->GetPlayerName() == Name)
			{
				return Name;
			}
		}
	}
	if (UEOSSubsystem* EOSSubsystem = GameInstance->GetSubsystem<UEOSSubsystem>())
	{
		if (EOSSubsystem->GetPlayerName() == Name)
		{
			return Name;
		}
	}

	// 静态缓存
	static TMap<FString, FString> ObfuscatedNameCache;
	if (ObfuscatedNameCache.Num() > 1000)
	{
		ObfuscatedNameCache.Empty();
	}

	if (const FString* CachedName = ObfuscatedNameCache.Find(Name))
	{
		return *CachedName;
	}

	const FString ResultName = FString::Printf(TEXT("%s_%s"), *GetHashPrefix(Name), *ObfuscateText(Name));
	ObfuscatedNameCache.Add(Name, ResultName);
	return ResultName;
}

FString ULibraryCommon::ObfuscateServerName(const FString& Msg, const UObject* Context)
{
	if (Context && Context->GetWorld() && Context->GetWorld()->GetGameInstance())
	{
		if (UStorageSubsystem* StorageSubsystem = Context->GetWorld()->GetGameInstance()->GetSubsystem<UStorageSubsystem>())
		{
			if (StorageSubsystem->CacheSetting && StorageSubsystem->CacheSetting->bObfuscateName)
			{
				return ObfuscateText(Msg);
			}
		}
	}

	return Msg;
}

FString ULibraryCommon::ObfuscateTextChat(const FString& Msg, const UObject* Context)
{
	if (Context && Context->GetWorld() && Context->GetWorld()->GetGameInstance())
	{
		if (UStorageSubsystem* StorageSubsystem = Context->GetWorld()->GetGameInstance()->GetSubsystem<UStorageSubsystem>())
		{
			if (StorageSubsystem->CacheSetting && StorageSubsystem->CacheSetting->bObfuscateTextChat)
			{
				return ObfuscateText(Msg);
			}
		}
	}

	return Msg;
}

FString ULibraryCommon::ObfuscateText(const FString& Text)
{
	FString ObfuscatedString;
	ObfuscatedString.Reserve(Text.Len() + 4);
	static constexpr TCHAR ReplacementTable[] = TEXT("~!@#$%^&*()+={}|[]<>?/:");
	static constexpr uint32 TableSize = UE_ARRAY_COUNT(ReplacementTable) - 1;

	for (TCHAR Character : Text)
	{
		const uint32 TableIndex = static_cast<uint32>(Character) % TableSize;
		ObfuscatedString.AppendChar(ReplacementTable[TableIndex]);
	}

	return ObfuscatedString + FString::FromInt(Text.Len());
}

FString ULibraryCommon::GetLanguage()
{
	FCulturePtr CurCulture = FInternationalization::Get().GetCurrentCulture();

	if (CurCulture.IsValid())
	{
		return CurCulture->GetName();
	}

	return TEXT("en");
}

FText ULibraryCommon::GetLocalizedCommonText(const UObject* Context, const FString& Key)
{
	if (Context && Context->GetWorld() && Context->GetWorld()->GetGameInstance())
	{
		if (UAssetSubsystem* AssetSubsystem = Context->GetWorld()->GetGameInstance()->GetSubsystem<UAssetSubsystem>())
		{
			if (AssetSubsystem->CommonAsset && AssetSubsystem->CommonAsset->ST_Common)
			{
				FText TableText = FText::FromStringTable(AssetSubsystem->CommonAsset->ST_Common->GetStringTableId(), Key);
				if (!TableText.IsEmpty())
				{
					return TableText;
				}
			}
		}
	}

	return FText::FromString(Key);
}
