// FightDemo — 戰鬥屬性集（Health / Stamina / Poise + Damage meta）
#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "CombatAttributeSet.generated.h"

// 標準 GAS 取值/設值巨集，讓每個屬性都有 GetXxx() / SetXxx() / InitXxx() / GetXxxAttribute()
#define ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * 玩家與 Boss 共用的戰鬥屬性集。單機 Demo，未啟用網路複寫。
 * 數值初始化由 GE_InitStats（設計師在編輯器建立）以 Override 寫入。
 */
UCLASS()
class FIGHTDEMO_API UCombatAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UCombatAttributeSet();

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	// --- 生命 ---
	UPROPERTY(BlueprintReadOnly, Category = "Vital")
	FGameplayAttributeData Health;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, Category = "Vital")
	FGameplayAttributeData MaxHealth;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxHealth)

	// --- 耐力（攻擊 / 翻滾消耗）---
	UPROPERTY(BlueprintReadOnly, Category = "Vital")
	FGameplayAttributeData Stamina;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, Category = "Vital")
	FGameplayAttributeData MaxStamina;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxStamina)

	// --- 架勢（破防 / 硬直）---
	UPROPERTY(BlueprintReadOnly, Category = "Vital")
	FGameplayAttributeData Poise;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Poise)

	UPROPERTY(BlueprintReadOnly, Category = "Vital")
	FGameplayAttributeData MaxPoise;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxPoise)

	// --- Meta 屬性：傷害（由 GE_DamageInstant 以 SetByCaller 寫入，於 PostGameplayEffectExecute 轉成扣血後歸零）---
	UPROPERTY(BlueprintReadOnly, Category = "Meta")
	FGameplayAttributeData Damage;
	ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Damage)
};
