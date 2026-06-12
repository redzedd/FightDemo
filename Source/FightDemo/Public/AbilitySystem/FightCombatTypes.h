// FightDemo — 戰鬥共用列舉（避免 AnimNotify 與角色基底互相 include 大檔）
#pragma once

#include "CoreMinimal.h"
#include "FightCombatTypes.generated.h"

/**
 * 受擊反應類型：決定被打到時播「輕受擊（小硬直）」還是「重受擊（擊飛倒地→起身）」。
 * 由攻擊方的 ANS_MeleeHitTrace 指定，透過傷害 GE 的 SetByCaller(Data.HitReact) 傳給受擊方。
 */
UENUM(BlueprintType)
enum class EFightHitReactType : uint8
{
	Light UMETA(DisplayName = "Light 輕受擊（小硬直，可被閃避打斷）"),
	Heavy UMETA(DisplayName = "Heavy 重受擊（面向來向→反向飛出→倒地Loop→起身）")
};
