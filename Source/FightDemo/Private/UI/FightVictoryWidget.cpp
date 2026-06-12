// FightDemo — 勝利畫面 Widget 實作
#include "UI/FightVictoryWidget.h"

void UFightVictoryWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 起始全透明（顯隱一律靠 render opacity，勿用 Visibility=Collapsed/Hidden→會停 NativeTick→演出不跑）。
	CurrentOpacity = 0.f;
	SetRenderOpacity(0.f);
}

void UFightVictoryWidget::StartVictorySequence()
{
	PhaseElapsed = 0.f;
	CurrentOpacity = 0.f;
	SetRenderOpacity(0.f);
	Phase = (FadeInDuration > 0.f) ? EVictoryPhase::FadeIn : EVictoryPhase::Hold;
	if (Phase == EVictoryPhase::Hold)
	{
		CurrentOpacity = 1.f;
		SetRenderOpacity(1.f);
		OnVictoryShown();
	}
}

void UFightVictoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (Phase == EVictoryPhase::Idle || Phase == EVictoryPhase::Done)
	{
		return;
	}

	PhaseElapsed += InDeltaTime;

	switch (Phase)
	{
	case EVictoryPhase::FadeIn:
		CurrentOpacity = FMath::Clamp(PhaseElapsed / FMath::Max(KINDA_SMALL_NUMBER, FadeInDuration), 0.f, 1.f);
		SetRenderOpacity(CurrentOpacity);
		if (PhaseElapsed >= FadeInDuration)
		{
			Phase = EVictoryPhase::Hold;
			PhaseElapsed = 0.f;
			OnVictoryShown(); // 完全顯示 → 通知設計師 BP
		}
		break;

	case EVictoryPhase::Hold:
		if (PhaseElapsed >= HoldDuration)
		{
			Phase = (FadeOutDuration > 0.f) ? EVictoryPhase::FadeOut : EVictoryPhase::Done;
			PhaseElapsed = 0.f;
		}
		break;

	case EVictoryPhase::FadeOut:
		CurrentOpacity = FMath::Clamp(1.f - PhaseElapsed / FMath::Max(KINDA_SMALL_NUMBER, FadeOutDuration), 0.f, 1.f);
		SetRenderOpacity(CurrentOpacity);
		if (PhaseElapsed >= FadeOutDuration)
		{
			Phase = EVictoryPhase::Done;
		}
		break;

	default:
		break;
	}

	// 演出結束 → 自我移除。
	if (Phase == EVictoryPhase::Done)
	{
		RemoveFromParent();
	}
}
