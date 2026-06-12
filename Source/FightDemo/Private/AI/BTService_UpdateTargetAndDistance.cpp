// FightDemo — Boss BTService：更新目標與距離 實作
#include "AI/BTService_UpdateTargetAndDistance.h"

#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Characters/FightCharacterBase.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"

UBTService_UpdateTargetAndDistance::UBTService_UpdateTargetAndDistance()
{
	NodeName = TEXT("Update Target And Distance");

	// 每 0.1s 更新一次（不必每幀；MoveTo 自會持續逼近）。
	Interval = 0.1f;
	RandomDeviation = 0.f;
	bNotifyTick = true;
	bTickIntervals = true;

	// 預設 key 名稱對齊 §8 契約（設計師在 BB_Boss 建同名 key 即自動對上）。
	TargetActorKey.SelectedKeyName = TEXT("TargetActor");
	DistanceToTargetKey.SelectedKeyName = TEXT("DistanceToTarget");
	CanSeeTargetKey.SelectedKeyName = TEXT("bCanSeeTarget");

	// 限定可選 key 的型別（編輯器下拉只列出對的型別 key，避免接錯）。
	TargetActorKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_UpdateTargetAndDistance, TargetActorKey), AActor::StaticClass());
	DistanceToTargetKey.AddFloatFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_UpdateTargetAndDistance, DistanceToTargetKey));
	CanSeeTargetKey.AddBoolFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_UpdateTargetAndDistance, CanSeeTargetKey));
}

void UBTService_UpdateTargetAndDistance::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

	UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AAIController* AICon = OwnerComp.GetAIOwner();
	if (!BB || !AICon)
	{
		return;
	}

	APawn* SelfPawn = AICon->GetPawn();

	// 目標＝玩家 0（單機單人）。玩家死亡 → 視同無目標（清空）。
	ACharacter* PlayerChar = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (AFightCharacterBase* AsFightChar = Cast<AFightCharacterBase>(PlayerChar))
	{
		if (AsFightChar->IsDead())
		{
			PlayerChar = nullptr;
		}
	}

	BB->SetValueAsObject(TargetActorKey.SelectedKeyName, PlayerChar);

	if (PlayerChar && SelfPawn)
	{
		const float Dist = FVector::Dist(SelfPawn->GetActorLocation(), PlayerChar->GetActorLocation());
		BB->SetValueAsFloat(DistanceToTargetKey.SelectedKeyName, Dist);

		if (bUpdateLineOfSight)
		{
			BB->SetValueAsBool(CanSeeTargetKey.SelectedKeyName, AICon->LineOfSightTo(PlayerChar));
		}
	}
	else
	{
		// 無目標：距離寫 -1（BT 可用「距離 < 0」判斷沒目標），視線寫 false。
		BB->SetValueAsFloat(DistanceToTargetKey.SelectedKeyName, -1.f);
		if (bUpdateLineOfSight)
		{
			BB->SetValueAsBool(CanSeeTargetKey.SelectedKeyName, false);
		}
	}
}
