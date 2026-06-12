// FightDemo — 原生 GameplayTag 定義
#include "AbilitySystem/FightGameplayTags.h"

namespace FightGameplayTags
{
	// 能力
	UE_DEFINE_GAMEPLAY_TAG(Ability_Attack_Light, "Ability.Attack.Light");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Attack_Heavy, "Ability.Attack.Heavy");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Dodge, "Ability.Dodge");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Block, "Ability.Block");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Parry, "Ability.Parry");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Boss_LightCombo, "Ability.Boss.LightCombo");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Boss_JumpSlam, "Ability.Boss.JumpSlam");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Boss_Charge, "Ability.Boss.Charge");

	// 狀態
	UE_DEFINE_GAMEPLAY_TAG(State_Attacking, "State.Attacking");
	UE_DEFINE_GAMEPLAY_TAG(State_Blocking, "State.Blocking");
	UE_DEFINE_GAMEPLAY_TAG(State_Parrying, "State.Parrying");
	UE_DEFINE_GAMEPLAY_TAG(State_Invincible, "State.Invincible");
	UE_DEFINE_GAMEPLAY_TAG(State_Staggered, "State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Dodging, "State.Dodging");
	UE_DEFINE_GAMEPLAY_TAG(State_PerfectDodge, "State.PerfectDodge");
	UE_DEFINE_GAMEPLAY_TAG(State_KnockedDown, "State.KnockedDown");
	UE_DEFINE_GAMEPLAY_TAG(State_HitReactCommitted, "State.HitReactCommitted");
	UE_DEFINE_GAMEPLAY_TAG(State_Boss_Phase2, "State.Boss.Phase2");

	// 冷卻
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Attack_Light, "Cooldown.Attack.Light");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Attack_Heavy, "Cooldown.Attack.Heavy");

	// 資料
	UE_DEFINE_GAMEPLAY_TAG(Data_Damage, "Data.Damage");
	UE_DEFINE_GAMEPLAY_TAG(Data_HitReact, "Data.HitReact");

	// 事件
	UE_DEFINE_GAMEPLAY_TAG(Event_Montage_Hit, "Event.Montage.Hit");
	UE_DEFINE_GAMEPLAY_TAG(Event_Parry, "Event.Parry");

	// GameplayCue
	UE_DEFINE_GAMEPLAY_TAG(GameplayCue_Hit_Flesh, "GameplayCue.Hit.Flesh");
}
