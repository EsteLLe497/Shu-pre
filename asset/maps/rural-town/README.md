# 夏の田舎町（仮）

ソリューションを x64 でビルドし、ルートの `StartRuralMap.cmd` を開きます。無人駅の近くから散策できます。F2 でシーンエディターを開き、配置を調整できます。元のマップを編集中に「配置を保存」を押すと、このフォルダーの `scene-layout.txt` に書き込みます。

## マップの作り替え

- 「マップ管理」で元のマップを別名に複製し、編集先を切り替えられます。名前は半角小文字・数字・ハイフン・アンダースコアで入力します。複製先を編集中の「配置を保存」はそのマップに保存します。
- オブジェクトを Shift＋ドラッグで範囲選択します。Ctrl＋クリックで個別に追加・解除できます。「まとめて移動・回転」では、選択全体の中心で回転します。「再接地」は選択物の位置にある地面へ合わせます。両方とも Ctrl＋Z で一括して戻せます。
- 地形ブラシの「滑らかにする」は地面をドラッグして凹凸をならします。「四角く整地する」は高さを指定し、対角の2点をクリックします。範囲の外は「なじみ幅」に合わせて周囲の地形につなぎます。
- 「道路を編集」で制御点を2つ以上置いて確定します。制御点は画面上でドラッグして移動でき、高さはパネルで調整できます。「道路の材質」で土・砂利・アスファルト舗装を選びます。作成済みの道路も、材質を変えて舗装できます。「駅前の既存舗装を表示」で駅前の固定舗装を切り替えられます。

駅前の踏切を渡ると、坂の途中に民家が並びます。西へ曲がると農具小屋を経て12枚の水田を一周でき、東の石畳は神社に続きます。メインの道は坂の頂上を越え、南の木橋と東屋まで下ります。

