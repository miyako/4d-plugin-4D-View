# 4D View

[English](README.md) | 日本語

[4D](https://jp.4d.com)のための表計算プラグインです。フォームの上で入力、計算、書式設定ができます。コードを使えばレコードから表を作り、印刷し、Excelブックとして保存できます。

![エディタ](docs/manual/images/editor-ja.png)

```4d
$area:=cs.ViewKit.Area.new()
$area.range("A1:A2").values:=[[12]; [30]]
$area.range("A3").formula:="=Sum(A1:A2)"
$area.range("A3").bold()
$area.save(File("/DATA/sum.xlsx"))
$area.close()
```

4D 2004付属の4D Viewプラグインの170コマンドをすべて備えているので、以前のコードが再び動きます。

## インストール

`View.bundle`をプロジェクトの`Plugins`フォルダにコピーします。クラスを使う場合は`ViewKit.4dbase`を`Components`にコピーします。4D 21 LTS以降が必要です。

macOS（AppleシリコンとIntel）とWindows x64向けです。Windowsでは自動テストに合格していますが、手作業の確認が一部残っています。 テスト済みの範囲は[現在の状況](docs/STATUS.md)をご覧ください。

## 使い方を学ぶ

- [チュートリアル](Samples/ViewTutorial/README.md)：実行できる10レッスン（英語）
- [マニュアル](docs/manual/README.md)と[コマンドリファレンス](docs/manual/reference/README.md)（英語）
- 4D View 2004からの[移行ガイド](docs/migration/README.md)（英語）
- [製品パンフレット](docs/brochure/4D-View-brochure.ja.pdf)

ビルド方法とリリース手順は[英語版](README.md#build-on-macos)をご覧ください。

## ライセンス

[MIT](LICENSE)。Skia、Dear ImGuiなどのライブラリには[それぞれのライセンス](THIRD-PARTY-NOTICES)が適用されます。4Dは4D SASの商標です。
