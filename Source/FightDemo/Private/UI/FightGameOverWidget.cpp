// FightDemo — Game Over 畫面 Widget 實作
#include "UI/FightGameOverWidget.h"

#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

void UFightGameOverWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 可被聚焦才收得到鍵盤 / 手把按鍵（玩家死亡時 pawn 輸入已 disable，靠這個 widget 用 UI 焦點接「任意鍵」）。
	SetIsFocusable(true);

	// 起始全透明（顯隱一律靠 render opacity，勿用 Visibility=Collapsed/Hidden→會停 NativeTick→淡入不觸發）。
	CurrentOpacity = 0.f;
	SetRenderOpacity(0.f);
}

void UFightGameOverWidget::StartFadeIn()
{
	bReadyForInput = false;
	CurrentOpacity = 0.f;
	SetRenderOpacity(0.f);

	if (FadeInDuration > 0.f)
	{
		bFading = true; // 由 NativeTick 漸變
	}
	else
	{
		// 無淡入時間 → 直接完成。
		CurrentOpacity = 1.f;
		SetRenderOpacity(1.f);
		bFading = false;
		bReadyForInput = true;
		SetKeyboardFocus();
		OnFadeInComplete();
	}
}

void UFightGameOverWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bFading)
	{
		return;
	}

	CurrentOpacity = FMath::Min(1.f, CurrentOpacity + InDeltaTime / FMath::Max(KINDA_SMALL_NUMBER, FadeInDuration));
	SetRenderOpacity(CurrentOpacity);

	if (CurrentOpacity >= 1.f)
	{
		bFading = false;
		bReadyForInput = true;
		SetKeyboardFocus();   // 確保焦點在自己身上 → 任意鍵被 NativeOnKeyDown 接到
		OnFadeInComplete();   // 通知設計師 BP（可開始閃爍提示）
	}
}

FReply UFightGameOverWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bReadyForInput)
	{
		RestartLevel();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UFightGameOverWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bReadyForInput)
	{
		RestartLevel();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UFightGameOverWidget::RestartLevel()
{
	bReadyForInput = false; // 防連按重複觸發（OpenLevel 前先關閉接收）

	// ⚠️ 還原輸入模式回「Game Only」：本 widget 顯示時設了 FInputModeUIOnly，其 SetIgnoreInput(true) 設在
	//   GameViewportClient（GameInstance 持有、跨 OpenLevel 不重建）→ 不還原的話重載關卡後新玩家完全不能操作。
	//   這裡先還原一次（玩家重生時 PawnClientRestart 也會再保險設一次）。
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
	}

	// 重新載入「當前關卡」＝重置整個場景（玩家 / Boss 全部重生）。bRemovePrefix=true 去掉 PIE 的 UEDPIE_ 前綴。
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, /*bRemovePrefixString=*/true);
	UGameplayStatics::OpenLevel(this, FName(*LevelName));
}
