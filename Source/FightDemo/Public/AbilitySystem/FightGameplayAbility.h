// FightDemo — GameplayAbility 基底類別（設計師在編輯器以此為父類別建立 GA_ 子類別）
#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "FightGameplayAbility.generated.h"

UCLASS()
class FIGHTDEMO_API UFightGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UFightGameplayAbility();
};
