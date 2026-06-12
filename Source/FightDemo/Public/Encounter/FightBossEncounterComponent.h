// FightDemo — Boss 開場演出元件（掛在 Boss 角色上，建構子自動建立）。
// 職責：被 Trigger 觸發後，跑完整段開場「狀態機」：
//   淡出玩家 HUD → 相機淡入黑 →（黑畫面中）切到關卡開場相機 → 淡出黑 →
//   Boss 播出場動畫 → 鏡頭平滑拉回玩家 → 淡入玩家 HUD + 顯示 Boss 血條 → 進入戰鬥。
// 全程以 Timer 串接（無 Tick）；所有時間/資產參數在 BP_BossCharacter 的 EncounterComponent Details 可調。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "FightBossEncounterComponent.generated.h"

class UAnimMontage;
class UFightBossHealthBarWidget;
class UFightVictoryWidget;
class AFightPlayerCharacter;
class APlayerController;

// 開場/戰鬥流程事件（無參數）。Boss AI（里程碑6）綁 OnCombatStart 啟動 BT。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FFightEncounterEvent);

UCLASS(ClassGroup = (Fight), meta = (BlueprintSpawnableComponent))
class FIGHTDEMO_API UFightBossEncounterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFightBossEncounterComponent();

	// 由 Trigger 呼叫，開始整段開場。IntroCamera = 關卡裡框 Boss 的相機（CameraActor）。
	// 已觸發過則直接忽略（一次性）。IntroCamera 可為 null（則跳過運鏡、只做淡入淡出與動畫）。
	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void StartEncounter(AActor* IntroCamera);

	// 是否已觸發過開場（一次性守門用）。
	UFUNCTION(BlueprintPure, Category = "Encounter")
	bool HasStarted() const { return bStarted; }

	// 開場演出是否已全部結束、正式進入戰鬥（Boss AI 可開始行動）。
	UFUNCTION(BlueprintPure, Category = "Encounter")
	bool IsCombatActive() const { return bCombatActive; }

	// 演出「開始」當下廣播（剛觸發，HUD 即將淡出）。
	UPROPERTY(BlueprintAssignable, Category = "Encounter")
	FFightEncounterEvent OnEncounterBegin;

	// 演出「結束、進入戰鬥」時廣播。里程碑6的 Boss AIController/BT 綁這裡才開始攻擊。
	UPROPERTY(BlueprintAssignable, Category = "Encounter")
	FFightEncounterEvent OnCombatStart;

protected:
	// --- 演出資產（設計師在 BP_BossCharacter 的 EncounterComponent 指定）---
	// Boss 出場動畫（DefaultSlot Montage）。留空 = 不播、僅停留 IntroHoldTime 後拉回。
	UPROPERTY(EditAnywhere, Category = "Encounter|Intro")
	TObjectPtr<UAnimMontage> IntroMontage;

	// Boss 血條 Widget 類別（設計師指定 WBP_BossHealthBar）。留空 = 不顯示血條。
	UPROPERTY(EditAnywhere, Category = "Encounter|UI")
	TSubclassOf<UFightBossHealthBarWidget> BossHealthBarClass;

	// 勝利畫面 Widget 類別（設計師指定 WBP_Victory，父類別＝UFightVictoryWidget）。Boss 死亡時淡入→停留→淡出。留空 = 不顯示。
	UPROPERTY(EditAnywhere, Category = "Encounter|UI")
	TSubclassOf<UFightVictoryWidget> VictoryWidgetClass;

	// --- 時間參數（秒，全部可調）---
	// HUD 淡出時間。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float HUDFadeOutTime = 0.3f;

	// 相機「淡入黑」時間（畫面從正常→全黑）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float FadeToBlackTime = 0.4f;

	// 「全黑停留」時間（畫面維持全黑、看不到切相機那一下）。黑幕總時長 = FadeToBlackTime + BlackHoldTime + FadeFromBlackTime。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float BlackHoldTime = 0.3f;

	// 相機「淡出黑」時間（全黑→露出開場相機框住的 Boss）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float FadeFromBlackTime = 0.5f;

	// 沒指定 IntroMontage 時，黑畫面消失後在開場相機停留多久再拉回（秒）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float IntroHoldTime = 2.0f;

	// 出場動畫播完後，額外停留多久才把鏡頭拉回（秒，給動畫尾韻）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float PostMontageHold = 0.3f;

	// 鏡頭從開場相機平滑拉回玩家的時間（秒）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float ReturnBlendTime = 1.2f;

	// 玩家 HUD 淡入時間。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float HUDFadeInTime = 0.5f;

	// Boss 血條淡入時間。
	UPROPERTY(EditAnywhere, Category = "Encounter|Timing", meta = (ClampMin = "0.0"))
	float BarFadeInTime = 0.6f;

	// 黑畫面顏色（預設純黑）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Intro")
	FLinearColor FadeColor = FLinearColor::Black;

	// 開場時是否凍結玩家輸入（魂系：開場不能動）。
	UPROPERTY(EditAnywhere, Category = "Encounter|Intro")
	bool bFreezePlayerDuringIntro = true;

protected:
	virtual void BeginPlay() override;

private:
	// Boss（本元件 owner）「死亡動畫播完」時呼叫：建立勝利 Widget 並開始「淡入→停留→淡出」演出。
	UFUNCTION()
	void OnBossDied();

	// 狀態機各步驟（以 Timer 串接）：淡入黑 → 全黑中切相機 → 全黑停留 → 淡出黑 → 出場動畫 → 拉回 → 結束。
	void Step_FadeToBlack();
	void Step_SwitchToIntroCam();
	void Step_FadeFromBlack();
	void Step_PlayIntroMontage();
	void Step_ReturnToPlayer();
	void Step_Finish();

	// 出場 Montage 真正播完（或被打斷）時回呼 → 等 PostMontageHold 再拉回鏡頭。
	// 不靠估算時間，故設計師調整動畫長度 / play rate / Rate Scale 都能精準等到動畫結束。
	void OnIntroMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	APlayerController* GetPC() const;
	AFightPlayerCharacter* GetPlayerCharacter() const;

	bool bStarted = false;
	bool bCombatActive = false;
	bool bIntroMontageHandled = false; // 出場動畫拉回只觸發一次（回呼 / 後援計時器擇一）。

	// 開場相機（由 Trigger 傳入的關卡 CameraActor）。
	UPROPERTY(Transient)
	TObjectPtr<AActor> IntroCameraActor;

	// 開場時快取的玩家角色：用「同一個」pawn 解除過場凍結，避免序列途中換 pawn 導致舊 pawn 永久鎖輸入。
	TWeakObjectPtr<AFightPlayerCharacter> CachedPlayer;

	// 顯示中的 Boss 血條實例。
	UPROPERTY(Transient)
	TObjectPtr<UFightBossHealthBarWidget> HealthBarWidget;

	// 顯示中的勝利畫面實例。
	UPROPERTY(Transient)
	TObjectPtr<UFightVictoryWidget> VictoryWidget;

	bool bVictoryShown = false; // 勝利畫面只觸發一次（OnDeath 防重複）。

	// 狀態機共用計時器（步驟間順序串接，可重用同一個 handle）。
	FTimerHandle StepTimer;
};
