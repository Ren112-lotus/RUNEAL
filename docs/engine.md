# Runeal を組み込む

## 小さなゲームから始める

`RUNEAL` ディレクトリと自作の `main.cpp` が並んでいる場合の CMakeLists.txt です。

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyWorld LANGUAGES CXX)
add_subdirectory(RUNEAL)
add_executable(my_world main.cpp)
target_link_libraries(my_world PRIVATE Runeal::runeal)
```

次の例では付属のマンタを読み、ボーンを動かします。実行時の第 1 引数に `RUNEAL/examples/tide/manta.glb` を指定してください。マウスで見回し、WASD で移動、Esc で終了します。

```cpp
#include <runeal/runeal.hpp>

int main(int argc, char** argv) {
    using namespace runeal;
    if (argc != 2) return 1;
    Window window({1280, 720}, "Manta");
    RendererConfig config;
    config.temporalAA = true;
    Renderer renderer(config, &window);
    Scene scene;
    auto ray = loadGltf(scene, argv[1]);
    scene.camera = {{0, 1.8f, 6}, {0, 0, 0}, {0, 1, 0}, 45};
    FlyCamera fly;
    Loop loop;
    window.captureMouse(true);
    loop.input = [&](const Input& keys, double dt) {
        if (keys.pressed(Key::Escape)) window.close();
        if (keys.pressed(Key::F11)) window.fullscreen(!window.fullscreen());
        fly.update(scene.camera, keys, float(dt), true);
    };
    loop.frame = [&](float) {
        if (!ray.animations.empty()) ray.animations.front().apply(scene, scene.time);
    };
    loop.run(window, renderer, scene);
}
```

`Window` は `Renderer` より先に作り、後で破棄します。画面を使わない場合は `Renderer` にウィンドウを渡さず、`render(scene, &image)` で描画できます。

## 世界の単位と実装箇所

長さは m、時間は秒、Y が上です。カメラの縦画角は度、回転と太陽の視半径はラジアンです。色は線形 RGB で扱い、16 進の sRGB 色には `srgb(0xffcc66)` を使います。乱数の種を固定すると同じ実装内で景色を再生成できます。

| 作りたいもの | API と使用例 |
|---|---|
| 静的な地形と建物 | `Scene::add` はメッシュを共有し、配置ごとの行列を保持します。[五重塔と橋](../examples/valley/architecture.cpp) |
| 動かす物体 | `Scene::spawn` と `Scene::node` で階層を作ります。破棄したノードは `alive` で判定します。[燕の羽](../examples/valley/swallow.cpp) |
| 形状と植生 | `Geometry` で断面のスイープや面取りを行い、`Sculpture` で幹を結合します。`TriangleIndex` は配置時の遮蔽判定にも使えます。[下草](../examples/valley/groundcover.cpp) |
| 岩と雪 | `HeightField::rain` が水滴ごとの侵食、運搬、堆積を計算します。[山の生成](../examples/valley/alpine.cpp) |
| アニメーション | `GltfAsset::instantiate` でリグを複製し、`Animation::apply` で時刻と重みを設定します。[GLB 入出力](../include/runeal/gltf.hpp) |
| 操作と当たり判定 | `Loop::input` で入力を読み、`fixed` で物理を既定 60 Hz で進めます。`frame` で描画用の位置を補間します。[歩行と衝突](../examples/valley/journey.cpp) |
| 音と文字 | `Mixer` と `AudioDevice` で音を再生します。`Canvas` に `Font` と図形を描き、`Loop::overlay` に渡します。[音楽](../examples/valley/soundscape.cpp) |

glTF 2.0 は三角形メッシュ、金属度と粗さ、法線、発光、遮蔽、スキン、TRS アニメーション、点光源などに対応します。UV は TEXCOORD_0 にまとめ、テクスチャ変換は焼き込んでください。モーフアニメーションには対応していません。GLB に書き出せるのは対応するモデル、リグ、アニメーション、材質、点光源です。水、空、独自シェーダーやゲームロジックは C++ 側に残ります。

## プレイと撮影

[プレイ用の描画](../src/vulkan/renderer.cpp)は Vulkan 1.3 の動的レンダリングを使います。通常視点、湖面の反射視点、二つの影領域を個別に判定し、同一モデルと材質をまとめて発行します。時間方向の AA は前の画像の深度を照合して残像を抑えます。カメラカットでは `Renderer::resetHistory()` を呼びます。光を透過する材質はこの経路では透明度とフレネル反射で近似します。

[撮影用の描画](../src/vulkan/tracer.cpp)は同じ `Scene` を固定し、メッシュ単位の BLAS と配置単位の TLAS を作ります。空や雲は放射輝度と直達光の透過率を持つ全天マップに、波は複数スケールのスペクトルから高さと勾配に変換します。水面に追従させる物体は `Model::waterlineRadius` に正の半径を設定します。睡蓮の葉と水滴にもこの仕組みを使っています。

[光路積分](../shaders/transport.glsl)はカメラから最初に当たる水面で反射と透過を両方評価します。木の葉や花には薄い面を通る拡散光、閉じたガラスには屈折率と通過距離による吸収を使います。透明な物体の影は直線上の厚みで近似します。媒質スタックは 4 層です。RTX 固有の SDK には依存せず、Vulkan の `VK_KHR_ray_query` と加速構造を使います。

写真用の花霞は Ultra の植生と地形を使います。木々を共有配置することで、各配置を数えると約 21 億三角形になる風景を扱います。実際の個数は撮影位置と時刻で変わり、実行中に表示されます。

プレイ用の Ultra は同じ配置から、画面上の大きさに応じた形状を作ります。`Scene::setRasterLods` の半径の単位はピクセルで、小さい順に指定します。例えば `scene.setRasterLods(oak, {{2.f, {}}, {100.f, farOak, leafMaterial}, {320.f, midOak}});` では 2 px 以下を省き、100 px 以下で遠景用の形状と材質、320 px 以下で中景用の形状と元の材質、それ以上で元の形状を使います。通常視点、鏡像、影で選択は独立しています。撮影には元のメッシュを使います。

`RendererConfig::profiling` を有効にすると、完了済みフレームから `Renderer::nextTiming()` で CPU と GPU の区間時間を回収できます。フレームごとの GPU 完了待ちは不要です。計測の末尾で `Renderer::wait()` を呼ぶと、処理中だったフレームの結果も取り出せます。時刻を取得できないキューでは `FrameTimings::hasGpuTimes` が false になります。[Ultra の実装と計測](performance.md)に具体例があります。

### コマンドラインから撮影する

ビルドした実行ファイルのあるディレクトリで実行します。配布 ZIP では `runeal_photo` を `Studio/RunealPhoto.exe` と読み替えてください。

```sh
./runeal_photo --light sunset --size 1920x1080 --samples 32 --cache a.rfilm --output a.png
./runeal_photo --light sunset --size 1920x1080 --samples 96 --merge a.rfilm --cache b.rfilm --output b.png
./runeal_photo --develop b.rfilm --light sunset --exposure 1.08 --definition 0.42 --hdr lake.exr --output print.png
```

- `--cache` はノイズ除去前の放射輝度、反射色、法線、距離とサンプル範囲を保存します。キャッシュの結合時には同じシーン・構図・画角・時刻で、隣接するサンプル範囲が必要です。例では合計 128 サンプルです。
- `--crop 1200 450 640 512` で全体の画角を保って部分撮影できます。座標は左上からのピクセル数です。`--focus-at X Y Z`、`--f-stop 8`、`--blades 9` で合焦位置と絞りを決めます。
- `--sky-only --save-sky dome.exr` で雲の透過率を含む空を保存し、`--sky dome.exr` で再利用できます。太陽の位置、天候、時刻を変えたら再生成してください。
- `--hdr output.exr` は線形 RGB、Z、法線、反射色を格納します。`--denoise none` で未処理の光量を出力します。現像だけなら Vulkan 1.3 で実行でき、レイ・クエリは不要です。
- [夕景](../tools/windows/Sunset-4K.cmd)と[睡蓮](../tools/windows/Lily-4K.cmd)の撮影設定はそれぞれのファイルにまとめています。`--help` で全項目を確認できます。

## ビルドオプションと検証

| CMake 設定 | 効果 |
|---|---|
| `-DRUNEAL_WINDOW=OFF -DRUNEAL_AUDIO=OFF` | GLFW と音声出力を使わずにビルド。ファイル出力とオフラインミキシングは利用可能 |
| `-DRUNEAL_GPU_TESTS=ON` | Vulkan 検証レイヤーを使うテストを登録。ウィンドウのテストは Linux でディスプレイが必要 |
| `-DRUNEAL_EMBREE=ON` | Embree 4 の交差判定を使う `--backend embree` を追加。空、波、現像には Vulkan が必要 |
| `-DRUNEAL_OIDN=ON` | Open Image Denoise 2 を使う `--denoise oidn` と `fast` を追加 |
| `-DRUNEAL_FETCH_DEPS=OFF` | インストール済みの GLM と GLFW を使用 |

オプションのライブラリーは CMake がパッケージ設定を見つけられる場所にインストールするか、`embree_DIR` と `OpenImageDenoise_DIR` を指定します。実行時には対応する共有ライブラリーが必要です。Windows の配布 ZIP はこれらを使わない構成です。

Linux のウィンドウ付きテストは `xvfb-run -a ctest --test-dir build --output-on-failure` で実行できます。レイ・クエリを利用できない機器では該当テストがスキップされます。

Windows 用の実行ファイルをビルドした後、CMake だけで ZIP にまとめることもできます。次は Visual Studio の Release ビルドを想定した PowerShell の例です。

```powershell
cmake "-DPLAYER=$PWD/build/examples/Release/runeal_valley.exe" "-DPHOTO=$PWD/build/examples/Release/runeal_photo.exe" "-DOUTPUT=$PWD/out" -P cmake/PackageWindows.cmake
```

空の出力先を使用してください。追加の動的ライブラリーを使用した独自ビルドでは、その再配布条件と DLL も確認してください。
