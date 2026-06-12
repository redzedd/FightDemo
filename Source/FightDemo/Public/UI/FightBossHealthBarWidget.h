// FightDemo — Boss 血條 Widget（魂系：畫面中下方，含 chip 殘影 + 二階段閃光/變色）。
// 繼承可複用的 UFightStatBarWidget（chip/殘影邏輯已在基底）。本類別只負責：
//   ① 綁定一個 Boss、每幀讀其血量百分比餵進基底（→ chip 效果自動生效）；
//   ② 血量跌破二階段門檻時，主條閃光一下並換成二階段主色；
//   ③ Boss 死亡時自動淡出並移除自己；
//   ④ 對外提供淡入/淡出（開場演出結束才淡入顯示）。
// 設計師用法：建 WBP_BossHealthBar、父類別設成本類別，內含兩個 Progress Bar 命名 FillBar / ChipBar（同基底）。
#pragma once

#include "CoreMinimal.h"
#include "UI/FightStatBarWidget.h"
#include "Engine/TimerHandle.h"
#include "FightBossHealthBarWidget.generated.h"

class AFightCharacterBase;

UCLASS()
class FIGHTDEMO_API UFightBossHealthBarWidget : public UFightStatBarWidget
{
	GENERATED_BODY()

public:
	// 綁定 Boss：之後每幀讀其 GetHealthPercent() 餵進基底（chip 由基底處理）。
	// 同時綁 Boss 的 OnDeath → 死亡時自動淡出移除。
	UFUNCTION(BlueprintCallable, Category = "BossBar")
	void BindToBoss(AFightCharacterBase* InBoss);

	// 淡入 / 淡出（render opacity 漸變）。Duration ≤ 0 = 立即。
	UFUNCTION(BlueprintCallable, Category = "BossBar")
	void SetBarVisible(bool bVisible, float Duration);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION()
	void HandleBossDeath(AActor* Killer);

	// 解綁目前 Boss 的 OnDeath（重綁前 / 死亡後 / widget 銷毀時呼叫，避免懸掛委派）。
	void UnbindBoss();

	// 觸發二階段視覺：閃光（暫時 SetAlert）後把主條換成 Phase2FillColor。
	void TriggerPhase2();
	void EndPhase2Flash();

	// --- 二階段（血量跌破門檻時的視覺反饋；本 Boss 為雙階段）---
	// 血量百分比跌破此值 → 觸發一次閃光 + 主色換成 Phase2FillColor（與里程碑6的 50% 階段門檻對齊）。
	UPROPERTY(EditAnywhere, Category = "BossBar|Phase2", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Phase2Threshold = 0.5f;

	// 二階段後的主條顏色（通常比一階段更深 / 更暴怒）。
	UPROPERTY(EditAnywhere, Category = "BossBar|Phase2")
	FLinearColor Phase2FillColor = FLinearColor(0.55f, 0.04f, 0.04f, 1.0f);

	// 進二階段瞬間的閃光顏色（亮色，閃一下後落回 Phase2FillColor）。
	UPROPERTY(EditAnywhere, Category = "BossBar|Phase2")
	FLinearColor Phase2FlashColor = FLinearColor(1.0f, 0.85f, 0.5f, 1.0f);

	// 閃光持續時間（秒）。
	UPROPERTY(EditAnywhere, Category = "BossBar|Phase2", meta = (ClampMin = "0.0"))
	float Phase2FlashTime = 0.5f;

	// --- 死亡 ---
	// Boss 死亡時血條淡出時間（秒），淡完自動移除。
	UPROPERTY(EditAnywhere, Category = "BossBar|Death", meta = (ClampMin = "0.0"))
	float DeathFadeTime = 0.6f;

private:
	TWeakObjectPtr<AFightCharacterBase> Boss;
	bool bPhase2Triggered = false;

	// 淡入淡出狀態（render opacity 等速漸變）。
	float BarOpacity = 0.0f;       // 起始隱形，等 SetBarVisible(true) 才淡入
	float BarTargetOpacity = 0.0f;
	float BarFadeRate = 0.0f;      // 每秒變化量（1/Duration）
	bool bRemoveAfterFade = false; // 淡出到 0 後移除自己（死亡用）

	FTimerHandle Phase2FlashTimer;
};
