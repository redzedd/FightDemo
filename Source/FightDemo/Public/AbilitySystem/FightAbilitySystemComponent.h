// FightDemo — 專案用 AbilitySystemComponent（目前為薄子類別，預留之後擴充輸入/組合技緩衝）
#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "FightAbilitySystemComponent.generated.h"

UCLASS(ClassGroup = (FightDemo), meta = (BlueprintSpawnableComponent))
class FIGHTDEMO_API UFightAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()
};
