// FightDemo — 連段輸入窗 AnimNotifyState（ANS_ComboWindow）
// 放在連段 Montage 每一段「可接下一段」的時間區段上：
//   Begin → 開啟目前攻擊能力的連段窗；End → 關閉（沒接到就丟棄緩衝）。
// 設計師在攻擊 Montage 時間軸用 Add Notify State... > 「Combo Window」加上。
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AnimNotifyState_ComboWindow.generated.h"

UCLASS(meta = (DisplayName = "Combo Window"))
class FIGHTDEMO_API UAnimNotifyState_ComboWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;

	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
