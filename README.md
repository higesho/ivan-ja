# IVAN（イワン）日本語化パッチ

「IVAN (Iter Vehemens ad Necem)」を日本語で遊べるようにする、非公式のファンメイド日本語化パッチです。Steam 版と、公式サイト（https://attnam.com/projects）で配布している Windows 版の両方に対応しています。
開発元・販売元とは関係ありません。

- サイト（紹介・入れ方）: https://higesho.github.io/ivan-ja/
- ダウンロード: [リリース](https://github.com/higesho/ivan-ja/releases/latest) の `IVAN_JP.zip`
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

## 入れ方

1. `IVAN_JP.zip` の中の、遊ぶ版のフォルダ（`Steam版` か `公式配布版`）の `winmm.dll` を、ゲームのフォルダ（`IVAN.exe` / `ivan.exe` があるフォルダ）に置きます。
2. いつもどおり起動します。

外すときは、`winmm.dll` を消せば英語版に戻ります。
ゲームのファイルは書き換えません。配布物には原作のプログラムやデータは入っていません。

確認した版: Steam 版（IVAN 0.60、64 ビット）、公式配布版（IVAN-v060-win、32 ビット）

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## ソース

- `src/dll/` … パッチ（`winmm.dll`）のソース。自作の部分は MIT License です（`minhook/` は MinHook の BSD 2-Clause License）。Visual Studio 2022 で `build.bat`（Steam 版、x64）／ `build.bat x86`（公式配布版、x86。vcvars32 の環境で）。32 ビット版の `minhook/src/hde/hde32.*` は hde64 を包む自作の代わりです。
- `src/tools/` … 訳の表を作る道具と、試験用の道具（MIT License）。
- `data/` … 日本語訳の表（英文と訳の組。`tools/make_data.py` で `text.bin` にして DLL に入れます）。IVAN の文章をもとにしているので、IVAN と同じ GNU General Public License（第 2 版またはそれ以降、`data/COPYING`）で配布します。

## クレジット・権利

- 日本語の表示に美咲フォント（Copyright (C) 2002-2021 Num Kadoma）を使っています。自由に利用・複製・再配布できるフリーソフトウエアです。
- 関数のフックに MinHook（Copyright (C) 2009-2017 Tsuda Kageyu、BSD 2-Clause License）を使っています。
- IVAN は Timo Kiviluoto と Attnam.com の IVAN 開発チームの作品で、GNU General Public License のもとで公開されています。ゲームの画像・文章の権利は原作の権利者にあります。
