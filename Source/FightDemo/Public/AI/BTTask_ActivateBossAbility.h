// FightDemo — Boss BTTask：在範圍內「從多招裡加權隨機挑一招」GAS 能力（近戰攻擊）發動，並等它演完才結束。
// 設計（給 BT-driven Boss 攻擊用）：
//   - 設計師在 BT_Boss 放這個 Task，在 Attacks 陣列填 2~3 招：每招指定能力類別 + 適用距離區間 + 權重 + 自己的冷卻。
//   - 每次執行：篩出「距離在區間內、且自己冷卻好」的招 → 依權重隨機挑一招發動；都不符合 / 全域冷卻中 → Task 失敗
//     （Selector 落空，Boss 繼續靠 C++ 追擊喬位）。
//   - 發動後保持 InProgress，每 tick 輪詢能力是否還 active；能力結束 → 起「該招冷卻 + 全域冷卻」→ Succeeded。
//   - 相容舊設定：Attacks 留空時，退回用底下的單一 AbilityClass / AcceptableRange（舊行為）。
// 啟用方式刻意用「能力類別」而非 AssetTag（避開 dodge 踩過的「BP 重新實例化掉 AssetTags → 靜默失效」雷）。
// ⚠️ bCreateNodeInstance=true：用成員變數保存「各招冷卻 / 進行中 spec」跨次執行（單一 Boss 同時只有一個執行中）。
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "BTTask_ActivateBossAbility.generated.h"

class UGameplayAbility;
class UAbilitySystemComponent;

/** Boss 一招攻擊的設定：能力 + 適用距離區間 + 加權隨機權重 + 該招冷卻。 */
USTRUCT(BlueprintType)
struct FBossAttackOption
{
	GENERATED_BODY()

	// 這招要啟用的能力類別（如 GA_Boss_Combo / GA_Boss_Heavy / GA_Boss_Lunge）。
	// ⚠️ 必須也在 BP_BossCharacter 的 DefaultAbilities 授予，否則找不到 spec → 這招永遠選不到。
	UPROPERTY(EditAnywhere, Category = "Attack")
	TSubclassOf<UGameplayAbility> AbilityClass;

	// 適用距離下限（cm）：與目標距離 ≥ 此值才會被選（近身招設 0、需要拉開才用的招設大一點）。
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0.0"))
	float MinRange = 0.f;

	// 適用距離上限（cm）：與目標距離 ≤ 此值才會被選。0 = 無上限。
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0.0"))
	float MaxRange = 250.f;

	// 加權隨機權重：同時符合條件的招式裡，被選中的相對機率（2 = 兩倍於 1 的招）。0 = 停用這招。
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0.0"))
	float Weight = 1.f;

	// 這招自己的冷卻（秒）：用完後這招要等這麼久才能再被選（不影響別招）。重招設長、輕招設短。
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0.0"))
	float Cooldown = 3.f;
};

UCLASS()
class FIGHTDEMO_API UBTTask_ActivateBossAbility : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTask_ActivateBossAbility();

protected:
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual FString GetStaticDescription() const override;

	// Boss 的攻擊清單（2~3 招）：每招各自的距離區間 / 權重 / 冷卻。留空＝退回用底下單一 AbilityClass（舊行為）。
	UPROPERTY(EditAnywhere, Category = "Ability")
	TArray<FBossAttackOption> Attacks;

	// 目標 Blackboard key（Object/Actor）。用來算距離門檻。留空 / 找不到 → 退回 Player 0（單機單人）。
	UPROPERTY(EditAnywhere, Category = "Ability")
	FBlackboardKeySelector TargetKey;

	// 【相容舊設定】Attacks 留空時才用：單一招能力類別。⚠️ 須也在 DefaultAbilities 授予。
	UPROPERTY(EditAnywhere, Category = "Ability|Legacy")
	TSubclassOf<UGameplayAbility> AbilityClass;

	// 【相容舊設定】Attacks 留空時才用：單一招的距離上限（cm）。0 = 不檢查距離。
	UPROPERTY(EditAnywhere, Category = "Ability|Legacy", meta = (ClampMin = "0.0"))
	float AcceptableRange = 250.f;

	// 全域冷卻（秒）：發動「任何一招」之後，這段時間內整個 Task 不再發動 → 給玩家反擊空檔（souls 手感）。與各招自己的冷卻疊加。
	UPROPERTY(EditAnywhere, Category = "Ability", meta = (ClampMin = "0.0"))
	float PostAttackCooldown = 1.5f;

	// 安全上限（秒）：能力萬一沒正常結束（卡住），超過此時間就強制取消它、解開 Task。0 = 不設上限。
	UPROPERTY(EditAnywhere, Category = "Ability", meta = (ClampMin = "0.0"))
	float MaxAttackDuration = 6.f;

private:
	// 取得 Boss 的 ASC（owner pawn 走 IAbilitySystemInterface）。
	UAbilitySystemComponent* GetASC(UBehaviorTreeComponent& OwnerComp) const;

	// 解析目標：先讀 TargetKey（依名稱，免 ResolveSelectedKey）、找不到退回 Player 0。
	AActor* ResolveTarget(UBehaviorTreeComponent& OwnerComp) const;

	// 取「有效攻擊清單」：Attacks 非空回它；否則用 Legacy 欄位合成一招。
	TArray<FBossAttackOption> GetEffectiveAttacks() const;

	// 在 ASC 找到該能力類別「已授予」的 spec handle（沒授予回無效 handle）。
	FGameplayAbilitySpecHandle FindGrantedSpec(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayAbility> Class) const;

	// 進行中能力的 spec handle（每次執行設定；TickTask 輪詢它是否還 active）。
	FGameplayAbilitySpecHandle ActiveSpecHandle;

	// 本次發動的是哪一招（有效清單的 index）；結束時用它設該招冷卻。-1 = 無。
	int32 ActiveAttackIndex = -1;

	// 各招「下次可用的世界時間」（index 對齊有效清單；< 此值＝該招冷卻中）。lazily 配置。
	TArray<float> NextAttackTimes;

	// 本次攻擊已等待時間（對 MaxAttackDuration 安全上限）。
	float ElapsedTime = 0.f;

	// 全域下次可發動時間（< 此值＝全域冷卻中）。
	float NextActivationTime = 0.f;
};
