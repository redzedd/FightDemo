// FightDemo — 起跳「離地幀」notify
// 放在 JumpStart 動畫時間軸上「角色腳離地」那一幀；觸發時對擁有者角色施加真正的跳躍力（動畫驅動的起跳）。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_JumpLiftoff.generated.h"

UCLASS(meta = (DisplayName = "Jump Liftoff"))
class FIGHTDEMO_API UAnimNotify_JumpLiftoff : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
