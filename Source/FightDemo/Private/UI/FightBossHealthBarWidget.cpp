// FightDemo — Boss 血條 Widget 實作
#include "UI/FightBossHealthBarWidget.h"

#include "Characters/FightCharacterBase.h"
#include "TimerManager.h"
#include "Engine/World.h"

void UFightBossHealthBarWidget::NativeConstruct()
{
	// Boss 血量很厚 → 單下傷害佔總血百分比很小，殘影改用「指數收斂」才看得到拖尾。
	// 在基底 NativeTick 用到之前設好；基底預設 false＝玩家/體力血條維持原本「固定速率」殘影、完全不受影響。
	bSmoothChipForLargePools = true;

	Super::NativeConstruct();

	// 起始隱形：等 SetBarVisible(true) 才淡入（開場演出結束才出現）。
	BarOpacity = 0.0f;
	BarTargetOpacity = 0.0f;
	SetRenderOpacity(0.0f);
}

void UFightBossHealthBarWidget::BindToBoss(AFightCharacterBase* InBoss)
{
	// 先解綁舊 Boss（避免重綁殘留懸掛委派）。
	UnbindBoss();

	Boss = InBoss;
	if (InBoss)
	{
		// 死亡 → 自動淡出移除。
		InBoss->OnDeath.AddDynamic(this, &UFightBossHealthBarWidget::HandleBossDeath);
		// 立刻餵一次當前血量（初始化基底的三個顯示值，避免淡入瞬間從滿格掉到當前值）。
		SetTargetPercent(InBoss->GetHealthPercent());
	}
}

void UFightBossHealthBarWidget::UnbindBoss()
{
	if (AFightCharacterBase* B = Boss.Get())
	{
		B->OnDeath.RemoveDynamic(this, &UFightBossHealthBarWidget::HandleBossDeath);
	}
}

void UFightBossHealthBarWidget::NativeDestruct()
{
	UnbindBoss(); // 最後保險：委派絕不活得比 widget 久。
	Super::NativeDestruct();
}

void UFightBossHealthBarWidget::SetBarVisible(bool bVisible, float Duration)
{
	BarTargetOpacity = bVisible ? 1.0f : 0.0f;
	BarFadeRate = (Duration > 0.0f) ? (1.0f / Duration) : 1000.0f; // ≤0 = 立即
	if (Duration <= 0.0f)
	{
		BarOpacity = BarTargetOpacity;
		SetRenderOpacity(BarOpacity);
		if (!bVisible && bRemoveAfterFade)
		{
			RemoveFromParent();
		}
	}
}

void UFightBossHealthBarWidget::HandleBossDeath(AActor* /*Killer*/)
{
	// 死亡只觸發一次 → 立即解綁，淡出後移除自己。
	UnbindBoss();
	bRemoveAfterFade = true;
	SetBarVisible(false, DeathFadeTime);
}

void UFightBossHealthBarWidget::TriggerPhase2()
{
	bPhase2Triggered = true;

	// 主色換成二階段色（基底會平滑過渡）；閃光色暫時借用基底的 AlertColor + SetAlert。
	FillColor = Phase2FillColor;
	AlertColor = Phase2FlashColor;
	SetAlert(true);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(Phase2FlashTimer, this,
			&UFightBossHealthBarWidget::EndPhase2Flash, FMath::Max(Phase2FlashTime, 0.01f), false);
	}
}

void UFightBossHealthBarWidget::EndPhase2Flash()
{
	// 解除閃光 → 基底主條從閃光色平滑落回 Phase2FillColor。
	SetAlert(false);
}

void UFightBossHealthBarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	// 先餵入 Boss 血量（基底 NativeTick 會用 TargetPercent 做 fill/chip 插值）。
	if (AFightCharacterBase* BossPtr = Boss.Get())
	{
		const float P = BossPtr->GetHealthPercent();
		SetTargetPercent(P);

		// 跌破二階段門檻（且尚未觸發、且還沒死）→ 閃光 + 換主色。
		if (!bPhase2Triggered && P <= Phase2Threshold && P > KINDA_SMALL_NUMBER)
		{
			TriggerPhase2();
		}
	}

	Super::NativeTick(MyGeometry, InDeltaTime);

	// 淡入 / 淡出（render opacity 等速漸變）。
	if (BarOpacity != BarTargetOpacity)
	{
		BarOpacity = FMath::FInterpConstantTo(BarOpacity, BarTargetOpacity, InDeltaTime, BarFadeRate);
		SetRenderOpacity(BarOpacity);

		if (BarOpacity == BarTargetOpacity && BarTargetOpacity <= 0.0f && bRemoveAfterFade)
		{
			RemoveFromParent();
		}
	}
}
