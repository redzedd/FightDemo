// FightDemo — Boss 開場觸發器 實作
#include "Encounter/FightBossEncounterTrigger.h"

#include "Encounter/FightBossEncounterComponent.h"
#include "Characters/FightPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h" // TActorIterator

AFightBossEncounterTrigger::AFightBossEncounterTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	RootComponent = TriggerBox;
	TriggerBox->SetBoxExtent(FVector(300.f, 300.f, 200.f)); // 預設大小，設計師在關卡縮放
	// 只當觸發用：對 Pawn 重疊、其他忽略；不阻擋移動。
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerBox->SetGenerateOverlapEvents(true);
}

void AFightBossEncounterTrigger::BeginPlay()
{
	Super::BeginPlay();

	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &AFightBossEncounterTrigger::OnTriggerOverlap);
	}
}

AActor* AFightBossEncounterTrigger::ResolveBoss() const
{
	// 指定優先。
	if (Boss)
	{
		return Boss;
	}

	// 留空 → 自動找場上第一個帶 EncounterComponent 的角色。
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->FindComponentByClass<UFightBossEncounterComponent>())
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void AFightBossEncounterTrigger::OnTriggerOverlap(UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/, bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	// 一次性 + 只有玩家能觸發。
	if (bFired || !OtherActor || !OtherActor->IsA(AFightPlayerCharacter::StaticClass()))
	{
		return;
	}

	AActor* BossActor = ResolveBoss();
	if (!BossActor)
	{
		return;
	}

	if (UFightBossEncounterComponent* Encounter = BossActor->FindComponentByClass<UFightBossEncounterComponent>())
	{
		bFired = true;
		Encounter->StartEncounter(IntroCamera);
	}
}
