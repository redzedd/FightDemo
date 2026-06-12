// FightDemo — Boss AIController 實作
#include "AI/FightAIController.h"

#include "BehaviorTree/BehaviorTree.h"
#include "Characters/FightBossCharacter.h"
#include "Encounter/FightBossEncounterComponent.h"

void AFightAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// 開場前不動：佔據的是 Boss 且要求等開場 → 綁 OnCombatStart，等整段演出結束才跑 BT。
	if (bRequireCombatStart)
	{
		if (AFightBossCharacter* Boss = Cast<AFightBossCharacter>(InPawn))
		{
			if (UFightBossEncounterComponent* Encounter = Boss->GetEncounterComponent())
			{
				if (Encounter->IsCombatActive())
				{
					// 已在戰鬥中（例如重新佔據）→ 直接啟動。
					StartBehaviorTree();
				}
				else
				{
					Encounter->OnCombatStart.AddDynamic(this, &AFightAIController::HandleCombatStart);
				}
				return;
			}
		}
	}

	// 非 Boss / 不要求等開場 → 立即啟動。
	StartBehaviorTree();
}

void AFightAIController::HandleCombatStart()
{
	// 一次性：啟動前先解綁，避免重複觸發。
	if (AFightBossCharacter* Boss = Cast<AFightBossCharacter>(GetPawn()))
	{
		if (UFightBossEncounterComponent* Encounter = Boss->GetEncounterComponent())
		{
			Encounter->OnCombatStart.RemoveDynamic(this, &AFightAIController::HandleCombatStart);
		}
	}
	StartBehaviorTree();
}

void AFightAIController::StartBehaviorTree()
{
	// 直接在此執行 BT；BP 端不要再 Run Behavior Tree，否則會跑兩次。
	if (BehaviorTreeAsset)
	{
		RunBehaviorTree(BehaviorTreeAsset);
	}
}
