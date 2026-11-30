# audio_capture_relay_tui プロジェクト規約

PulseAudio / PipeWire-Pulse の capture source を読み取り、自分自身の再生ストリームとして
出し直す中継ツール + ncurses の 1 画面 TUI。C++20 / CMake / 単一バイナリ。

**主な用途は Discord などの画面共有に音を乗せること。** 画面共有は「アプリの再生音」を
拾うので、`.monitor` source を中継して自分の再生ストリームとして出し直す、という形を取る。
コンソールで波形を眺めたい、という動機もある。

## 必読(常設コンテキスト)

実装前に必ず読み、以降すべての作業でこれに従うこと。

このリポジトリは小さいので、規約の本文はこのファイルに直接置きます。
元になっているのは手元の別プロジェクトで使っている共通のコーディング規約で、
迷ったとき・ここに書いていない論点はそちらを正本として参照してください。

### 絶対に守る 5 項目

1. **曖昧なまま進めない。** 判断が要る場面では、選択肢とトレードオフを示して質問する。
   「たぶんこうだろう」で進めない。実装途中で判断が必要になったら、その時点で止めて訊く。
2. **純粋な計算と副作用を分ける。** 副作用は入口と出口だけ。中間は純粋。
   → このリポジトリでは `src/domain/`(純粋)と `src/adapters/`(副作用)の分割がそれ。
3. **「動き」はデータの流れとして書く。** 手続きの羅列にしない。
   中間段は `void` を返さず、値(`ChunkAnalysis`, `PopResult`, `Decision`)を返す。
4. **モジュールは処理ではなくデータに依存する。** データを得るために他モジュールの処理を呼ばない。
   例: TUI は `SharedState` という**データ**に依存する。capture / playback の**処理**は知らない。
5. **1 ファイル 1 責務。依存は一方向。** 組み立ては `src/main.cpp`(Composition Root)だけ。

補足:

- 状態は不変が基本。可変にするなら「可変であること」が型と名前から分かるようにする
  (`SharedState`, `std::atomic`, 内部にロックを持つ `PcmRing` / `WaveHistory`)。
- ホットパス(1 チャンク = 既定 20ms ごとに回る経路)は例外的に in-place 書き換えを許す。
  その場合は**理由をコメントに書く**こと。
- 説明・メモ・変更理由は日本語。オーディオ処理の理屈を説明する既存の英語コメントは、
  そのまま残す(内容が正で、書き換える必然性が無いため)。

---

## プロジェクト構成

