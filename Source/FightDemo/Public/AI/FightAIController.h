// FightDemo — Boss AIController：佔據時執行指定的 Behavior Tree。
// 預設「等 Boss 開場演出結束(OnCombatStart)才啟動 BT」（魂系：開場前 Boss 不動）；
// 關掉 bRequireCombatStart 則佔據後立即啟動（方便單獨測試追擊，不必觸發整段開場）。
#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "FightAIController.generated.h"

class UBehaviorTree;

UCLASS()
class FIGHTDEMO_API AFightAIController : public AAIController
{
	GENERATED_BODY()

public:
	virtual void OnPossess(APawn* InPawn) override;

protected:
	// 設計師在 BP_BossAIController 的 Class Defaults 指派 BT_Boss。
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;

	// true＝等 Boss EncounterComponent 的 OnCombatStart（開場演出全部跑完）才啟動 BT。
	// false＝佔據後立即啟動 BT（debug：單獨測追擊不必觸發開場）。非 Boss pawn 一律立即啟動。
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	bool bRequireCombatStart = true;

	// 綁到 Boss EncounterComponent 的 OnCombatStart；演出結束時啟動 BT（一次性，啟動後自行解綁）。
	UFUNCTION()
	void HandleCombatStart();

private:
	// 實際執行 BT（有指定 BehaviorTreeAsset 才跑）。
	void StartBehaviorTree();
};
