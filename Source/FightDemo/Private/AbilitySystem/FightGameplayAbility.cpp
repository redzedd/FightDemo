// FightDemo — GameplayAbility 基底類別實作
#include "AbilitySystem/FightGameplayAbility.h"

#include "AbilitySystem/FightGameplayTags.h"

UFightGameplayAbility::UFightGameplayAbility()
{
	// 每個角色實例一份能力實例，能力可保存狀態（連段計數等）。
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// 死亡時所有能力一律不可發動（避免死後還能攻擊 / 閃避）。子類別可再加各自的封鎖標籤（如攻擊加 State.Staggered）。
	ActivationBlockedTags.AddTag(FightGameplayTags::State_Dead);
}
