#include "SmokeBlocker.h"
#include "Components/SphereComponent.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Equipments/Smoke.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Chemistry/ChemistryComponent.h"

ASmokeBlocker::ASmokeBlocker()
{
	PrimaryActorTick.bCanEverTick = false;

	SmokeBlockerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("SmokeBlockerSphere"));
	RootComponent = SmokeBlockerSphere;
	SmokeBlockerSphere->SetSphereRadius(400.f);

	// 设置碰撞：阻挡视线 UOverheadWidget，同时接入 ECC::Chemistry 通道供灭火/炸散/穿烟交互
	SmokeBlockerSphere->SetCollisionObjectType(ECC::Chemistry);
	SmokeBlockerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SmokeBlockerSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	SmokeBlockerSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SmokeBlockerSphere->SetCollisionResponseToChannel(ECC::Chemistry, ECR_Overlap);
	SmokeBlockerSphere->SetCollisionResponseToChannel(ECC::Projectile, ECR_Overlap);
	SmokeBlockerSphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	SmokeBlockerSphere->SetGenerateOverlapEvents(true);

	ChemistryComp = CreateDefaultSubobject<UChemistryComponent>(TEXT("ChemistryComp"));
	ChemistryComp->ElementTags.AddTag(TAG_CHEM_ELEMENT_SMOKE);

	Tags.Add(ActorTags::SmokeActor);
}

void ASmokeBlocker::BeginPlay()
{
	Super::BeginPlay();

	if (ChemistryComp)
	{
		ChemistryComp->BindVolume(SmokeBlockerSphere);
		ChemistryComp->OnReaction.AddDynamic(this, &ThisClass::OnChemistryReaction);
		// 烟雾直接生成在火堆上时当帧即刻评估灭火
		ChemistryComp->EvaluateCurrentOverlaps();
	}
}

void ASmokeBlocker::OnChemistryReaction(const FChemistryReactionContext& Context)
{
	if (Context.ReactionTag.MatchesTag(TAG_CHEM_REACTION_DISPERSE))
	{
		if (ASmoke* OwnerSmoke = Cast<ASmoke>(GetOwner()))
		{
			OwnerSmoke->ServerDisperse();
		}
		else
		{
			Destroy();
		}
		return;
	}

	if (Context.ReactionTag.MatchesTag(TAG_CHEM_REACTION_PIERCE))
	{
		// 预留给后续体素烟雾接管子弹穿烟打洞（Context 携带 Origin / Direction / Radius / Intensity）
		return;
	}
}
