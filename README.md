# IVAN（イワン）日本語化パッチ

Steam 版「IVAN (Iter Vehemens ad Necem)」を日本語で遊べるようにする、非公式のファンメイド日本語化パッチです。
開発元・販売元とは関係ありません。

- サイト（紹介・入れ方）: https://higesho.github.io/ivan-ja/
- ダウンロード: [リリース](https://github.com/higesho/ivan-ja/releases/latest) の `IVAN_JP.zip`
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

## 入れ方

1. `IVAN_JP.zip` の中の `winmm.dll` を、ゲームのフォルダ（`IVAN.exe` があるフォルダ）に置きます。
2. いつもどおり Steam から起動します。

外すときは、`winmm.dll` を消せば英語版に戻ります。
ゲームのファイルは書き換えません。配布物には原作のプログラムやデータは入っていません。

確認した版: Steam 版（IVAN 0.60）

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## ソース

- `src/dll/` … パッチ（`winmm.dll`）のソース。自作の部分は MIT License です（`minhook/` は MinHook の BSD 2-Clause License）。
- `src/tools/` … 訳の表を作る道具と、試験用の道具（MIT License）。
- `data/` … 日本語訳の表（英文と訳の組。`tools/make_data.py` で `text.bin` にして DLL に入れます）。IVAN の文章をもとにしているので、IVAN と同じ GNU General Public License（第 2 版またはそれ以降、`data/COPYING`）で配布します。

## クレジット・権利

- 日本語の表示に美咲フォント（Copyright (C) 2002-2021 Num Kadoma）を使っています。自由に利用・複製・再配布できるフリーソフトウエアです。
- 関数のフックに MinHook（Copyright (C) 2009-2017 Tsuda Kageyu、BSD 2-Clause License）を使っています。
- IVAN は Timo Kiviluoto と Attnam.com の IVAN 開発チームの作品で、GNU General Public License のもとで公開されています。ゲームの画像・文章の権利は原作の権利者にあります。
