# RiceNotes

Windows 桌面便利貼小工具：**免安裝，隨開即用**。便利貼、計時、剪貼簿、截圖，一個程式就搞定，記憶體約 20 MB。

[下載最新版](https://github.com/a892842486/rice-notes/releases/latest)

## 功能

- 桌面便利貼：寫清單、打勾、分資料夾、貼圖片
- 拖近自動吸附，一鍵排整齊
- 時鐘、碼錶、倒數、鬧鐘、番茄鐘
- 指令面板：按 Alt+Space 開啟程式、順手算數
- 剪貼簿紀錄、截圖釘在桌面、框選畫面擷取文字
- 右鍵批次改名、視窗分區貼齊（在設定開啟）
- 系統監測、天氣、音樂跳動小工具
- 九套配色主題

## 安裝

1. 從[最新版本](https://github.com/a892842486/rice-notes/releases/latest)下載 `RiceNotesCpp.exe`。
2. 免安裝，點兩下就能用。
3. Windows 若跳出藍色的保護視窗，按「其他資訊」再按「仍要執行」。
4. 想放進開始功能表，到「設定 → 系統」按「安裝到這台電腦」。

## 常用快捷鍵（可在設定修改）

| 快捷鍵 | 功能 |
|---|---|
| Ctrl+Alt+N | 新增便利貼 |
| Ctrl+Alt+H | 全部顯示／收起 |
| Alt+Space | 指令面板 |
| Ctrl+Alt+S | 截圖釘在桌面 |
| Ctrl+Alt+T | 擷取畫面文字 |
| Ctrl+Alt+C | 剪貼簿 |

## 注意事項

- 資料只存在你的電腦（`%APPDATA%\RiceNotesCpp`）。
- 剪貼簿只記文字；釘住的項目以未加密方式儲存，請勿釘密碼。
- 天氣功能需要網路，資料來自 [MET Norway](https://api.met.no/)（CC BY 4.0）。
- 仍在開發中。

## 技術

C++20、Win32、Direct2D，不使用第三方框架。由作者提出需求與測試，與 Claude 協作開發。

內嵌字型：芫荽、清松手寫體、台灣圓體（SIL OFL，見 [fonts](fonts/README.md)）。
