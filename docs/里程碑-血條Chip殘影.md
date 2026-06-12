# Chip 殘影血條（C++ 版 FightStatBarWidget）：編輯器操作

> 做法：chip/殘影邏輯已寫在 C++ 基底類別 `FightStatBarWidget`（含 NativeTick 內插）。
> 設計師只需：把 `WBP_StatBar` 父類別改成它、清掉舊的圖表節點、確認兩條 bar 命名、設顏色 → 零接線。
> 手感數值（停留/追趕/回血速度、顏色）都在 Details 可調，免重編譯。

## C++ 對外提供
- 函式 `SetTargetPercent(float 0~1)`：每幀由 HUD 餵入目標百分比。
- Details 可調欄位（StatBar 分類）：`Chip Delay`(0.4)、`Chip Drain Speed`(4.0)、`Heal Speed`(10)、`Fill Color`、`Chip Color`。
- 自動綁定：WBP 內必須有兩個 Progress Bar，名稱**正好**是 `FillBar`（上層主條）與 `ChipBar`（下層殘影）。

---

## A. 改造 WBP_StatBar
1. 開 `WBP_StatBar`。
2. **File > Reparent Blueprint** → 搜 `FightStatBarWidget` → 選它。
3. **清掉舊的 Blueprint 邏輯**（C++ 已接管，留著會衝突/重複驅動）：
   - My Blueprint > **FUNCTIONS** > 對 `SetTargetPercent` 右鍵 > **Delete**（**一定要刪**，和 C++ 同名函式會衝突）。
   - Event Graph：框選 **Event Tick 那一整串節點** → Delete（Event Tick 事件本身可留可刪）。
   - My Blueprint > **VARIABLES**：刪掉 `TargetPercent / ChipPercent / ChipDelayTimer / bInitialized / ChipDelay / ChipDrainSpeed`（以及若有自建的 FillColor/ChipColor）。
4. 確認 Hierarchy 兩條 Progress Bar 名稱**正好**是 `FillBar`、`ChipBar`，且各自 **Is Variable** 勾選。
5. **保留** Designer 裡的兩個關鍵外觀設定（C++ 不會動這兩個）：
   - **FillBar**：Style > Background Image > Tint **Alpha = 0**（去背，才看得到殘影）。
   - **ChipBar**：Style > Background Image > Tint = 深灰（整條軌道底）。
   - （填充色 Fill Color 不用在這設，改由 C++ 的 Fill Color / Chip Color 套用。）
6. **Compile**（左上）。應綠燈。
   - 若報 `BindWidget ... FillBar/ChipBar not found` → 名稱沒對上，回 Designer 改名再 Compile。
7. 點工具列 **Class Defaults** → Details 找 **StatBar | Colors / Tuning** → 設 `Fill Color`(紅)、`Chip Color`(白)、需要時調 `Chip Delay`/`Chip Drain Speed`/`Heal Speed`。

## B. 在 WBP_HUD 放上並餵值
1. 開 `WBP_HUD`。若還有舊的單一 Progress Bar → **刪掉**（它的 Percent 綁定會一起消失）。
2. Palette > **User Created** 拖 `WBP_StatBar` 進 Canvas → 命名 `PlayerHealthBar`。
3. 選它 > Canvas Slot：取消 Size To Content、給 **Size**（例 400x28）與 Position。
4. （可選）Details 覆蓋這條的 `Fill Color`/`Chip Color`/`Chip Delay` 等（每條 instance 可不同）。
5. **餵值**：WBP_HUD 的 **Event Tick** →
   `Get Owning Player Pawn` → `Cast To BP_PlayerCharacter` → `Get Health Percent` → `PlayerHealthBar` → **Set Target Percent**。
6. 保留原本的 **-10 / Heal +20 測試按鈕** 與 **Event Construct（顯示滑鼠）**。
7. Compile + Save。

## C. 測試（PIE）
- 開 `L_BossArena` 按 Play。滿血紅條。
- 點 **-10**：紅條立即降、白殘影停約 0.4s 再平滑縮回。
- 點 **Heal +20**：紅條平滑回升、殘影跟上。
- 調手感：選 `PlayerHealthBar` instance → Details 改 `Chip Delay` / `Chip Drain Speed` / `Heal Speed`（即改即可重 Play 測，免重編譯）。

## 之後複用
- **體力條 / Boss 條**：再拖一個 `WBP_StatBar`，改 instance 的 `Fill Color`/`Chip Color`，餵不同來源的百分比即可。
  - 體力：需先請 Claude 在 C++ 補 `GetStaminaPercent()`（Blueprint 目前拿不到體力值）。
  - Boss：需先取得 Boss 參考（之後做 Boss 時處理）。
- 想改「行為邏輯」（例如加受擊閃白）才需要動 C++ + 重編譯；改數值/顏色都不用。
