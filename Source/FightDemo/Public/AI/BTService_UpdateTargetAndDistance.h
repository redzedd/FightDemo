// FightDemo — Boss BTService：每 Tick 更新「鎖定目標」與「距離」到 Blackboard。
// 單機單人 → 目標固定取 Player 0。把目標寫入 TargetActor、距離寫入 DistanceToTarget、視線寫入 bCanSeeTarget。
// ⚠️ Blackboard key 名稱預設對齊 CLAUDE.md §8 契約（TargetActor / DistanceToTarget / bCanSeeTarget），
//    設計師在 BB_Boss 建「同名、同型別」的 key，否則無聲失效。
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "BTService_UpdateTargetAndDistance.generated.h"

UCLASS()
class FIGHTDEMO_API UBTService_UpdateTargetAndDistance : public UBTService
{
	GENERATED_BODY()

public:
	UBTService_UpdateTargetAndDistance();

protected:
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;

	// 寫入「目標 Actor」（Object，base class Actor）。
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetActorKey;

	// 寫入「與目標距離」（Float）。無目標時寫 -1。
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector DistanceToTargetKey;

	// 寫入「是否看得到目標」（Bool）。bUpdateLineOfSight 關閉時不寫。
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector CanSeeTargetKey;

	// 是否做視線檢查（寫 bCanSeeTarget）。基本追擊可不檢查、永遠追；之後做「看不到就走回/搜尋」再用。
	UPROPERTY(EditAnywhere, Category = "AI")
	bool bUpdateLineOfSight = true;
};
