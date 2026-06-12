// FightDemo — Boss 開場演出元件 實作
#include "Encounter/FightBossEncounterComponent.h"

#include "Characters/FightPlayerCharacter.h"
#include "Characters/FightCharacterBase.h"
#include "UI/FightBossHealthBarWidget.h"
#include "UI/FightVictoryWidget.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "Engine/World.h"

UFightBossEncounterComponent::UFightBossEncounterComponent()
{
	// 純 Timer 驅動，不需要 Tick。
	PrimaryComponentTick.bCanEverTick = false;
}

void UFightBossEncounterComponent::BeginPlay()
{
	Super::BeginPlay();

	// 綁本元件 owner（Boss）的「死亡動畫播完」事件 → 顯示勝利畫面（等死亡動畫定格後才淡入，不是死亡當下）。
	// 即使沒觸發開場（debug 直接打死）也會生效。
	if (AFightCharacterBase* Boss = Cast<AFightCharacterBase>(GetOwner()))
	{
		Boss->OnDeathAnimFinished.AddDynamic(this, &UFightBossEncounterComponent::OnBossDied);
	}
}

void UFightBossEncounterComponent::OnBossDied()
{
	// 一次性（OnDeath 理論上只廣播一次，仍防呆）。
	if (bVictoryShown || !VictoryWidgetClass)
	{
		return;
	}
	bVictoryShown = true;

	APlayerController* PC = GetPC();
	if (!PC)
	{
		return;
	}

	VictoryWidget = CreateWidget<UFightVictoryWidget>(PC, VictoryWidgetClass);
	if (VictoryWidget)
	{
		VictoryWidget->AddToViewport(90); // 蓋在 HUD/血條上、但低於 Game Over(100)
		VictoryWidget->StartVictorySequence(); // 自動：淡入→停留→淡出→自我移除
	}
}

APlayerController* UFightBossEncounterComponent::GetPC() const
{
	return UGameplayStatics::GetPlayerController(this, 0);
}

AFightPlayerCharacter* UFightBossEncounterComponent::GetPlayerCharacter() const
{
	if (const APlayerController* PC = GetPC())
	{
		return Cast<AFightPlayerCharacter>(PC->GetPawn());
	}
	return nullptr;
}

void UFightBossEncounterComponent::StartEncounter(AActor* IntroCamera)
{
	// 一次性：已觸發過直接忽略。
	if (bStarted)
	{
		return;
	}
	bStarted = true;
	IntroCameraActor = IntroCamera;

	OnEncounterBegin.Broadcast();

	// 凍結玩家（停移動 + 鎖輸入），並開始淡出 HUD。快取「這個」pawn，結束時用它解凍（防中途換 pawn）。
	AFightPlayerCharacter* Player = GetPlayerCharacter();
	CachedPlayer = Player;
	if (Player)
	{
		if (bFreezePlayerDuringIntro)
		{
			Player->EnterCinematic();
		}
		Player->SetHUDVisible(false, HUDFadeOutTime);
	}

	// HUD 淡出後 → 相機淡入黑。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_FadeToBlack, FMath::Max(HUDFadeOutTime, 0.01f), false);
	}
}

void UFightBossEncounterComponent::Step_FadeToBlack()
{
	// 相機淡入黑並 hold（畫面從正常→全黑、維持全黑）。
	if (APlayerController* PC = GetPC())
	{
		if (APlayerCameraManager* CamMgr = PC->PlayerCameraManager)
		{
			CamMgr->StartCameraFade(0.0f, 1.0f, FMath::Max(FadeToBlackTime, 0.01f), FadeColor,
				/*bShouldFadeAudio=*/false, /*bHoldWhenFinished=*/true);
		}
	}

	// 淡入黑完成後 → 在全黑中切相機。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_SwitchToIntroCam, FMath::Max(FadeToBlackTime, 0.01f), false);
	}
}

void UFightBossEncounterComponent::Step_SwitchToIntroCam()
{
	// 全黑中：硬切到開場相機（BlendTime 0），玩家看不到切換。
	if (APlayerController* PC = GetPC())
	{
		if (IntroCameraActor)
		{
			PC->SetViewTargetWithBlend(IntroCameraActor, 0.0f);
		}
	}

	// 全黑停留 BlackHoldTime 後 → 淡出黑（這段就是「黑畫面要停多久」可調的部分）。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_FadeFromBlack, FMath::Max(BlackHoldTime, 0.01f), false);
	}
}

void UFightBossEncounterComponent::Step_FadeFromBlack()
{
	// 淡出黑：露出開場相機框住的 Boss。
	if (APlayerController* PC = GetPC())
	{
		if (APlayerCameraManager* CamMgr = PC->PlayerCameraManager)
		{
			CamMgr->StartCameraFade(1.0f, 0.0f, FMath::Max(FadeFromBlackTime, 0.01f), FadeColor, false, false);
		}
	}

	// 黑畫面淡出後 → 播 Boss 出場動畫。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_PlayIntroMontage, FMath::Max(FadeFromBlackTime, 0.01f), false);
	}
}

