// FightDemo — Game Over 畫面 Widget 基底
// 玩家死亡演出結束後由 AFightPlayerCharacter 建立並 StartFadeIn：用 render opacity 從 0 淡入到 1；
// 完全淡入後，按「任意鍵（鍵盤 / 滑鼠 / 手把）」即重新載入當前關卡（重置場景）。
// 設計師建 WBP_GameOver（父類別＝此類別）放「GAME OVER」美術 + 「按任意鍵」提示。
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FightGameOverWidget.generated.h"

UCLASS()
class FIGHTDEMO_API UFightGameOverWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 開始淡入（render opacity 0→1，歷時 FadeInDuration 秒）。淡入完成後才接受「任意鍵重置場景」。
	UFUNCTION(BlueprintCallable, Category = "GameOver")
	void StartFadeIn();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// 「任意鍵」捕捉：鍵盤 / 手把按鈕走 OnKeyDown；滑鼠走 OnMouseButtonDown。淡入完成後任一觸發 → 重置場景。
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 淡入秒數（render opacity 0→1）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GameOver", meta = (ClampMin = "0.0"))
	float FadeInDuration = 1.5f;

	// 淡入完成事件：設計師可接（例如開始閃爍「按任意鍵繼續」文字）。此時才開始接受按鍵。
	UFUNCTION(BlueprintImplementableEvent, Category = "GameOver")
	void OnFadeInComplete();

private:
	// 重新載入當前關卡（重置場景）。
	void RestartLevel();

	bool bFading = false;          // 淡入進行中
	bool bReadyForInput = false;   // 淡入完成、可接受任意鍵
	float CurrentOpacity = 0.f;    // 目前 render opacity
};
