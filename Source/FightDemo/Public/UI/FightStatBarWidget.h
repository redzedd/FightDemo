// FightDemo — 可複用血條 Widget 基底：含 chip/殘影過渡效果
// 設計師用法：把 WBP 的父類別設成此類別，WBP 內需有兩個名為 FillBar / ChipBar 的 Progress Bar。
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FightStatBarWidget.generated.h"

class UProgressBar;

/**
 * 上層 FillBar（主色）= 立即值（掉血瞬降、回血平滑上升）。
 * 下層 ChipBar（殘影色）= 受擊後停留 ChipDelay 秒，再以 ChipDrainSpeed 平滑追上。
 * 對外只需每幀呼叫 SetTargetPercent(0~1)。血量/體力/Boss 三條共用。
 */
UCLASS()
class FIGHTDEMO_API UFightStatBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 設定目標百分比（0~1）。每幀由 HUD 餵入即可（會自動處理首次初始化）。
	UFUNCTION(BlueprintCallable, Category = "StatBar")
	void SetTargetPercent(float NewPercent);

	// 設定警示狀態（true = 主條過渡到 AlertColor，例如體力疲勞變紅）。
	UFUNCTION(BlueprintCallable, Category = "StatBar")
	void SetAlert(bool bInAlert);

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void ApplyColors();

	// 上層主條：名稱必須與 WBP 內的 Progress Bar 完全相同（FillBar）。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> FillBar;

	// 下層殘影條：名稱必須與 WBP 內的 Progress Bar 完全相同（ChipBar）。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> ChipBar;

	// --- 可在 Details 直接調整的手感數值（免重編譯）---

	// 受擊後殘影停留秒數
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Tuning", meta = (ClampMin = "0.0"))
	float ChipDelay = 0.4f;

	// 殘影追趕速度（越大越快）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Tuning", meta = (ClampMin = "0.0"))
	float ChipDrainSpeed = 4.0f;

	// 【大血量池殘影修正】false（預設）＝原本「固定速率」殘影（玩家血量/體力：血量小、每下傷害佔比大時運作正常）。
	// true ＝殘影改用「指數收斂」，縮放所需時間與「縮多少」幾乎無關 → 血量很高（單下佔比極小，如 Boss）時殘影一樣看得到平滑拖尾。
	// ⚠️ 只給 Boss 血條開（UFightBossHealthBarWidget 已預設開）；玩家/體力條維持 false ＝行為與原本完全相同。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Tuning")
	bool bSmoothChipForLargePools = false;

	// 回血時主條上升速度（越大越快）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Tuning", meta = (ClampMin = "0.0"))
	float HealSpeed = 10.0f;

	// 掉血時主條下降速度（建議比 Chip Drain Speed 快，殘影才看得到）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Tuning", meta = (ClampMin = "0.0"))
	float FillDrainSpeed = 8.0f;

	// 主條顏色過渡速度（警示色 ↔ 原色）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Tuning", meta = (ClampMin = "0.0"))
	float ColorLerpSpeed = 6.0f;

	// 主條顏色
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Colors")
	FLinearColor FillColor = FLinearColor(0.8f, 0.1f, 0.1f, 1.0f);

	// 殘影條顏色
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Colors")
	FLinearColor ChipColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	// 警示色（SetAlert(true) 時主條過渡到此色，例如體力疲勞變紅）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StatBar|Colors")
	FLinearColor AlertColor = FLinearColor(0.9f, 0.1f, 0.1f, 1.0f);

private:
	float TargetPercent = 1.0f;
	float DisplayPercent = 1.0f; // FillBar 顯示值
	float ChipPercent = 1.0f;    // ChipBar 顯示值
	float ChipTarget = 1.0f;     // ChipBar 目前要縮到的檢查點（停留期間凍結）
	float ChipDelayTimer = 0.0f;
	bool bInitialized = false;

	bool bAlert = false;
	FLinearColor CurrentFillColor = FLinearColor::White;

	static constexpr float SnapThreshold = 0.005f;
};