```
src/
  main.cpp                  Composition Root。配線だけ。処理は書かない
  domain/                   純粋。標準ライブラリ以外に依存しない(PulseAudio / ncurses を include しない)
    audio_format.h          S16LE / 48kHz / stereo の定数、フレーム <-> ms 変換
    relay_config.h          動作パラメータ(latency_ms / chunk_ms)と、そこから決まる値
    shared_state.h          スレッド間で共有する可変状態。所有するのは main
    pcm_ring.{h,cpp}        capture -> playback のリングバッファ(ロックは内部)
    wave_history.{h,cpp}    波形表示用の履歴。min/max のエンベロープで持つ(ロックは内部)
    sample_history.{h,cpp}  ビジュアライザ用の直近の生ステレオ信号(約 170ms、ロックは内部)
    oscilloscope.{h,cpp}    オシロのトリガ位置探しと、区間を列ごとのバケットに畳む処理
    lissajous.{h,cpp}       リサージュ(L/R または mid/side を x/y に点で打つ)
    spectrum.{h,cpp}        自前の radix-2 FFT と、対数周波数・dB のスペクトラム描画
    braille_canvas.{h,cpp}  点字のキャンバス(点を打つ・UTF-8 へ書き出す)。主表示の共通部品
    view_kind.{h,cpp}       主表示の種類(波形 / オシロ / リサージュ / スペクトラム / 非表示)と巡回順
    display_gain.{h,cpp}    主表示の縦の拡大(×1〜×16 と auto)。音には効かない
    drift_control.{h,cpp}   合計レイテンシから消費フレーム数を決める。ドリフト補正の中心
    capture_wait.h          リングが足りないとき、埋める前に capture をどれだけ待つか
    level_meter.{h,cpp}     1 チャンクの RMS / ピーク / クリップ率 / モノラルミックス
    meter_display.{h,cpp}   メーターの見せ方(dBFS 換算・バー・数値)。測るのは level_meter
    screen_layout.{h,cpp}   TUI のどの行に何を置くか(主表示の領域を決める)
    output_mix.{h,cpp}      1 チャンク分の出力の組み立て(枯れたときの埋め方・音量)
    splice.{h,cpp}          つなぎ替え箇所のクロスフェード
    waveform.{h,cpp}        点字波形の生成(波形とオシロで共通)
    device_info.h           source / sink 1 件のデータ。PulseAudio 型を漏らさない
    device_match.{h,cpp}    --source / --sink の引数から選ぶ判定(出力はしない)
    error_log.{h,cpp}       直近のエラーと件数、失敗が続いた時間の判定
    text_util.{h,cpp}       セル幅での切り詰め(UTF-8 を壊さない)、小文字化、数値の解釈
  adapters/                 副作用。外部ライブラリはここでだけ触る
    pulse_device_lister.*   source / sink 一覧の取得(libpulse の mainloop / context)
    pulse_capture.*         capture スレッドの本体(pa_simple_read)
    pulse_playback.*        playback スレッドの本体(pa_simple_write)
    tui_ncurses.*           全画面 TUI とキー入力(ncurses)
    plain_status.*          --no-tui の 1 行ステータス(標準出力)
  app/                      CLI と組み立ての補助
    options.{h,cpp}         引数解析と usage
    device_cli.{h,cpp}      source / sink 一覧の表示・対話選択・エラーメッセージ
    signal_handling.{h,cpp} SIGINT / SIGTERM -> SharedState::request_stop
tests/                      domain/ のテスト(Catch2 v3)。本体とは独立にビルドする
```

依存の向きは **`main` → `app` / `adapters` → `domain`** の一方向。逆向きの include を作らない。
`domain/` に `<pulse/*>` や `<ncurses.h>`、`<iostream>` を持ち込まないこと
(この性質が壊れていなければ、`domain/` だけを切り離してテストに載せられる)。

### 触らないディレクトリ

- `build/` … 生成物

---

## ビルド・実行

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

テスト(`domain/` だけ。PulseAudio も ncurses も要らない):

