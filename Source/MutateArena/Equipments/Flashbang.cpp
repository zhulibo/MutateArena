#include "Flashbang.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "Camera/CameraComponent.h"
#include "Data/EquipmentAsset.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MetaSoundSource.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "MutateArena/Characters/Components/OverheadWidget.h"
#include "MutateArena/Characters/Components/ScreenEffectComponent.h"
#include "MutateArena/Characters/Data/CharacterAsset.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/WidgetComponent.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/System/GameplayTags.h"

AFlashbang::AFlashbang()
{
}

void AFlashbang::BeginPlay()
{
	Super::BeginPlay();

	FragFlashbang = EquipmentAsset->FindFragmentByClass<UFragFlashbang>();
	check(FragFlashbang);
}

void AFlashbang::ThrowOut()
{
	Super::ThrowOut();

	if (HasAuthority())
	{
		const float SoundDelay = FragThrowable->FuseTime - FragFlashbang->SoundLeadTime;
		if (SoundDelay > 0.f)
		{
			FTimerHandle TimerHandleSound;
			GetWorldTimerManager().SetTimer(TimerHandleSound, this, &ThisClass::ServerPlaySound, SoundDelay);
		}
		else
		{
			ServerPlaySound();
		}

		if (FragThrowable->FuseTime > 0.f)
		{
			FTimerHandle TimerHandleExplode;
			GetWorldTimerManager().SetTimer(TimerHandleExplode, this, &ThisClass::ServerExplode, FragThrowable->FuseTime);
		}
		else
		{
			ServerExplode();
		}
	}
}

void AFlashbang::ServerPlaySound()
{
	MulticastPlaySound();
}

void AFlashbang::MulticastPlaySound_Implementation()
{
	if (FragThrowable->ExplodeSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FragThrowable->ExplodeSound, GetActorLocation());
	}
}

void AFlashbang::ServerExplode()
{
	MulticastExplode();

	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}

	// 延迟销毁，保证多播RPC顺利到达且特效播放完毕
	SetLifeSpan(2.0f);
}

void AFlashbang::MulticastExplode_Implementation()
{
	// 播放闪光特效
	if (FragThrowable->ExplodeEffect)
	{
		ExplodeEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			FragThrowable->ExplodeEffect,
			GetActorLocation(),
			GetActorRotation()
		);
	}
	
	ABaseGameState* BaseGameState = GetWorld()->GetGameState<ABaseGameState>();

	if (APlayerController* LocalPC = GetWorld()->GetFirstPlayerController())
	{
		ABaseCharacter* LocalCharacter = Cast<ABaseCharacter>(LocalPC->GetPawn());
		if (!LocalCharacter || !LocalCharacter->Camera) return;

		// 仅当该本地玩家在爆炸半径内时，才进行检测和应用
		float Distance = LocalCharacter->GetDistanceTo(this);
				
		float FinalRadius = FragFlashbang->Radius;
		float FinalMaxFlashTime = FragFlashbang->MaxFlashTime;
		float FinalMaxCapTime = FragFlashbang->MaxCapTime;
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(LocalCharacter))
		{
			if (ASC->HasMatchingGameplayTag(TAG_STATE_DNA_EnhancedVision))
			{
				FinalRadius *= 1.1f; 
				FinalMaxFlashTime *= 1.1f; 
				FinalMaxCapTime *= 1.1f; 
			}
		}
		
		if (Distance <= FinalRadius)
		{
			// 射线检测是否有阻挡
			FHitResult HitResult;
			FCollisionQueryParams QueryParams;
			QueryParams.AddIgnoredActor(this); // 忽略震撼弹自身
			
			TArray<AActor*> AllPlayers;
			if (BaseGameState)
			{
				for (APlayerState* PS : BaseGameState->PlayerArray)
				{
					if (PS && PS->GetPawn())
					{
						AllPlayers.Add(PS->GetPawn());
					}
				}
			}
			QueryParams.AddIgnoredActors(AllPlayers);
			if (BaseGameState)
			{
				QueryParams.AddIgnoredActors(BaseGameState->AllEquipments);
			}

			bool bHit = GetWorld()->LineTraceSingleByChannel(
				HitResult,
				GetActorLocation(),
				LocalCharacter->Camera->GetComponentLocation(),
				ECollisionChannel::ECC_Visibility,
				QueryParams
			);

			// 如果没有阻挡，才被致盲
			if (!bHit)
			{
				FVector A = LocalCharacter->Camera->GetForwardVector();
				FVector B = GetActorLocation() - LocalCharacter->Camera->GetComponentLocation();
				A.Normalize();
				B.Normalize();
				float DotProduct = FVector::DotProduct(A, B);
				DotProduct = FMath::Clamp(DotProduct, -1.f, 1.f);
				float AngleInRadians = FMath::Acos(DotProduct);
				float Angle = FMath::RadiansToDegrees(AngleInRadians);
				
				LocalCharacter->ScreenEffectComp->ApplyFlashbangEffect(
					FinalRadius, 
					FinalMaxFlashTime, 
					FinalMaxCapTime, 
					GetWorld()->GetTimeSeconds(), 
					Distance, 
					Angle
				);

				// 隐藏所有其他玩家的 OverheadWidget
				float Speed = 1 / (FMath::Clamp(1.0f - Distance / FinalRadius, .5f, 1.f) * FinalMaxCapTime);
				for (AActor* Player : AllPlayers)
				{
					if (ABaseCharacter* PlayerCharacter = Cast<ABaseCharacter>(Player))
					{
						if (UWidgetComponent* OverheadWidget = PlayerCharacter->OverheadWidget)
						{
							if (UOverheadWidget* OverheadWidgetClass = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject()))
							{
								OverheadWidgetClass->PlayFlashbangEffect(Speed);
							}
						}
					}
				}

				TWeakObjectPtr<AFlashbang> WeakThis = this;
				TWeakObjectPtr<ABaseCharacter> WeakCharacter = LocalCharacter;
				GetWorldTimerManager().SetTimerForNextTick([WeakThis, WeakCharacter]()
				{
					if (WeakThis.IsValid() && WeakCharacter.IsValid() && WeakCharacter->SceneCapture)
					{
						WeakCharacter->SceneCapture->CaptureScene();
					}
				});
			}
		}
	}
}
