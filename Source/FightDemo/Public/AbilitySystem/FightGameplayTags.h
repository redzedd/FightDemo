// FightDemo — 原生 GameplayTag 宣告（權威來源）
// 由 Claude 維護。新增 / 修改請同步更新 CLAUDE.md §7.1 與命名對照表。
#pragma once

#include "NativeGameplayTags.h"

// 所有原生標籤集中在此命名空間，程式各處用 FightGameplayTags::Xxx 取用。
namespace FightGameplayTags
{
	// --- 能力 Ability.* ---
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack_Light);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack_Heavy);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Dodge);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Block);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Parry);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Boss_LightCombo);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Boss_JumpSlam);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Boss_Charge);

	// --- 狀態 State.*（能力啟用時授予 / 由 GameplayEffect 授予）---
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attacking);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Blocking);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Parrying);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invincible);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Staggered);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dodging);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_PerfectDodge); // 完美閃避窗（閃避起手極短時間；攻擊在此窗內被無敵幀擋掉＝完美閃避成功）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_KnockedDown);  // 重受擊倒地序列中（飛出→倒地Loop→起身）：擋攻擊與閃避，且不再播新受擊
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_HitReactCommitted); // 輕受擊起手「短暫禁止打斷窗」：此窗內連閃避都不能取消受擊（窗過後才可用閃避打斷）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Boss_Phase2);

	// --- 冷卻 Cooldown.*（由能力的 Cooldown GameplayEffect 授予；BT 也可粗略參考）---
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Attack_Light);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Attack_Heavy);

	// --- 資料 Data.*（SetByCaller 數值）---
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_HitReact); // SetByCaller 帶「受擊類型」(0=Light,1=Heavy)，由攻擊 notify 設、受擊方讀

	// --- 事件 Event.*（Montage 送給能力的 GameplayEvent）---
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Montage_Hit);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Parry);

	// --- GameplayCue.*（命中 / 格擋等表演：VFX/SFX/震動）---
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Hit_Flesh);
}