```bash
cmake -S . -B build-tests -G Ninja -DACR_BUILD_APP=OFF -DACR_BUILD_TESTS=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Catch2 v3 はシステムにあればそれを使い、無ければ FetchContent で取ってくる
(初回の configure だけネットワークが要る)。`domain/` が標準ライブラリしか使わないから
この分離が成立している。**テストに載せられるのは `domain/` の分だけ。**
本体側を試したくなったら、まず純粋な部分を `domain/` へ出すこと。

```bash
./build/audio_capture_relay --list          # source 一覧
./build/audio_capture_relay --select        # 対話選択
./build/audio_capture_relay --source 0      # 番号 / 完全一致 / 部分一致
./build/audio_capture_relay --no-relay      # 中継せず表示だけ(再生ストリームを作らない)
./build/audio_capture_relay --no-tui        # TUI なし(1 行ステータス)
./build/audio_capture_relay --version
```

`--help` / `--version` の終了コードは 0、引数エラーは 2。`parse_args` は
`ParsedArgs`(`options` + `exit_code`)を返す。ここを `optional` に戻さないこと
(戻すと `--help` がエラー扱いになる)。

- 警告は `-Wall -Wextra -Wpedantic`。**警告ゼロを維持する。**
- ソースを増やしたら `CMakeLists.txt` の `DOMAIN_SOURCES` / `ADAPTER_SOURCES` / `APP_SOURCES`
  のどれかに追加する(glob は使わない)。テストを増やしたら `acr_tests` にも足す。
- TUI の動作確認は端末が要る。CI 的な環境では
  `TERM=xterm-256color script -qc "./build/audio_capture_relay --volume 0 --source 0" /dev/null`
  のように pty 越しに起動する。`--volume 0` にすれば音は出ない。

---

## このプロジェクト固有の注意

### スレッド構成

3 本。所有と停止は `main` が持つ。

| スレッド | 実体 | 役割 |
| --- | --- | --- |
| capture | `run_capture` | source から読む → 解析 → リングバッファへ積む |
| playback | `run_playback` | リングバッファから取る → 音量適用 → 再生ストリームへ書く |
| 表示(メイン) | `run_tui` / `run_plain_status` | 表示とキー入力 |

**`--no-relay` では playback スレッドを立てない。** 再生ストリームを作らないので、
`pavucontrol` にも出ないしドリフト補正も動かない。capture もリングに積まない。
表示層はこれを `SharedState::relay_enabled`(**データ**。起動時に一度だけ書く)で知る。
中継しているかどうかで意味を失う表示(音量 / `Latency` 行 / underruns 等)は出さないこと。

停止は `SharedState::running`(atomic)だけで伝える。各スレッドは自分でループを抜ける。
シグナルハンドラから触ってよいのはこの atomic だけ。

### ドリフト補正(壊しやすい所)

capture と playback は**別々のクロックを持つ独立したストリーム**なので、放っておくと
バッファが枯れる(プチプチ / 無音)か溜まり続ける(レイテンシ増大)。
そのため 1 チャンクごとに消費フレーム数を微調整している。理屈は
`src/domain/drift_control.h` の冒頭コメントに全部書いてある。**触る前に必ず読むこと。**

要点だけ:

- **制御対象は「リング + サーバ側キュー」の合計**(`--latency-ms` はこの合計に対する目標)。
  サーバ側の滞留は `pa_simple_get_latency()` で毎チャンク取る。リングだけを見ると、
  起動直後にサーバへ移った分を「減った」と誤認して十数秒かけて追いかけることになる。
- 瞬間のバッファ水位はノコギリ波状に振れる。**平滑値**で判断すること。
  生の水位に毎チャンク反応させると、周期的な「チッ」というノイズになる。
- 補正は端数を「未払い」として溜め、**1 フレーム単位でだけ**払い出す。
- 補正量に固定の上限(毎チャンク 1 フレーム等)を付けないこと。実ドリフトがそれを超えると
  永久に追い付けなくなる。
- 排出(多めに消費)できるのは**リングからだけ**。サーバ側が目標より深い環境
  (例: `--latency-ms 20` でサーバが 70ms 抱えている)では、いくら引いても届かない。
  そこで実際に狙う水位を **`max(要求値, サーバ側の滞留 + リングの予備)`** とする。
  ここを「届かないから何もしない」にすると**開ループ**になり、リングの水位が
  成り行き任せになっていずれ枯れる。押し上げたときは TUI に `floor` と出る。
- 波形をつなぎ替える所(リングバッファのトリム、余分に消費した分の捨て際)は必ず
  `crossfade_tail` を通す。ハードスプライスはそのままクリック音になる。

### 書き込みのペーシング(触ると再発する)

サーバ側は**走り出しのしばらく書き込みを一切ブロックしない**。実測(PipeWire-Pulse)で
700ms 以上、`pa_buffer_attr` の `maxlength` とは無関係に飲み込み、その間 `get_latency()` は
0 を返す。ここへ実音声を流すと、貯めたリングが一瞬で空になる
(実測: 目標 1000ms でリングの 980ms が 250ms 以内に 111ms まで持って行かれた)。

対策は **`pa_simple_write` のブロックに頼らず、自分で実時間ペースを守ること**。
書き込みが実時間より `PACE_SLACK_CHUNKS`(4 チャンク)以上先行しないよう待つ。
これはそのまま「サーバ側に持たせる量の上限」になる。

- **リングが貯まるのを待つ間も、無音を流し続けること。** 待っている間に書き込みを
  止めるとサーバ側が枯れる(目標が大きいほど待ちが長い。実測で `out` が 0 に
  張り付いた = サーバ側が空 = 実際の音は途切れている)。
- **実測でサーバ側が浅いときは、ペースの基準をそこで取り直すこと。** 壁時計と
  オーディオクロックは少しずつずれるので、絶対スケジュールを持ち続けると
  何十分か後に「先行していないのに待つ」ようになり、やはりサーバ側を枯らす。
  走り出しは `get_latency()` が 0 を返すので、そのときだけ壁時計で抑える。

プライミングは「リングが `目標 - pace_slack` に達するまで無音を流す → 多ければ
クロスフェード付きで削る」。捨てる音は中継開始前の分なので問題ない。

**この辺りを変えたら、`--no-tui` で数分回して `drift` / `underruns` / `overflow_trims` を見る。**
`drift` が 0 付近に収束し、`underruns` が起動直後以外で増えなければ OK。
起動を数回繰り返して underruns が 0〜2 に収まることも見ること(実測でばらつく)。

**`--latency-ms` を振ることも忘れないこと。** 120ms だけ見ていると気付けない壊れ方をする
(大きい目標では起動時の持って行かれ方が効き、小さい目標では下限に当たる)。
最低でも 20 / 120 / 1000ms の 3 点。`lat=` が目標(押し上げ後は `floor=`)付近に
収束すれば OK。

### 枯れたときの埋め方

リングが枯れたら最後のサンプルで埋めるが、**保持しっぱなしにしない**。
DC が乗ったままだと復帰の瞬間に「ブツッ」と鳴るので、5ms(`PAD_FADE_FRAMES`)で
0 へ落とし、実音声が戻ったら立ち上げる。
組み立ては `domain/output_mix.h` の `assemble_output`(純粋、テスト済み)。

**立ち上げランプの長さは「実際に減衰した分」に比例させること。固定長にしない。**
埋め込みが走るのは枯れたときだけではない。**ドリフト補正が 1 チャンク未満しか
消費しないと、足りない分はここで埋まる**(リングは枯れていない)。そこへ固定長
1ms のランプを掛けると、何ともない実音声に穴が空く。実測でこれが
`--low-latency` で毎秒 2 回、既定でも毎秒 0.2〜1.3 回起きていて、**プチノイズの
正体だった**(2026-08-24 に修正)。

この経路は `underruns` には出ない(pop 自体は成功しているため)。見えるように
`pads` カウンタを出しているので(TUI では `d` の詳細表示)、**「underruns 0 だからツール側は健全」と
読まないこと**。`assemble_output` は `FillResult`(埋めたフレーム数 /
ランプに使ったフレーム数)を返すので、判断はそれを見る。

**リングが足りなくても、サーバ側に音が残っているうちは埋めずに capture を待つこと**
(`domain/capture_wait.h`、2026-12-01)。負荷でプロセスが一瞬止まると、明けた直後に
playback がサーバ側キューの補充で先に走り、capture の backlog(数 ms で届く)より先に
リングを読み切る。そこで埋めると埋め草がレイテンシとして残り、ドリフト補正が数秒間
drop を連打する。**「負荷中だけガビガビ / 音程が揺れる」の原因と見ている**(SIGSTOP での再現に基づく。
実際のビルド負荷での聴感確認はまだ)。
実測(SIGSTOP で 90ms 止めるのを 0.5 秒ごと、既定設定): underruns 13 回 → 0、
drop 約 4300f → 370f。待った回数は `waits` に出る(平常時は 0)。

### ホットパスの確保

1 チャンク(既定 20ms)ごとに回る経路では、毎回ヒープを取らない。
`PcmRing::pop` と `analyze_chunk` は呼び出し側のバッファへ書く形にしてある。
戻り値で `std::vector` を返す形に戻さないこと。

### 音声フォーマット

S16LE / 48000Hz / 2ch 固定(`domain/audio_format.h`)。可変にする予定は今のところ無い。
サンプル値は `int16_t` のインターリーブ。フレーム数とサンプル数(= フレーム数 × 2)を
取り違えやすいので、変数名に `_frames` / `_samples` を付けて区別すること。

### PulseAudio / ncurses の扱い

- **再生は `pa_simple` のまま。`pa_stream`(非同期 API)へ移さないこと。**
  以前 `pa_stream` にしたとき、Discord の画面共有に音が乗らなくなったことがある
  (2026-08-24 に利用者から共有された経験。原因は未特定)。低レイテンシ化のために
  API を変えたくなる場面があるが、**実際の画面共有で拾われるか確認するまでやらない**。
  レイテンシは `--chunk-ms` を詰めればほぼ足りる(README 参照)。
- `pa_*` / ncurses の呼び出しは `adapters/` の中だけ。`domain/` の関数シグネチャに
  ライブラリの型を出さない。
- **エラーを `std::cerr` に直接書かないこと。** TUI 表示中は画面が壊れる。
  `st.errors.report(...)`(`ErrorLog`)に積み、出すのは表示層の仕事。
  続行不能なときは `st.abort(...)` を使う(終了コードが 1 になる)。
- capture / playback は 3 秒失敗し続けたら諦めて終了する(`FailureWindow`)。
  source が消えたまま永久にリトライしない。
- `.monitor` source を同じ出力デバイスへ流し直すとループする。README の pavucontrol の
  注意書きを参照。

### 表示

画面の構成(2026-12-01 に整理)。上から ヘッダ 1 行(入出力と音量)/ エラー(あれば)/
メーター 2 行 / `Latency` 1 行(中継時)/ 詳細(`d` で開閉)/ 主表示の見出し / 主表示 / キー一覧。

- **行位置は `layout_screen()`(`domain/screen_layout.h`)の結果だけを使う。** TUI 側で
  行番号を足し引きしない。低い端末では詳細を削って主表示に `MIN_VIEW_BODY_ROWS` を残す。
  ビジュアライザは「主表示の矩形に描くもの」として足す。
- **普段の画面に出すのは、利用者が見て意味のある値だけ。** デバイスの内部名・チャンク長・
  frames・ドリフト補正のカウンタ(stretch / drop / pad / underruns / waits / overflow trims)は
  詳細表示に置く(`--details` で開いた状態から始められる)。旧画面は残していない
  (新旧の両方にビジュアライザを載せ続けることになるため。2026-12-01 に決定)。
- **主表示の種類・描き方・一時停止・詳細の開閉は表示スレッドの中だけの状態**
  (`TuiSettings` が初期値、`run_tui` 内の `ViewState`)。`SharedState` に戻さないこと。
- `p` / Space は**主表示を止めるだけ**(freeze)。音とメーターは止めない。無音にするのは `m`。
  以前は `p` が出力を無音にしていたが、`m` と役割が重なっていたので変えた。
- メーターは dBFS(-60〜0)。rms を塗り、peak までを薄く塗る。線形に戻さないこと
  (普通の音量で rms が 1 割程度しか振れず、小さい音が見えない)。
- 端末幅での切り詰めは必ず `shorten()`。**セル幅で数える**(日本語は 1 文字 2 セル)。
  バイト数で切ると、日本語のデバイス名が余白を残したまま `...` になる。`substr` を直接使わない。
- 波形は Unicode 点字(U+2800〜)。1 セル = 横 2 × 縦 4 ドット。
- 波形の履歴は生サンプルではなく **min/max のエンベロープ**(`WaveBucket`)で持つ。
  生で持つと表示のたびに 4 秒分(768KB)を複製することになり、しかも列ごとに 1 点だけ
  拾う描き方はピークを取りこぼす。列に複数バケットが対応するときは min/max を取ること。
- **ビジュアライザは `SampleHistory`(生のステレオ、約 170ms)を読む。** `WaveHistory` は
  畳んであるのでスペクトラムもリサージュも作れない。どちらにも音量(mute 込み)を掛けた後の
  信号を積む(メーターと同じ)。容量を変えるときは、オシロの最長区間 + トリガ探索が
  収まることを `oscilloscope.h` の `static_assert` が見ている。
- オシロ(2026-12-01)は立ち上がりのゼロクロスで揃える。0 付近の揺れで再トリガしないよう、
  直前にピークの 1 割を下回ったことを条件にしている。トリガの探索幅は 50ms 固定
  (区間に比例させると 100ms の区間で履歴に収まらない)。畳んだ結果は `WaveBucket` なので、
  描画は `render_braille_waveform` をそのまま使う(`s` の描き方も共通)。
- 主表示の拡大(`{` / `}`、2026-12-01)は**描画にだけ掛ける**(`render_braille_waveform` の `gain`)。
  履歴にも音にも掛けないこと。auto は「上げるのはゆっくり(1 秒に 2 倍まで)、下げるのは即座」。
  毎フレーム目標へ飛ばすと、音の強弱で絵の大きさが震える。-60dBFS 未満では据え置く
  (無音で雑音を最大まで拡大しない)。
- リサージュ(2026-12-01)は**縦横同じドット数の正方形**を中央に取って描く。点字のドットは
  ほぼ正方形なので、こうすると位相差が楕円の傾きとして正しく見える(横長の領域いっぱいに
  引き伸ばさないこと)。mid/side は (L∓R)/2 で、±1 に収まる代わりに 1/√2 倍に縮む
  (auto 拡大で補える)。`s` は主表示ごとに意味が違う(リサージュでは軸、他では描き方)。
- スペクトラム(2026-12-01)は 4096 点 / Hann 窓で、フルスケールの正弦波が 0dBFS に出るよう
  正規化している(係数 4/N)。FFT は外部ライブラリを使わず `domain/` に置く(依存を増やさない・
  テストに載せる)。表示は上げるのは即座・下げるのは 30dB/秒。低域は 1 列がビンの間に落ちるので
  補間する(しないと低域に空の列が並ぶ)。`{` / `}` の拡大は dB に足す形で効く。
- 止めた瞬間は**全部の主表示の履歴を写す**。止めたまま `v` で切り替えても同じ時点の絵になる。
  止めていない間は表示中の主表示の分だけ写す。
- 描き方は 2 つ(`WaveformStyle`)。`envelope` は列の min〜max を塗り、`line` は
  `WaveBucket::last`(その区間の最後の生サンプル)を拾って隣の列と繋ぐ。
  実行中に `s` で切り替わる(止めている間も、手元のバケットで描き直す)ので、**どちらのスタイルでも成立するデータの持ち方**を保つこと
  (片方のためだけに履歴の形を変えない)。

---

## この先の方向(2026-08-24 に決めたこと)

**「PulseAudio の中継ツール」から「TUI のオーディオ系ツール」へ広げる。** 本人の意向。
順序は下記。**上から順にやること**(理由も一緒に書いてあるので、飛ばす前に読む)。

1. **済: OSS 公開(2026-08-24 に public 化)** … MIT / `--version` / `cmake --install` /
   英語 README(`README.ja.md` が日本語) / GitHub Actions / `packaging/PKGBUILD`。
   公開先は https://github.com/c0-nu/audio_capture_relay_tui 。
   リポジトリ名は**当面このまま**。方向が固まってから rename する(GitHub が
   リダイレクトを張るので急がない)。
   **履歴の書き換えはもうできない**(公開前に旧メール・旧パスは除去済み)。
2. **済: `--no-relay`** … 中継せず取り込んで表示するだけ。
   **済: UI の整理(2026-12-01)** … ビジュアライザの前に、主表示の領域を空けた(上の「表示」)。
   `v` は主表示の種類の巡回(`view_kind.h`)。
3. **ビジュアライザを内蔵で 2〜3 個増やす** … spectrum(FFT)/ オシロ / Lissajous など。
   **済: オシロ・リサージュ・スペクトラム(2026-12-01)。**
   3 つ作って分かったこと(4. の API を切るときの材料):
   - 入力はどれも `SampleHistory` の写し(生ステレオ、古い順)で足りた。`WaveHistory` を読むのは波形だけ。
   - 出力はどれも「主表示の矩形(cols x rows)に点字を描く」で、`BrailleBuffer` を共有できた。
     スペクトラムだけは矩形の最下行に目盛り(文字)を置いた。
   - 表示側の共通の操作: `{` / `}` の拡大(各ビジュアライザは「ピーク」と「拡大の効かせ方」を持つ)、
     `p` の停止(止めている間も描き直しは来る。状態を進めないのは各自の責任 — スペクトラムの
     落下、auto 拡大)、`s` の切り替え(意味はビジュアライザごと)。
   - フレーム間の状態を持つもの(スペクトラムの held、FFT の作業領域、オシロの時間幅)がある。
     ビジュアライザは「状態を持つオブジェクト」にする必要がある。
   **プラグイン API を先に切らないこと。** 今の `WaveHistory` は min/max/last の
   エンベロープしか持っておらず、スペクトラム系は作れない。何を渡すべきかは
   実際に 2〜3 個作るまで分からない。作ってから固める。
4. **Visualizer プラグイン API** を切る。
5. **オーディオファイル再生** … `AudioSource` の抽象が要る。デコーダは
   **`dr_libs`(dr_wav / dr_mp3 / dr_flac)+ `stb_vorbis`** を想定
   (ヘッダオンリー・public domain / MIT 系なので MIT のままでいられる。
   `libsndfile` は LGPL、`ffmpeg` は LGPL/GPL なのでライセンスが動く)。
   **一番の作業はリサンプラ**(ファイルは 44.1kHz が多いが、内部は 48kHz 固定)。
6. **オーディオフィルタ**(やらない可能性もある)… **既定は無効**。遅延が乗るため。

### 移植性の現状(2026-08-24 実測、CI)

`.github/workflows/ci.yml` が push ごとに回る。**Ubuntu 24.04 / Debian 12 / Fedora 41 /
Arch / Alpine 3.20(musl)の 5 つでビルドが通る。** ソースは無改変で musl に乗った。
`domain` のテストは別ジョブで走る(PulseAudio も ncurses も要らない)。

- checkout はホスト側で済ませ、ビルドだけ `docker run` に渡す。コンテナ内で
  `actions/checkout` を動かすと node の ABI(特に musl)で嵌まる。
- **Alpine の `ninja-build` は `/usr/bin/ninja` を置かない。** `ninja` という名前は
  `ninja-is-really-ninja` が張る symlink なので、`-G Ninja` を使うなら両方要る。
  片方だけだと `apk add` は成功するのに configure だけが
  `CMAKE_MAKE_PROGRAM is not set` で落ちる(`CMAKE_CXX_COMPILER not set` はその巻き添え)。
- Catch2 は `v3.7.1` に固定してある(`CMakeLists.txt`)。放置しても腐らない。
- **CI に定期実行は付けていない。** GitHub は 60 日 push が無いと scheduled workflow を
  無効化するので、長期放置には効かないため。久しぶりに触るときは、まず空 push か
  `workflow_dispatch` で現況を見ること。

### プラグインは 2 系統に分けること(Visualizer と Filter を同じ API に載せない)

| | Visualizer | Filter |
| --- | --- | --- |
| 走る場所 | 表示スレッド(30fps 程度) | playback のホットパス(5〜20ms ごと) |
| データ | 履歴を**読むだけ** | 1 チャンクを**書き換える** |
| 落ちたら | 表示が壊れるだけ。音は続く | 音が止まる |
| 制約 | ゆるい | ヒープ禁止。遅延・CPU に直結 |

1 本の API にまとめると、ビジュアライザ側の都合(履歴が欲しい / 重い FFT を回したい)が
ホットパスに漏れる。**別インターフェースで切る。**

フィルタを後回しにするとしても、`assemble_output` の後・`apply_volume` の前に
**フックを刺せる隙間**だけは空けておくこと(実装は空でよい)。

### Bluetooth 取り込みは実装不要

BT オーディオ機器を繋ぐと、サウンドサーバ側が普通の source として見せる
(`bluez_input.XX_XX_XX_XX_XX_XX.a2dp-source` / `bluez_output.XX_….monitor`)。
`--source` でそのまま選べる。**「BT 対応」として何か実装しようとしないこと。**

## 次の一手(2026-08-24 時点)

### 済: quantum を下げても縮まない(実測で決着)

`clock.force-quantum 256` を強制した前後で、`--low-latency` の合計は 60ms、`out` は
32〜35ms のまま変わらなかった。理由は **PipeWire が要求レイテンシに応じて quantum を
自動で下げており、強制する前からすでに 256 だったから**(`pw-top -b -n 3` の QUANT 列で
`AudioCaptureRelay` と sink がどちらも 256、`clock.force-quantum` は 0)。

残る `out` の 30ms 前後は **sink の ALSA 側**(実測環境の USB CODEC は
`period-size 512` + `headroom 512` = 1024 フレーム ≒ 21.3ms、`pw-dump` で確認できる)。
graph quantum とは別枠なので force-quantum では動かない。**「quantum を下げれば縮む」と
再提案しないこと。**

### 残っている下げ代

1. **済: WirePlumber で `api.alsa.headroom` を下げた。** USB CODEC が
   period 512 + headroom 512(21.3ms)→ period 128 + headroom 256(8ms)になり、
   `out` が 32〜35ms → 25〜28ms、`--latency-ms 20` の `floor` が 42ms → 37ms へ。
   90 秒で underruns 0。設定は `~/.config/wireplumber/wireplumber.conf.d/` 
   (**環境側の永続設定**。ツールのリポジトリには入っていない)。
   `headroom = 128` と書いても実際は 256 に落ち着くので、**ここが底**。
2. `PACE_SLACK_CHUNKS` / `min_ring_frames` を CLI から触れるようにするか(下記の未決事項)。
   quantum で話が変わる可能性は消えたので、**判断材料はもう揃っている**。
   chunk 5ms では slack を 4 -> 2 にしても実測 50ms のまま変わらなかった = ALSA 側が
   支配的、というのが結論。触れるようにしても実利は薄い。
3. 済: `feat/low-latency` は main へマージ済み。作業ブランチはすべて削除済み。

---

## 未決事項(勝手に決めない)

- `PACE_SLACK_CHUNKS`(4)と `min_ring_frames`(2 チャンク)を CLI から触れるようにするか。
  いまは定数。chunk 5ms では実測でサーバ側の下限(約 30ms = sink の ALSA バッファ)が
  支配的なので、緩めても縮まなかった(2 に下げて実測 50ms、4 のままと同じ)。

- 出力先 sink は起動時にしか選べない。実行中に切り替えられるようにするか。
- 打ち切り(3 秒)のあと、再接続を試みるようにするか。いまは終了するだけ。
- `--source` / `--sink` は起動時の一覧に対する番号なので、デバイスの抜き差しで
  番号が変わる。名前指定を推奨する旨をどこまで README に書くか。

---

## 作業の進め方(設計規約ではありません)

### コミットには Co-Authored-By を付ける

AI が書いていることを隠さない方針(2026-08-24 に決定)。コミットメッセージの末尾に
`Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>` を入れること。
README.md / README.ja.md の末尾にも同趣旨の節がある(免責込み)ので、
**分担の書きぶりを変えたくなったら両方を揃えること**。

過去のコミットへは遡って付けない(履歴の書き換えになるため)。

### compact のタイミングは Claude 側から提案する

`/compact` を実行できるのは人間だけなので**決めるのはそちら**ですが、**言い出すのは Claude の役目**。
訊かれるまで黙っていないこと。提案するのは次がそろったとき:

- 文脈が減ってきた、または長い作業が一区切りした
- 作業ツリーが綺麗(`git status --short` が空)
- タスクが 1 つ区切れた直後で、途中の状態を抱えていない

**提案する前に、文脈にしか無いもの(決めたこと・分かったこと・次の一手)をファイルへ落とすこと。**
分割の途中やビルドが通らない状態では提案しない。先に区切りを作ってから言うこと。