神社へは森の中の参道から入れます。鳥居をくぐると手水舎があり、境内の奥では石段を上って、鈴と賽銭箱がある拝殿へ進めます。拝殿の背後には柵で区切られた本殿があり、脇から長く伸びた屋根と石積みの基壇が見えます。参拝する拝殿と祭神を祀る本殿の配置は、神社本庁と大豊神社の案内を参考にしました。 [神社本庁](https://www.jinjahoncho.or.jp/omairi/keidai/) ／ [大豊神社](https://ootoyojinja.jp/sanpai/) ／ [流造の構造](https://www.bunkenkyo.or.jp/learn/cultural/glossary/) ／ [参拝の鈴](https://www.jinjahoncho.or.jp/omairi/suzu/)

参道の脇と拝殿の裏には竹藪があります。川沿いは草の土手、礫の浅瀬、石積みが交互に現れ、駅前や分かれ道には案内板、自販機、カーブミラーなどがあります。外周の山並みと斜面を覆う森が、夏見の里を囲みます。

水田の水面は土の畦で囲った地形に沿います。F2 のウォーターブラシで水位を調整でき、稲やあぜ道はシーン上のオブジェクトと地形ブラシで編集できます。

- 「くぼみを満たす」では、地形にカーソルを置くと水張り範囲が出ます。青は閉じた範囲、赤は漏れ経路です。検査半径を 0 にするとマップ端まで、値を入れると周囲だけを検査します。Ctrl＋左クリックで地点を固定してから、地形ブラシで畦を直せます。通常の左クリックで水を張り、Shift＋左クリックで取り除きます。
- 「川を配置・編集」の「川岸の自動ブレンド幅」で、水が届く範囲の周囲に湿った土と砂利を混ぜます。0 で自動ブレンドを解除できます。
- 「海岸を作る」で海につながる端と海面の高さを選びます。「砂浜の斜面ブラシ」を有効にして選んだ端の近くをドラッグすると、ブラシの中心を水際にして海側へ下る地形を作れます。海面より低い地形が選んだ端につながると海水が入り、「砂浜のブレンド幅」で砂の広がりを調整できます。

F2 の「植生ブラシ」で道端の草、シダ、低木、野花、川辺の草を選び、半径と密度を調整して地面をドラッグします。消しゴムは選択中の種類だけ、または全種類に使えます。「配置を保存」で植生もマップに保存されます。

F2 の「環境音」で青い円を確認し、地面をクリックしてゾーンを追加できます。中心、半径、最大音量と WAV を設定し、「配置を保存」でこのマップに保存します。試遊では田んぼに近づくとカエル、川に近づくと水音が聞こえます。

木橋や川沿いの浅場では小魚の群れが泳ぎます。水田のあぜにはカエルがいて、ときどき跳ねます。水田や川岸にはトンボ、参道や駅前にはチョウが飛んでいます。

空には風で流れる雲があり、時刻に合わせて太陽や月が動きます。ゲーム内の一日は既定で現実の 60 分です。エディターの「空と時間」で時刻や一日の長さを変更できます。F2 の試遊は選んだ時刻から始まり、編集に戻ると試遊前の時刻に戻ります。

「空と時間」の「夜」は21時です。2026年8月15日21時（日本時間）の北緯35度・東経139.7度の空を基準に、夏の大三角やさそり座、いて座の星が時刻に合わせて動きます。駅から踏切を渡った先で南南西を見上げると、さそり座と天の川の濃い部分を見つけやすくなります。暗くなると、たまに流れ星が現れます。

夜に F4 を押すと、25の星座の形を薄青い線と星の位置を示す光の輪で確認できます。こと座やさそり座のほか、北斗七星、カシオペヤ座、ヘルクレス座、いるか座などがあり、夜が更けるとペガスス座やアンドロメダ座も東の空で見つけやすくなります。もう一度 F4 を押すと線と輪が消えます。エディターでは「空と時間」の「星座線（F4）」からも切り替えられます。[8月の星図](https://www.nao.ac.jp/contents/astro/chart-list/mono/ja/chart08.pdf)

夕暮れになると、駅前から集落へ向かう道の電柱に電灯が点きます。エディターで電柱を選び、「電柱の電灯」で点灯、光の強さ、照射距離と角度、色、器具の向きを調整できます。夜の見え方は「空と時間」の「夜」で確認できます。「配置を保存」で電柱ごとの設定を保存します。

## 素材の出典

- 星空の星の位置と等級は Yale Bright Star Catalog 第5版を使用。等級5.6以下の星の位置・等級・推定色温度を記録し、ゲームの画面上で光の芯とにじみを描きます。[星表](https://vizier.cds.unistra.fr/viz-bin/VizieR?-source=V/50) ・ [星図](https://www.nao.ac.jp/contents/astro/chart-list/mono/ja/chart08.pdf) ・ [天の川の参考写真](https://www.eso.org/public/images/santerne-3_6-milkyway/) ・ [変換元のライセンス](../../texture/SummerStars-LICENSE.txt)
- `SummerMilkyWay.dds` は天の川の全天写真（ESO/S. Brunier、CC BY 4.0）から、点状の星の光を抑え、天の川の明暗と色を抽出した素材です。[元の全天写真](https://www.eso.org/public/images/eso0932a/) ・ [ライセンス](../../texture/SummerMilkyWay-LICENSE.txt)
- `LunarAlbedo.dds` は NASA Scientific Visualization Studio の月面画像を縮小し、ミップマップ付き DDS に変換したものです。素材のクレジットは NASA SVS、Ernie Wright（USRA）、Noah Petro（NASA/GSFC）。[CGI Moon Kit](https://science.nasa.gov/svs/cgi-moon-kit/)


- `station.glb` は Grab3D の Train Station（CC0 1.0）。駅舎と屋根の色を調整しました。[配布ページ](https://grab3d.com/models/buildings/train-station/)
- `railway.glb` は Grab3D の Straight Railway Track（CC0 1.0）を複製・回転し、直線区間につないだものです。[配布ページ](https://grab3d.com/models/props/railway-track/)
- 本マップで使う `railway-jp.glb` は軌間1,067 mmの単線です。50Nレールの断面、木まくらぎの締結、砕石道床、コンクリートの踏切舗装を参考に制作しました。制作者は ozawa souma（2026/11/29）。[生成スクリプト](../../../tools/blender/generate_rural_railway.py) ／ [鉄道・運輸機構の軌道資料](https://www.jrtt.go.jp/construction/asset/constUsr_05.pdf) ／ [日本製鉄のレール断面図](https://www.nipponsteel.com/product/catalog_download/pdf/K003.pdf) ／ [大鉄工業の保線写真](https://www.daitetsu.co.jp/recruit/recruit/kenshu/slider/slider1.html) ／ [日本軌道工業の踏切舗装版](https://nihonkido.co.jp/soukenngatafumikirihosoubannnokaihatsu-copy)
- `rail-ballast-diff.jpg` と `rail-ballast-nor-gl.jpg` は Poly Haven の Gravel Floor 02（Dimitrios Savva、Jenelle van Heerden、CC0 1.0）。GLB の砕石道床には色を調整した拡散反射マップと法線マップを埋め込んでいます。[配布ページ](https://polyhaven.com/a/gravel_floor_02)
- 木まくらぎは並まくらぎ2号の長さ2,100 mm・幅200 mm・厚さ140 mmを基準にしています。材面には Graphics Lab の Brown Planks 03（CC0 1.0）から切り出した木目を使い、木口の年輪と乾燥割れは生成しています。更新担当は ozawa souma（2026/11/30）。[木まくらぎメーカーの規格表](https://www.sannosuke.co.jp/cn2/jigyou_makuragi.html) ／ [木目の配布ページ](https://polyhaven.com/a/brown_planks_03)
- `crossing.glb` は Innerscene の Level crossing barrier（CC0 1.0）。遮断機を開いた状態に変更しました。[配布ページ](https://www.innerscene.com/tools/library/3d-parts/level-crossing-barrier-e3a613cb)
- 本マップで使う `crossing-jp.glb` は、国内の直かん式遮断機と警報機を参考に制作した夏見踏切のモデルです。制作者は ozawa souma（2026/11/29）。[生成スクリプト](../../../tools/blender/generate_japanese_crossing.py) ／ [京三製作所の踏切機器](https://www.kyosan.co.jp/product/signal06.html) ／ [日本信号の踏切設備解説](https://www.signal.co.jp/products/railway/faq/faq02/)
- `shrine.glb` は初期配置に使った Shinto Shrine by vinish.dev（CC BY 4.0、モデル未改変）。[配布ページ](https://vinish.dev/free-3d-models/japanese-buildings)
- `oak.glb` と `beech.glb` は Spreading Oak と Beech Tree by vinish.dev（CC BY 4.0、モデル未改変）。[配布ページ](https://vinish.dev/free-3d-models/broadleaf-trees)
- `shrine-grove-oak.glb` と `shrine-grove-beech.glb` は同じ樹木モデル（CC BY 4.0）の幹と葉の色を境内用に調整したものです。[配布ページ](https://vinish.dev/free-3d-models/broadleaf-trees)
- `natural-beech.glb` と `natural-plane.glb` は tevy の European Beech と Plane Tree の LOD2（CC0 1.0）です。メッシュとテクスチャを読み込み可能な形式に変換し、色を調整しました。[European Beech](https://tevy.dev/models/european-beech) ／ [Plane Tree](https://tevy.dev/models/plane-tree)
- `wild-meadow-grass.glb` と `wild-meadow-grass-far.glb` は tevy の Wild Grass Clump の LOD1 と LOD2（CC0 1.0）です。メッシュとテクスチャを変換し、色を調整しました。植生ブラシの「道端の草」が使用します。[Wild Grass Clump](https://tevy.dev/models/grass-clump)
- `torii.glb` は初期配置に使った Embossify の Torii gate（CC0 1.0）。朱色を頂点カラーからマテリアルに変更しました。[配布ページ](https://www.embossify.com/models/torii-gate)
- `wood.jpg` は Poly Haven の Wood Planks、作者は Amal Kumar（CC0 1.0）。[配布ページ](https://polyhaven.com/a/wood_planks)
- 「夏見」の駅名標、木橋、稲、東屋、民家、農具小屋、電柱と電線、石垣、野花などの小物は、この仮マップ用に作成したモデルです。
- 境内の拝殿、鳥居、手水舎、賽銭箱、石畳と石段、柵、苔石、低木、シダはこの仮マップ用に作成したモデルです。
- 本殿の追加、拝殿の鈴と鈴緒、手水舎の吐水口と柄杓、境内の植栽、葉擦れ・水音・土と石畳の足音。更新担当は ozawa souma（2026/12/01）。
- `valley-*` は夏見の里用に作成した竹藪、土手の石積み、礫、案内板、小物、外周の山林です。田園風景の見せ方には『NOSTALGIC TRAIN』の公式資料を参考にしました。[AMATA Games プレスキット](https://amata.games/support/press-kit/nostalgic-train/)
- `valley-weathered-stone.png` / `valley-mountain-ground.png` は新規作成した石肌と斜面のテクスチャです。遠景の森には、tevy の樹木（CC0 1.0）から描画した `valley-forest-atlas.png` を使っています。
- `asset/Audio/rural-town/river.wav` は Siddharth Patil（Ksd5）の Swale.ogg（CC0 1.0）。抜粋をモノラル WAV に変換し、音量とループのつなぎ目を調整しました。[配布ページ](https://commons.wikimedia.org/wiki/File:Swale.ogg)
- `asset/Audio/rural-town/frogs.wav` は Koba-chan の Frogs note02.ogg。抜粋をモノラル WAV に変換し、音量とループのつなぎ目を調整しました。この WAV は [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/) で配布します。[配布ページ](https://commons.wikimedia.org/wiki/File:Frogs_note02.ogg)

[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) ／ [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
