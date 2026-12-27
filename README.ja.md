# AudioCaptureRelay TUI

> ⚠️ **このコードは AI(Anthropic の Claude)が書いています。** 書き起こしだけでなく、
> 設計判断もです。実機で音は確認していますが、人間による 1 行ずつのレビューは
> していません。→ [このコードは AI が書いています](#このコードは-ai-が書いています)

[English README](README.md)

任意の PulseAudio / PipeWire-Pulse capture source を読み取り、このアプリ自身の再生ストリームとして出力する最小限の中継ツールです。

この版では `top` / `htop` のような1画面TUIを追加し、Unicode点字文字で波形を表示します。

用途の一例: Discord などの画面共有は「アプリの再生音」を拾うので、`.monitor` source を
このツールで中継して**自分の再生ストリームとして出し直す**と、共有相手に音を届けられます。

## 依存関係

下のコマンドのうち `dbus` は任意です。ビルド時に `dbus-1` があり、実行時に `rtkit` が動いていれば、
音のスレッドをリアルタイム優先度にします。無くても普通の優先度で動きます
(上がった本数は詳細表示 `d` の `rt threads` に出ます)。

Arch / CachyOS:

```bash
sudo pacman -S --needed base-devel cmake ninja pkgconf libpulse ncurses dbus pavucontrol
```

Ubuntu / Debian:

```bash
sudo apt install build-essential cmake ninja-build pkg-config libpulse-dev libncursesw5-dev libdbus-1-dev
```

Fedora:

```bash
sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config pulseaudio-libs-devel ncurses-devel dbus-devel
```

## ビルド

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

インストール(任意):

```bash
sudo cmake --install build
```

Arch 系はパッケージとして入れられます:

```bash
cd packaging && makepkg -si
```

## 使い方

source一覧:

```bash
./build/audio_capture_relay --list
```

デフォルトsourceを使う:

```bash
./build/audio_capture_relay
```

番号で選択:

```bash
./build/audio_capture_relay --source 0
```

部分一致で選択:

```bash
./build/audio_capture_relay --source monitor
```

対話選択:

```bash
./build/audio_capture_relay --select
```

出力先sinkを選ぶ(省略時は既定のsink):

```bash
./build/audio_capture_relay --sink 1
./build/audio_capture_relay --sink hdmi
```

`--list` はcapture sourceと出力sinkの両方を表示します。

### Bluetooth の音を取り込む

特別な設定は要りません。Bluetooth オーディオ機器を繋ぐと、サウンドサーバ側が
普通の source として見せてくれます(スマホなどから**受け取る**音は
`bluez_input.XX_XX_XX_XX_XX_XX.a2dp-source`、ヘッドセットへ**送っている**音は
`bluez_output.XX_….monitor`)。`--list` に出てくるので、そのまま `--source` で選べます。

中継せず、ビジュアライザとしてだけ使う:

```bash
./build/audio_capture_relay --no-relay
```

source を読んで表示はしますが、**再生ストリームを一切作りません**。`pavucontrol` にも
出ませんし、画面共有にも乗りません。ドリフト補正も動きません。レベルと波形だけ
眺めたいときはこちら。

`--volume 0` とは別物です。あちらは再生ストリームを開いたままレイテンシ制御も
回り続けます。`--no-relay` では音量 / mute のキーと `Latency` 行がまとめて
消えます(どれも意味を持たないため)。

TUIなし:

```bash
./build/audio_capture_relay --no-tui
```

既定のレイアウトをオシロで開始(`waveform` / `scope` / `lissajous` / `pan` / `spectrum` / `none`):

```bash
./build/audio_capture_relay --view scope
```

`--no-waveform` は `--view none` と同じです。

詳細の枠(デバイス名・チャンク長・ドリフト補正のカウンタ)を開いた状態で開始:

```bash
./build/audio_capture_relay --details
```

バージョン表示:

```bash
./build/audio_capture_relay --version
```

波形の描き方を選ぶ:

```bash
./build/audio_capture_relay --waveform-style line
```

| Style | 見た目 | 特徴 |
|---|---|---|
| `envelope`(既定) | 各列の最小〜最大を塗る | 幅が狭くてもピークを取りこぼさない |
| `line` | 各列から1点拾って繋ぐ | オシロスコープ風の細い線 |

実行中に `s` でいつでも切り替えられます。描き方はオシロにも効きます。

### 枠とレイアウト

ヘッダの下は**枠**に分かれています。メーター・ビジュアライザ・詳細がそれぞれ 1 つの枠です。
既定は「上にメーター、下にビジュアライザ 1 つ」。選んでいる枠は見出しが反転し、
矢印キーか Tab で選び直せます。`v` / `s` / `{ }` / `[ ]` は選んでいる枠にだけ効くので、
同じビジュアライザを 2 つの枠に別の設定で出すこともできます。

`w` でレイアウトモードに入ると組み替えられます。最下行には、そのとき効くキーだけが出ます。

| キー(レイアウトモード) | 動作 |
|---|---|
| 矢印 | 枠を選ぶ |
| `a` → 矢印 | 選んでいる枠のその側に新しい枠を作る |
| `x` | 選んでいる枠を閉じる |
| `m` → 矢印 | 隣の枠と入れ替える(何度でも。Enter で終わり) |
| `r` → 矢印 → Enter → 矢印 | 動かす辺を選んでから、1 セルずつ動かす(Enter で終わり) |
| `c` | 枠の中身を替える(メーター / 詳細 / 波形 / オシロ / リサージュ / 定位 / スペクトラム) |
| `R` | 既定のレイアウトに戻す |
| Enter / Esc / `w` | レイアウトモードを抜ける |

マウスも使えます(レイアウトモードでなくても)。クリックで枠を選び、境界をドラッグすると動きます。
左右の境界は `│` の線、上下の境界は下側の枠の見出しの行です。マウスを使っている間も、
たいていの端末では Shift+ドラッグで文字を選択できます。`--no-mouse` を付けると
マウスには一切反応しません(端末にそのまま任せます)。

レイアウトは終了時に `$XDG_CONFIG_HOME/audio_capture_relay/layout`(無ければ
`~/.config/audio_capture_relay/layout`)へ保存し、次回の起動で復元します。
`--view`(または `--no-waveform`)を付けると既定のレイアウトから始め、保存もしません
(一度だけ別の画面で見たいときに、作り込んだレイアウトを上書きしないため)。
保存ファイルが読めないときはエラー行に出して既定で起動します。

### ビジュアライザ

ビジュアライザの枠では、`v` で **波形 → オシロ → リサージュ → 定位 → スペクトラム** の順に切り替わります。

| View | 表示 |
|---|---|
| `waveform` | 直近 4 秒のモノラル波形 |
| `scope` | 直近数ミリ秒のモノラル信号。立ち上がりのゼロクロスで揃えるので、周期的な音は止まって見える。`[` / `]` で時間幅を変える(5 / 10 / 20 / 50 / 100ms)。揃えられないとき(無音・雑音)は見出しに `[no trigger]` と出る |
| `lissajous` | 直近 50ms を点で打つ。x が左、y が右チャンネル。`s` で mid/side の軸(x = R−L、y = L+R。ゴニオメーターの向き)に切り替わる。モノラルは縦線、左に寄った音は左上へ傾き、広がったステレオは丸い雲、逆相の成分は横に寝る |
| `pan` | 直近 50ms を点で打つ。横がサンプルごとの定位(左端 = 左だけ、中央 = モノラル、右端 = 右だけ。等パワーのパンポットの位置)、縦がオシロと同じモノラルの値。左に寄せた音は、音量に関係なく左側の縦線になる。同時に鳴っている複数の音は 1 サンプルの中で混ざるので、別々の線ではなく 1 つの雲に見える。`s` で横軸を L / R の外側の逆相の領域まで広げる(両端の `inv` が L = −R。左端と右端は同じ状態)。このとき縦は符号付きの振幅になり、逆相の成分も中央に潰れずに外側に出る。最下行は直近 100ms の位相相関(+1 がモノラル、0 が広いステレオか片側だけ、−1 が逆相。負のときは赤)。`{ }` の拡大は縦だけに効く |
| `spectrum` | 4096 点の FFT(約 85ms、モノラル)。横は 20Hz〜20kHz の対数、縦は -90〜0dBFS(フルスケールの正弦波が上端に届く)。上がるときは即座、下がるときは 30dB/秒でゆっくり落とすので読み取れる。`s` で塗りつぶしと外形線を切り替える |

小さい音は `{` / `}` で表示だけ拡大できます(音には影響しません)。`auto` は直近のピークが
画面の高さの 8 割ほどになるよう合わせます(上限 x64)。音が大きくなればすぐ縮め、
小さくなったときはゆっくり戻すので、絵の大きさがばたつきません。

## 実行中キー

| Key | Action |
|---|---|
| `q` | 終了 |
| `+` / `-` | ソフトウェア音量変更 |
| `m` | mute / unmute |
| 矢印 / Tab | 枠を選ぶ |
| `w` | レイアウトモード(枠の追加・閉じる・移動・境界の調整。上の表) |
| `v` | 選んでいる枠のビジュアライザを切り替え(波形 / オシロ / リサージュ / 定位 / スペクトラム) |
| `s` | 選んでいる枠の描き方(envelope / line、スペクトラムは bars / line)。リサージュでは軸の取り方(L/R か mid/side)、定位スコープでは逆相の領域を出すかどうか |
| `[` / `]` | オシロの時間幅を短く / 長く(オシロの枠のときだけ) |
| `{` / `}` | 選んでいる枠の表示の拡大: x1, x2, x4, x8, x16, `auto`(表示だけ。音は変わらない) |
| `p` or Space | ビジュアライザ全部の一時停止 / 再開(音とメーターは止まらない) |
| `d` | 詳細の枠(デバイス名・チャンク長・ドリフト補正のカウンタ)を最下段に出す / 消す |

メーターは dBFS(-60〜0)です。濃い塗りが RMS、薄い塗りがピークまで、数字はピーク値。
-6dB から黄、-1dB から赤になります。

## レイテンシが気になる人へ

`--latency-ms`(既定 120)は **capture から実際に音が出るまでの合計**に対する目標です。
AudioCaptureRelay 自身のバッファと、PulseAudio / PipeWire 側のキューの両方を見て、
再生の消費量を少しずつ調整して合わせます。TUI の `Latency` 行に内訳
(`ring` = 自前のバッファ、`out` = サーバ側)が出ます。

### まず試すもの

```bash
./build/audio_capture_relay --low-latency
```

`--chunk-ms 5 --latency-ms 60` と同じです(明示した `--chunk-ms` / `--latency-ms` が優先)。

### 効くのは `--latency-ms` より `--chunk-ms`

チャンク長を詰めると、こちらが持つ予備もサーバ側に持たせる分も**両方**縮みます。
実測(PipeWire-Pulse、いずれも 14〜90 秒運転。graph quantum は要求に応じて
自動で 256 まで下がっている状態):

| 設定 | 実測レイテンシ | 内訳 ring / out |
|---|---|---|
| 既定(`--chunk-ms 20 --latency-ms 120`) | 121ms | 50 / 58 |
| `--chunk-ms 10 --latency-ms 50` | 71ms | 20 / 41 |
| `--low-latency`(chunk 5 / target 60) | 60ms(90秒で underrun 0) | 34 / 24 |
| `--chunk-ms 5 --latency-ms 20`(下限要求) | 41ms(`floor` 37) | — |

これに capture 側の 5〜8ms が加わります(表示には含まれません)。

### それ以上下げたい場合 — quantum は既に下がっています

「PipeWire の quantum(既定 1024 = 21.3ms)を下げれば `out` が縮む」と思いがちですが、
**このツールでは効きません。** PipeWire はクライアントが要求したレイテンシに合わせて
quantum を動的に下げるので、`--low-latency` で走っている間はすでに 256(5.3ms)です。

```bash
pw-top -b -n 3
```

`AudioCaptureRelay` と出力先 sink の `QUANT` 列が 256 になっているはずです
(`clock.force-quantum` は 0 のまま)。実測でも `clock.force-quantum 256` を
強制した前後で合計レイテンシは 60ms、`out` も 32〜35ms で変わりませんでした。

残る `out` の 30ms 前後は **sink の ALSA 側のバッファ**です。デバイスごとの値は:

```bash
pw-dump | grep -A2 api.alsa.period-size
```

実測環境の USB CODEC は `period-size 512` + `headroom 512` = 1024 フレーム ≒ 21.3ms で、
これは graph quantum とは別枠なので force-quantum では動きません。

ここを削るには WirePlumber でデバイス個別に `api.alsa.headroom` を下げます。
`~/.config/wireplumber/wireplumber.conf.d/51-alsa-headroom.conf` に:

```
monitor.alsa.rules = [
  {
    matches = [ { node.name = "<下げたい sink の node.name>" } ]
    actions = { update-props = { api.alsa.headroom = 128 } }
  }
]
```

`systemctl --user restart wireplumber` で反映(**全アプリの音が一度途切れます**)。
戻すときはこのファイルを消して同じコマンド。

実測(USB CODEC、90 秒運転):

| | 変更前 | 変更後 |
|---|---|---|
| sink の ALSA 側 | period 512 + headroom 512 = 21.3ms | period 128 + headroom 256 = 8ms |
| `--low-latency` | 60ms(out 32〜35) | 60ms(out 25〜28) |
| `--latency-ms 20 --chunk-ms 5` | 44〜47ms(`floor` 42) | **41ms**(`floor` 37) |

どちらも `underruns 0`。**`headroom = 128` と書いても実際に効いたのは 256** でした
(PipeWire が period に合わせて調整する)。それ以上は書いても下がりません。

**永続設定**であり、削りすぎると xrun(プチノイズ)を招きます。デバイスによっては
128 でも足りずに音が割れるので、少しずつ試してください。

### 下げると何が起きるか

バッファが薄くなるぶん、CPU が詰まったときに枯れやすくなります。枯れた分は数 ms で
無音へフェードして埋める(`underruns` が増える)ので 1 回なら聞こえませんが、
連続するようなら `--latency-ms` を上げてください。

これらのカウンタは詳細の枠(`d`、または `--details` で起動)に出ます。
`pads` は「枯れてはいないが、ドリフト補正の都合で 1 チャンクに足りない分を
埋めた」回数です。増えていても異常ではありません(1 フレーム程度の埋めが大半)。目標が実現不能なほど低い場合は
実現できる一番浅い水位に切り替わり、`floor` として表示されます。

## 注意

`.monitor` source は「出力デバイスへ流れている音」をcaptureします。

同じ出力デバイスへ再出力すると、AudioCaptureRelay自身の音を再度拾ってループする場合があります。その場合は `--sink` で別のsinkを指定するか、`pavucontrol` で AudioCaptureRelay の出力先を変更してください。

null sinkを作る例:

```bash
pactl load-module module-null-sink \
  sink_name=discord_share \
  sink_properties=device.description=DiscordShare
```

## 開発

テストの対象は `src/domain/`(純粋な側)だけです。標準ライブラリしか使わないので、
PulseAudio も ncurses も無い環境でビルドできます:

```bash
cmake -S . -B build-tests -G Ninja -DACR_BUILD_APP=OFF -DACR_BUILD_TESTS=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Catch2 v3 はシステムにあればそれを使い、無ければ取ってきます。

依存の向きは `main` → `app` / `adapters` → `domain` の一方向です。`domain/` に
`<pulse/*>` / `<ncurses.h>` / `<iostream>` を持ち込まないこと。規約は
[CLAUDE.md](CLAUDE.md) に全部書いてあります。

## このコードは AI が書いています

このリポジトリの C++ は、Anthropic の Claude が対話を重ねながら書いたものです。
層の分け方、ドリフト補正の考え方、書き込みのペーシング — **設計判断も含めて**
Claude によるものです。

リポジトリの持ち主である私がやったのは、次の 2 つです。

- **規約を書いたこと。** `CLAUDE.md` は私が書いたコーディング規約が元になっています。
  ただし、それを解釈して個々の場面で何を意味するかを決めたのは Claude です。
- **音を聴いて確かめたこと。** README の実測値はすべて手元の機材で取ったものです。
  プチノイズが乗っていないか、途切れないか、画面共有に正しく乗るか — その判断は
  私がしています。

やって**いない**のは、コードを 1 行ずつ読むレビューです。`tests/` は `src/domain/` を
覆っていて通りますし、PipeWire-Pulse(Arch / CachyOS)で長時間動かしてもいますが、
それは動作確認であって、読んだことにはなりません。

ですので、**大事な環境で動かす前に、ご自分でコードを読んでください。**
リアルタイムのオーディオスレッドを持ち、サウンドサーバに直接話しかけるものです。
「私の環境では動いている」もので、「人間が監査した」ものではありません。

## ライセンス

MIT。[LICENSE](LICENSE) を参照してください。
