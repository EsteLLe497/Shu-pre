# 制作TODO

## ソースの配置

実ファイルとVisual Studioのフィルターは同じ階層です。cppとhは機能ごとに並べています。

| フォルダ | 担当する機能・編集例 |
|---|---|
| `source/heroine` | ヒロインの移動、座り動作、表情、仕草、視線、スカート補正 |
| `source/title` | タイトルの車内、車窓、光芒、ホコリ、揺れ、配置エディタ |
| `source/ai` | `dialogue`＝AI会話、`events`＝固定会話、`profile`＝人格、`subtitle`＝字幕、`speech`＝音声 |
| `source/framework` | シーン管理、ゲームオブジェクト、入力、衝突、共通型 |
| `source/graphics` | 描画基盤、`animation`＝アニメーション、`toon`＝キャラ描画、`effects`＝汎用エフェクト |
| `source/world` | 田畑、木、地形、空、生き物などの背景 |
| `source/gameplay`・`source/scenes` | プレイヤー、カメラ、敵・物体と、本編・結果シーン |
| `source/editor` | 共通エディタ、`preview`＝モデルプレビュー、`graphicsLab`＝描画検証 |
| `source/audio`・`source/planetarium` | 音声再生基盤・シーン音声と、プラネタリウム |
| `source/main.cpp` | ウィンドウと起動処理 |

includeは `#include "heroine/Heroine.h"` のように `source` を基準とします。
素材・シェーダー・外部ライブラリはプロジェクト直下の既存フォルダを利用します。
例えばタイトルの揺れは `source/title/TitleTrainMotion.cpp`、AIの通信は `source/ai/dialogue/OllamaClient.cpp` から確認できます。


## 保留：会話・音声の高速化

- [ ] Ollama生成・音声合成・再生開始までの所要時間を個別表示。
- [ ] 固定台詞の音声をエディタから事前生成し、保存済み音声を再生。
- [ ] 台詞・声・話速・モデル変更を考慮した音声キャッシュ。
- [ ] Ollamaの事前ロード・常駐延長とVRAM使用量の確認。
- [ ] 自由会話の文単位生成・合成を検討。
- [ ] キーワード固定返答は候補。否定文や文脈による誤発火への対策を検討。

## 優先：座る挙動・スカート補正

- [x] 提供されたSitting.fbxをheroine専用Motionsへ配置し、骨名・長さを確認。
- [x] プレビューと本編で共用する、スカート補正の調整・保存機能。
- [x] F3から座り姿勢の再生・末尾保持・Idleへの復帰を追加。
- [ ] 実画面で座り姿勢とスカートの前・横・後ろの補正角度を調整。
- [ ] 椅子の高さ・向きと足IKの合わせ込み。
- [ ] 座る／立ち上がる専用モーションと状態遷移。
- [ ] 必要に応じて重力・簡易揺れ物・身体や椅子との衝突。

操作・導入範囲は `asset/model/Player_Movement/heroine/SITTING.md` を参照。
