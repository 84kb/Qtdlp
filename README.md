# Qtdlp

Qt/C++ (Qt6 Widgets) で作成した `yt-dlp` 用GUIです。

## 主な機能

- `yt-dlp` のURLダウンロードをGUI操作
- 追加引数入力で全オプションを透過的に利用可能
- 並列ダウンロード（最大同時実行数を指定）
- 実行ログ表示、個別停止、全停止
- YouTube Data API v3 キーでチャンネル監視
- 新着動画検出時に自動ダウンロード投入
- `QSettings` による設定永続化
- i18n 基盤（`en` / `ja`）

## 事前準備

- Qt 6.5+ (Widgets/Network/LinguistTools)
- CMake 3.21+
- `yt-dlp` 実行ファイル
- （任意）YouTube Data API v3 キー

## ビルド

```bash
cmake -S . -B build
cmake --build build --config Release
```

MinGW版Qtを使う場合（この環境の想定）:

```bat
build_mingw.cmd
```

MSVC版Qtを使う場合:

```bat
build_msvc.cmd
```

## 翻訳ファイル

実行時は `qtdlp_<lang>.qm` を実行ファイルと同じ階層の `i18n/` に配置します。

例:

```bash
lrelease i18n/qtdlp_ja.ts -qm build/i18n/qtdlp_ja.qm
lrelease i18n/qtdlp_en.ts -qm build/i18n/qtdlp_en.qm
```

## 使い方

1. `yt-dlp path` を設定（通常は `yt-dlp`）
2. URL/保存先/フォーマット/追加引数を入力
3. `Add Task` で投入
4. Channel Monitor タブで API キーと Channel ID を設定して監視開始

## 実行時DLL不足の対策（Qt6Widgets.dll など）

`Qtdlp.exe` 単体では動かず、Qt DLL/プラグインの同梱が必要です。  
以下を実行して配布フォルダを作成してください。

```bat
deploy_mingw.cmd
```

出力先:

`dist\Qtdlp\Qtdlp.exe`

MSVC版の配布フォルダ作成:

```bat
deploy_msvc.cmd
```

出力先:

`dist\Qtdlp-msvc\Qtdlp.exe`

## 補足

- 監視機能はチャンネルID（`UC...`）を前提とし、アップロードプレイリストを利用します。
- 初回監視時は直近動画を既知扱いにし、2回目以降の新着のみ自動投入します。
