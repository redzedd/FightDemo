// FightDemo — 持續螢幕抖動 AnimNotifyState（抖動時長＝這段 notify 在 Montage 上的長度）。
// 與 UAnimNotify_CameraShake（瞬間單發、時長由 Shake 自身 OscillationDuration 決定）不同：
//   本版 NotifyBegin 開始抖、NotifyEnd 停止 → 設計師用「拖長/縮短這段 notify」直接控制抖多久。
// ⚠️ 搭配的 Camera Shake 要設成「無限」(OscillationDuration < 0)，否則它會自己先結束、撐不滿整段 notify。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Templates/SubclassOf.h"
#include "AnimNotifyState_CameraShake.generated.h"

class UCameraShakeBase;

UCLASS(meta = (DisplayName = "Camera Shake (Sustained)"))
class FIGHTDEMO_API UAnimNotifyState_CameraShake : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;

	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;

protected:
	// 要播的 Camera Shake 類別（建議用 Legacy Camera Shake 藍圖，OscillationDuration 設負值=無限）。留空 = 不抖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraShake")
	TSubclassOf<UCameraShakeBase> ShakeClass;

	// 強度倍率（1 = 原始幅度）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraShake", meta = (ClampMin = "0.0"))
	float Scale = 1.0f;
};
