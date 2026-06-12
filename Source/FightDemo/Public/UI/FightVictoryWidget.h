// FightDemo — 勝利畫面 Widget 基底（仿艾爾登法環「擊敗敵人」訊息）
// Boss 死亡時由 UFightBossEncounterComponent 建立並 StartVictorySequence：
//   render opacity 自動「淡入 → 停留 → 淡出 → 自我移除」，全程不需玩家輸入。
// 設計師建 WBP_Victory（父類別＝此類別）放置中的「VICTORY / 擊敗」美術。
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FightVictoryWidget.generated.h"

UCLASS()
class FIGHTDEMO_API UFightVictoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 開始勝利演出：淡入 → 停留 HoldDuration → 淡出 → RemoveFromParent。可重入（重複呼叫會從頭開始）。
	UFUNCTION(BlueprintCallable, Category = "Victory")
	void StartVictorySequence();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// 淡入秒數（render opacity 0→1）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Victory", meta = (ClampMin = "0.0"))
	float FadeInDuration = 0.8f;

	// 完全顯示後停留秒數。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Victory", meta = (ClampMin = "0.0"))
	float HoldDuration = 2.5f;

	// 淡出秒數（render opacity 1→0）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Victory", meta = (ClampMin = "0.0"))
	float FadeOutDuration = 1.0f;

	// 淡入完成事件（設計師可接：開始播放放大 / 光暈等）。
	UFUNCTION(BlueprintImplementableEvent, Category = "Victory")
	void OnVictoryShown();

private:
	// 演出階段。
	enum class EVictoryPhase : uint8 { Idle, FadeIn, Hold, FadeOut, Done };
	EVictoryPhase Phase = EVictoryPhase::Idle;

	float PhaseElapsed = 0.f;   // 目前階段已過秒數
	float CurrentOpacity = 0.f; // 目前 render opacity
};
