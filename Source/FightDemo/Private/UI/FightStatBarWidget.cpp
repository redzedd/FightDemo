// FightDemo — 可複用血條 Widget（chip/殘影過渡）實作
#include "UI/FightStatBarWidget.h"

#include "Components/ProgressBar.h"

void UFightStatBarWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	// 在編輯器設計階段即套用顏色，方便即時預覽各 instance 配色。
	ApplyColors();
}

void UFightStatBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ApplyColors();
}

void UFightStatBarWidget::ApplyColors()
{
	CurrentFillColor = FillColor;
	if (FillBar)
	{
		FillBar->SetFillColorAndOpacity(CurrentFillColor);
	}
	if (ChipBar)
	{
		ChipBar->SetFillColorAndOpacity(ChipColor);
	}
}

void UFightStatBarWidget::SetAlert(bool bInAlert)
{
	bAlert = bInAlert;
}

void UFightStatBarWidget::SetTargetPercent(float NewPercent)
{
	const float NewP = FMath::Clamp(NewPercent, 0.0f, 1.0f);

	// 首次餵值：三個值同步，避免開場補滿/掉血假象。
	if (!bInitialized)
	{
		bInitialized = true;
		TargetPercent = NewP;
		DisplayPercent = NewP;
		ChipPercent = NewP;
		ChipTarget = NewP;
		if (FillBar) { FillBar->SetPercent(DisplayPercent); }
		if (ChipBar) { ChipBar->SetPercent(ChipPercent); }
		return;
	}

	// 受擊掉血：重新開始停留倒數。停留期間 ChipTarget 會凍結在上一個檢查點（見 NativeTick），
	// 所以「殘影正在縮時又被打」→ 正在縮的那段先縮完，新傷害另外等一個 Delay。
	if (NewP < TargetPercent)
	{
		ChipDelayTimer = ChipDelay;
	}
	else if (NewP > TargetPercent)
	{
		// 回血：取消停留，讓殘影立即跟著血量上升。
		ChipDelayTimer = 0.0f;
	}

	TargetPercent = NewP;
}

void UFightStatBarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bInitialized)
	{
		return;
	}

	// 上層主條：掉血、回血都平滑（速度分別可調）。
	if (TargetPercent < DisplayPercent)
	{
		DisplayPercent = FMath::FInterpTo(DisplayPercent, TargetPercent, InDeltaTime, FillDrainSpeed);
	}
	else if (TargetPercent > DisplayPercent)
	{
		DisplayPercent = FMath::FInterpTo(DisplayPercent, TargetPercent, InDeltaTime, HealSpeed);
	}
	if (FMath::Abs(DisplayPercent - TargetPercent) < SnapThreshold)
	{
		DisplayPercent = TargetPercent;
	}

	// 下層殘影條：
	// 停留期間 ChipTarget「凍結」在上一個檢查點 → 殘影先把進行中的那段縮完；
	// 停留結束後 ChipTarget 才跟上真實血量 → 殘影再往新的低點縮。
	if (ChipDelayTimer > 0.0f)
	{
		ChipDelayTimer -= InDeltaTime;
	}
	else
	{
		ChipTarget = TargetPercent;
	}

	if (ChipPercent > ChipTarget)
	{
		if (bSmoothChipForLargePools)
		{
			// 大血量池（如 Boss）：殘影改用 FInterpTo（指數收斂）→ 所需「時間」與「要縮多少」幾乎無關，
			// 單下傷害佔總血百分比很小（例 10 傷害 / 3000 血 = 0.33%）時也看得到平滑拖尾（固定速率會一瞬間縮完＝看起來沒作用）。
			ChipPercent = FMath::FInterpTo(ChipPercent, ChipTarget, InDeltaTime, ChipDrainSpeed);
			if (FMath::Abs(ChipPercent - ChipTarget) < 0.0005f)
			{
				ChipPercent = ChipTarget;
			}
		}
		else
		{
			// 原行為（玩家血量 / 體力：血量小、每下佔比大時運作正常）：等速縮，每秒固定縮 ChipDrainSpeed，尾巴不會越來越慢。
			ChipPercent = FMath::FInterpConstantTo(ChipPercent, ChipTarget, InDeltaTime, ChipDrainSpeed);
			if (FMath::Abs(ChipPercent - ChipTarget) < SnapThreshold)
			{
				ChipPercent = ChipTarget;
			}
		}
	}

	// 殘影條永遠不低於主條（回血時立即跟上，避免留白）。
	if (ChipPercent < DisplayPercent)
	{
		ChipPercent = DisplayPercent;
	}

	// 主條顏色：警示時過渡到 AlertColor，解除時過渡回原 FillColor。
	const FLinearColor TargetColor = bAlert ? AlertColor : FillColor;
	CurrentFillColor = FMath::CInterpTo(CurrentFillColor, TargetColor, InDeltaTime, ColorLerpSpeed);

	if (FillBar)
	{
		FillBar->SetPercent(DisplayPercent);
		FillBar->SetFillColorAndOpacity(CurrentFillColor);
	}
	if (ChipBar)
	{
		ChipBar->SetPercent(ChipPercent);
	}
}