void UFightBossEncounterComponent::Step_PlayIntroMontage()
{
	bIntroMontageHandled = false;
	UWorld* World = GetWorld();

	// 在 Boss（擁有者）身上播出場動畫（DefaultSlot）。
	if (IntroMontage)
	{
		if (ACharacter* BossChar = Cast<ACharacter>(GetOwner()))
		{
			const float MontageLen = BossChar->PlayAnimMontage(IntroMontage);
			if (MontageLen > 0.0f)
			{
				// 綁「montage 真正結束」回呼 → 精準等到動畫播完才拉回，不靠估算時間。
				// 故設計師之後調整動畫長度 / Rate Scale / play rate，鏡頭都會跟著正確的結束時間拉回。
				if (USkeletalMeshComponent* BossMesh = BossChar->GetMesh())
				{
					if (UAnimInstance* AnimInst = BossMesh->GetAnimInstance())
					{
						FOnMontageEnded EndDel;
						EndDel.BindUObject(this, &UFightBossEncounterComponent::OnIntroMontageEnded);
						AnimInst->Montage_SetEndDelegate(EndDel, IntroMontage);
					}
				}

				// 後援計時器：萬一結束回呼沒觸發（極端情況）仍會拉回；多給 2s 緩衝，正常下回呼先到。
				if (World)
				{
					World->GetTimerManager().SetTimer(StepTimer, this,
						&UFightBossEncounterComponent::Step_ReturnToPlayer, MontageLen + PostMontageHold + 2.0f, false);
				}
				return;
			}

			// 回傳 0 = Boss 沒有 AnimInstance（未指定 Anim Class / ABP）或 montage 無法播放 → 出場動畫靜默不播。
			UE_LOG(LogTemp, Warning, TEXT("[Encounter] IntroMontage 指定了，但 Boss '%s' PlayAnimMontage 回傳 0 → 出場動畫沒播。請確認 BP_BossCharacter 的 Mesh 有指定 Anim Class（ABP_Boss），且 montage Slot=DefaultSlot。"),
				*GetNameSafe(GetOwner()));
		}
	}

	// 無 montage（或播不出來）：停留 IntroHoldTime 後拉回。
	if (World)
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_ReturnToPlayer, FMath::Max(IntroHoldTime, 0.01f), false);
	}
}

void UFightBossEncounterComponent::OnIntroMontageEnded(UAnimMontage* /*Montage*/, bool /*bInterrupted*/)
{
	if (bIntroMontageHandled)
	{
		return; // 後援計時器或重複回呼已處理過。
	}
	bIntroMontageHandled = true;

	// 動畫真正播完（或被打斷）→ 取消後援、等 PostMontageHold 再拉回鏡頭。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_ReturnToPlayer, FMath::Max(PostMontageHold, 0.01f), false);
	}
}

void UFightBossEncounterComponent::Step_ReturnToPlayer()
{
	bIntroMontageHandled = true; // 防後援計時器先到後，montage 結束回呼又重複排程。

	// 鏡頭平滑拉回玩家。
	if (APlayerController* PC = GetPC())
	{
		if (APawn* PlayerPawn = PC->GetPawn())
		{
			PC->SetViewTargetWithBlend(PlayerPawn, FMath::Max(ReturnBlendTime, 0.0f), VTBlend_Cubic);
		}
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&UFightBossEncounterComponent::Step_Finish, FMath::Max(ReturnBlendTime, 0.01f), false);
	}
}

void UFightBossEncounterComponent::Step_Finish()
{
	// 還原玩家控制 + 淡入 HUD。用「開場時快取的同一個 pawn」解凍（避免中途換 pawn 卡輸入）。
	if (AFightPlayerCharacter* Player = CachedPlayer.Get())
	{
		if (bFreezePlayerDuringIntro)
		{
			Player->ExitCinematic();
		}
		Player->SetHUDVisible(true, HUDFadeInTime);
	}

	// 建立並淡入 Boss 血條，綁到 Boss（擁有者）。
	if (BossHealthBarClass)
	{
		if (APlayerController* PC = GetPC())
		{
			HealthBarWidget = CreateWidget<UFightBossHealthBarWidget>(PC, BossHealthBarClass);
			if (HealthBarWidget)
			{
				HealthBarWidget->AddToViewport();
				if (AFightCharacterBase* BossChar = Cast<AFightCharacterBase>(GetOwner()))
				{
					HealthBarWidget->BindToBoss(BossChar);
				}
				HealthBarWidget->SetBarVisible(true, BarFadeInTime);
			}
		}
	}

	// 正式進入戰鬥：Boss AI（里程碑6）綁 OnCombatStart 啟動 BT。
	bCombatActive = true;
	OnCombatStart.Broadcast();
}
