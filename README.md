# Runeal · 花霞

C++20 と Vulkan 1.3 で作った 3D ゲームエンジンです。サンプルの「花霞」では、桜の下を歩き、橋を渡って五つの灯を集めると、湖に月が昇ります。世界の形、動き、音はコードで生成します。

![花霞のゲーム開始地点。石灯籠の奥に最初の灯が見える](docs/images/01-Game.png)

## Windows で遊ぶ

**配布用 ZIP をすべて展開して `Ultra.cmd` を開くと、最高画質のプレイ設定で「五つの灯」が始まります。** `Hanagasumi.exe` を直接開くと従来どおり High で始まります。どちらも時間方向のアンチエイリアシング（TAA）を使います。

Windows x64、Vulkan 1.3 対応ドライバー、キーボード、マウスを使います。開発用 SDK は不要です。起動時に地形と建物を生成し、タイトルバーに進行状況を表示します。Ultra の初回は遠景用モデルの生成にも時間がかかります。

| 操作 | キー |
|---|---|
| 歩く、走る、跳ぶ | WASD、左 Shift、Space |
| 視点、ズーム | マウスまたは矢印キー、ホイール |
| 灯集めを最初から、現在位置をリセット | G、R |
| 歩行と飛行を切り替え、下降と上昇 | F、Q と E |
| 撮影地点に移動、自動カメラ | 1 ～ 6、C |
| 時間帯を変更、環境の動きを止める | T、Enter |
| PNG 保存、消音 | P、M |
| FPS、GPU 時間、三角形数を表示 | F3 |
| 全画面、マウス解放、終了 | F11、Tab、Esc |

水色の光に近づくと灯がともります。画面外の灯は矢印で示します。途中で F、C、数字キーを押すと散策に移ります。自由飛行で始めるには `Studio/Flight.cmd`、音楽に合わせた 24 秒の周遊には `Studio/Tour.cmd` を使います。

### Ultra で散策・計測する

展開先で PowerShell を開くと、解像度や開始地点を指定できます。F11 でモニターの解像度に切り替えられます。

```powershell
.\Hanagasumi.exe --quality ultra --taa --view 1 --size 1920x1080
.\Hanagasumi.exe --game --quality ultra --taa --profile
.\Benchmark-Ultra.cmd
```

`--quality ultra` だけでも最適化は有効です。コマンドから TAA を使うときは `--taa` を付けてください。`Benchmark-Ultra.cmd` は同じ道を歩く 600 フレームを 1920 × 1080 で計測し、結果を `Ultra-*.txt` に保存します。[計測条件と描画の仕組み](docs/performance.md)も参照してください。

## 二つの描画モード

| | プレイ | 高精細な静止画 |
|---|---|---|
| 実行ファイル | Hanagasumi.exe | Studio/RunealPhoto.exe |
| CMake ターゲット | `runeal_valley` | `runeal_photo` |
| 主な処理 | Vulkan ラスタライズ、視錐台カリング、LOD、影、反射、時間方向の AA | Vulkan Ray Query、複数回反射、屈折、吸収、散乱、被写界深度、HDR 現像 |
| 水 | 波と鏡像、深度を使った屈折 | FFT 波面、反射と透過の光路分岐、集光、水面への追従 |
| 想定 | 連続描画と操作 | RTX 5080 級の GPU で時間をかけて積算 |

![夕景の撮影例。夕日と五重塔が湖面に反射している](docs/images/02-Lake.png)
![睡蓮の接写。花弁の下に水中の茎が見える](docs/images/03-Lily.png)

Windows 版の `Studio/Sunset-4K.cmd` と `Studio/Lily-4K.cmd` は 3840 × 2160、128 サンプル／画素、最大 7 回の拡散・光沢反射で撮影します。結果は同じフォルダーの PNG に保存します。レイ・クエリ、加速構造、非一様テクスチャインデックスに対応した Vulkan GPU が必要です。ゲーム中の P キーは現在のプレイ画面を保存します。

上の写真は開発中の試写です。夕景は 1152 × 648、21 サンプル／画素、睡蓮は 896 × 504、30 サンプル／画素です。開発機では同じ光輸送コードを Embree で走らせ、空・波・集光と現像に Vulkan、ノイズ除去に Open Image Denoise を使いました。配布版の撮影ツールは Vulkan で光線を追跡し、内蔵のウェーブレットフィルターを使います。モデルや解像度、ノイズ除去の違いにより、試写とは細部が変わります。

## ビルド

CMake 3.22 以上、C++20 コンパイラー、Vulkan 1.3 SDK と `glslc` が必要です。GLM と GLFW は検出されなければハッシュを固定したソースを取得します。Linux でウィンドウを使う場合は X11 開発ヘッダー、音を出す場合は ALSA 開発ヘッダーも用意します。

Windows の Visual Studio 2022 Developer PowerShell での例です。

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\examples\Release\runeal_valley.exe
```

Linux の Ninja での例です。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/examples/runeal_valley
```

ゲームにはフォントとコンパイル済み SPIR-V が埋め込まれます。実行時の作業ディレクトリにアセットを配置する必要はありません。Visual Studio から再配布するときは使用した Visual C++ ランタイムも確認してください。配布済みの Windows 版には MinGW-w64 の静的ランタイムを使っています。

### 自分のシーンを作る

`add_subdirectory(RUNEAL)` と `target_link_libraries(my_game PRIVATE Runeal::runeal)` でライブラリーを組み込めます。次のコードは空と金属球を描き、1 枚の PNG に保存します。

```cpp
#include <runeal/runeal.hpp>

int main() {
    using namespace runeal;
    Scene scene;
    scene.camera = {{0, 1.4f, 4}, {0, 1, 0}, {0, 1, 0}, 42};
    Geometry g;
    g.sphere(place({0, 1, 0}), srgb(0xd3a559), 96, 48);
    Material metal;
    metal.metallic = 0.85f;
    metal.roughness = 0.24f;
    scene.add({scene.mesh(g.finish()), scene.material(metal)});
    Renderer renderer;
    Image frame;
    renderer.render(scene, &frame);
    frame.write("first.png");
}
```

- [エンジンの構成と組み込み方](docs/engine.md)に、更新ループ、glTF、カメラ、照明、撮影、再ビルド手順をまとめました。
- [天体模型](examples/orbit/main.cpp)は小さな別世界を作る例です。環境マップと親子変換の使い方を追えます。
- [花霞](examples/valley)は広いシーンの構築例です。[五つの灯](examples/valley/journey.cpp)と[日本語の HUD](examples/valley/hud.cpp)がゲーム部分です。
- [マンタの生成例](examples/tide/make_manta.cpp)はスキニングとアニメーション付き GLB を書き出します。
- [依存ライブラリーの表記](third_party/notices/Libraries.txt)と[明朝体のライセンス](examples/valley/fonts/OFL.txt)を同梱しています。

Windows 向けの実行確認には Wine とソフトウェア Vulkan を使用しています。実機でのフレームレートや市販タイトルとの画質比較は未計測です。
