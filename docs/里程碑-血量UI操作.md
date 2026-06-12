# 血量系統 + HUD 血條：編輯器操作清單

> 目標：畫面左上出現紅色血條，用兩顆測試按鈕扣血/回血看血條即時變化。
> 不需要角色模型或動畫，也不需要建任何 GameplayEffect（血量初始值由程式預設 100/100）。
>
> 程式端（Claude 已完成並編譯）：
> - `GetHealth()` / `GetMaxHealth()` / `GetHealthPercent()`：給 UI 綁定（BlueprintPure）。
> - `DebugApplyHealthDelta(float Delta)`：測試用，正=回血、負=扣血（BlueprintCallable）。
> - `BP_PlayerCharacter` 有 **HUD Widget Class** 欄位，遊戲開始會自動建立並顯示你指定的 HUD。

---

## 步驟 1：建立 HUD Widget（WBP_HUD）
1. 開專案，Content Drawer 進 `Content/FightDemo/UI`。
2. 右鍵 > **User Interface** > **Widget Blueprint**；若跳出選父類別，選 **User Widget**。命名 `WBP_HUD`，雙擊開啟（進入 UMG Designer）。

## 步驟 2：放血條（Progress Bar）
1. 左側 **Palette** 搜尋 **Progress Bar**，拖到中間畫布上。
2. 選取它，右側 **Details**：
   - **Anchors** 選左上角預設；**Position X** = 50、**Y** = 40；**Size X** = 400、**Y** = 28。
   - **Progress > Percent** = 1.0。
   - **Appearance > Fill Color and Opacity** 設成紅色（R=1, G=0, B=0）。
   - （可選）在 Hierarchy 把它改名為 `HealthBar`。

## 步驟 3：把血條綁到血量百分比（Percent Binding）
1. 選取血條 > Details > **Progress > Percent** 右邊的 **Bind** 下拉 > **Create Binding**。會自動產生一個回傳 float 的函式並切到圖表。
2. 在圖表裡接：
   - 右鍵搜尋 **Get Owning Player Pawn**，拉出它的回傳 pin
   - 接 **Cast to BP_PlayerCharacter**
   - 從 **As BP Player Character** 拉出，接 **Get Health Percent**
   - 把 **Get Health Percent** 的回傳接到 **Return Node 的 Return Value**
   - 執行線：函式入口 → Cast → Return（Cast Failed 不接，失敗時自動回傳 0）
3. 左上 **Compile**。

## 步驟 4：（可選）顯示血量數字
1. Palette 拖一個 **Text** 到畫布（血條上方）。
2. 選它 > Details > **Content > Text** > Bind > Create Binding。
3. 圖表：Get Owning Player Pawn → Cast to BP_PlayerCharacter → 用 **Get Health** 與 **Get Max Health** 兩個值，接 **Format Text**（格式字串如 `{cur} / {max}`，把兩個值轉 Text 後填入）→ 接 Return Value。Compile。

## 步驟 5：放兩顆測試按鈕（扣血 / 回血）
1. Palette 拖一個 **Button** 到畫布（血條下方）。再從 Palette 拖一個 **Text** 到 Hierarchy 中那顆 Button 底下（讓 Text 成為按鈕的子物件），把 Text 內容設為 `-10`。
2. 再放第二顆 Button，子 Text 設 `Heal +20`。
3. 選第一顆按鈕 > Details 捲到 **Events** > 點 **On Clicked** 旁的 **+**，會切到圖表並產生 `On Clicked (Button_0)` 節點。
   - 接：Get Owning Player Pawn → Cast to BP_PlayerCharacter → **Debug Apply Health Delta**，**Delta = -10**。執行線：On Clicked → Cast → DebugApplyHealthDelta。
4. 選第二顆按鈕，同樣加 On Clicked：Get Owning Player Pawn → Cast → **Debug Apply Health Delta**，**Delta = 20**。
5. Compile。

## 步驟 6：讓滑鼠能點按鈕（Event Construct）
> 遊戲預設是「Game Only」輸入模式，滑鼠不會點到 UI。加兩個節點讓滑鼠可用。
1. 在 WBP_HUD 的 **Graph** 分頁，找到（或右鍵新增）**Event Construct**。
2. 從 Event Construct 接：
   - **Get Owning Player**（PlayerController）→ **Set Show Mouse Cursor** = ✔（true）
   - 再接 **Set Input Mode Game and UI**（Target = Get Owning Player）
3. Compile。
   （這是暫時的測試設定；之後做正式戰鬥時會移除，遊戲不會顯示滑鼠。）

## 步驟 7：把 HUD 指派給玩家角色
1. 開 `BP_PlayerCharacter` > 工具列 **Class Defaults**。
2. Details 的 **UI** 分類，**HUD Widget Class** = `WBP_HUD`。
3. **Compile** + **Save**。

## 步驟 8：PIE 測試
1. 開 `L_BossArena`，按 **Play**。
2. 左上應出現滿血紅條（與數字）。滑鼠點 **-10** 數次 → 血條下降；點 **Heal +20** → 上升；血量被夾在 0～100。
3. （交叉驗證）按 `` ` `` 開主控台輸入 `showdebug abilitysystem`，可看到 Health 屬性同步變化；再按一次關閉。

---

## 完成後回報
- 血條有沒有出現、點按鈕會不會即時升降、數字對不對。
- 接著我們做**體力（Stamina）**：同一套模式加 `GetStaminaPercent()` 與體力條，並讓動作消耗體力、靜止時回復。之後再把血量接上正式的 `GE_Damage`（給之後的攻擊使用）。
