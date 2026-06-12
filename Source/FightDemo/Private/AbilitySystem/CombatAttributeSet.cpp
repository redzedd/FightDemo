// FightDemo — 戰鬥屬性集實作
#include "AbilitySystem/CombatAttributeSet.h"

#include "GameplayEffectExtension.h" // FGameplayEffectModCallbackData 完整定義
#include "Characters/FightCharacterBase.h"
#include "AbilitySystem/FightGameplayTags.h"
#include "AbilitySystem/FightCombatTypes.h"

UCombatAttributeSet::UCombatAttributeSet()
{
	// 安全預設值；正式數值由 GE_InitStats 覆寫。
	InitHealth(100.f);
	InitMaxHealth(100.f);
	InitStamina(100.f);
	InitMaxStamina(100.f);
	InitPoise(100.f);
	InitMaxPoise(100.f);
	InitDamage(0.f);
}

void UCombatAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxStamina());
	}
	else if (Attribute == GetPoiseAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxPoise());
	}
}

void UCombatAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetDamageAttribute())
	{
		// 取出傷害值並歸零 meta 屬性，再轉換成實際扣血。
		const float LocalDamage = GetDamage();
		SetDamage(0.f);
		if (LocalDamage > 0.f)
		{
			AFightCharacterBase* TargetChar = Cast<AFightCharacterBase>(GetOwningActor());
			AActor* Instigator = Data.EffectSpec.GetContext().GetOriginalInstigator();

			// ⚠️ 先把攻擊者快取到角色上 → 因為下一行 SetHealth 會「同步」觸發 HandleHealthChanged → 偵測歸零 → HandleDeath，
			//    而 HandleDeath 此路徑拿不到攻擊者。先快取，死亡才能「面對攻擊者」播死亡動畫。
			if (TargetChar)
			{
				TargetChar->SetPendingDamageInstigator(Instigator);
			}

			// 先扣血（SetHealth 會觸發血量變動 → 角色 HandleHealthChanged 偵測歸零並處理死亡）。
			SetHealth(FMath::Clamp(GetHealth() - LocalDamage, 0.f, GetMaxHealth()));

			// 觸發受擊演出（若上一步已死亡，HandleDamaged 會自行略過，改走死亡演出）。
			if (TargetChar)
			{
				// 受擊類型由攻擊 notify 以 SetByCaller(Data.HitReact) 帶入（0=Light、1=Heavy）；未帶入＝Light。
				const float ReactVal = Data.EffectSpec.GetSetByCallerMagnitude(FightGameplayTags::Data_HitReact, /*WarnIfNotFound=*/false, 0.f);
				const EFightHitReactType ReactType = (ReactVal >= 0.5f) ? EFightHitReactType::Heavy : EFightHitReactType::Light;
				TargetChar->HandleDamaged(LocalDamage, Instigator, ReactType);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetStaminaAttribute())
	{
		SetStamina(FMath::Clamp(GetStamina(), 0.f, GetMaxStamina()));
	}
	else if (Data.EvaluatedData.Attribute == GetPoiseAttribute())
	{
		SetPoise(FMath::Clamp(GetPoise(), 0.f, GetMaxPoise()));
	}
}
