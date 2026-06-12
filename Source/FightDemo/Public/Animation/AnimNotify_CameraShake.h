// FightDemo — 螢幕抖動 notify（可重用）。
// 放在任何 Montage 時間軸上「想抖的那一幀」（例：Boss 出場砸地、攻擊命中）。
// 觸發時對本機玩家相機播一個 Camera Shake（設計師指定 Shake 類別與強度，免接 ABP 圖）。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Templates/SubclassOf.h"
#include "AnimNotify_CameraShake.generated.h"

class UCameraShakeBase;

UCLASS(meta = (DisplayName = "Camera Shake"))
class FIGHTDEMO_API UAnimNotify_CameraShake : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;

protected:
	// 要播的 Camera Shake 類別（設計師建一個 Legacy Camera Shake 藍圖指定於此）。留空 = 不抖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraShake")
	TSubclassOf<UCameraShakeBase> ShakeClass;

	// 強度倍率（1 = 原始幅度；放大/縮小抖動）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraShake", meta = (ClampMin = "0.0"))
	float Scale = 1.0f;
};
