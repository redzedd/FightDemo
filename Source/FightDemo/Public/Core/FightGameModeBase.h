// FightDemo — GameMode 基底（DefaultPawn / Controller 由設計師在 BP_FightGameMode 指派）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FightGameModeBase.generated.h"

UCLASS()
class FIGHTDEMO_API AFightGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFightGameModeBase();
};
