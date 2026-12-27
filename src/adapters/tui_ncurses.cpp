#include "adapters/tui_ncurses.h"

#include "domain/display_gain.h"
#include "domain/lissajous.h"
#include "domain/pan_scope.h"
#include "domain/meter_display.h"
#include "domain/oscilloscope.h"
#include "domain/screen_layout.h"
#include "domain/spectrum.h"
#include "domain/text_util.h"
#include "domain/waveform.h"
#include "tiling/editor.h"
#include "tiling/layout.h"
#include "tiling/pointer.h"

#include <ncurses.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <locale.h>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace acr {

    namespace {

        constexpr int COLOR_OK = 1;
        constexpr int COLOR_WARN = 2;
        constexpr int COLOR_ALERT = 3;
        constexpr int COLOR_INFO = 4;

        // 枠ごとの、フレームをまたぐ状態(設定ではなく描画の途中経過)。
        struct PaneRuntime {
            float auto_gain = 0.0f;       // auto 拡大の現在値。0 は未決定
            std::vector<float> held_db;   // スペクトラムのゆっくり落とした表示値
        };

        // 表示スレッドだけが持つ状態。他のスレッドは知らなくてよいので SharedState に置かない。
        struct TuiState {
            PaneSet panes;
            tiling::PaneId focus = 1;  // v / s / { } / [ ] が効く枠
            bool frozen = false;       // 主表示の更新を止めて眺める。音とメーターは止めない
            bool layout_mode = false;  // w で入る。枠の追加・移動・境界の調整
            tiling::EditorState editor;
            tiling::PointerState pointer; // マウスで押している間の状態(つかんだ境界)
            std::map<tiling::PaneId, PaneRuntime> runtime;
        };

        // 履歴の写し。止めている間はここを取り直さないので、描き方・時間軸・枠の大きさを
        // 変えても手元のデータで描き直せる。
        struct Histories {
            std::vector<WaveBucket> wave;     // 波形: WaveHistory の写し
            std::vector<StereoFrame> samples; // オシロ・リサージュ・スペクトラム: SampleHistory の写し
        };

        // 描画の作業領域。20fps のループでヒープ確保を繰り返さないよう使い回す。
        struct Scratch {
            std::vector<WaveBucket> scope;  // オシロ: samples を列ごとに畳んだもの
            SpectrumAnalyzer analyzer;      // スペクトラム: 窓関数と FFT の作業領域
            std::vector<float> bins;        // スペクトラム: ビンごとの振幅(1 フレームに 1 回だけ計算)
            bool bins_ready = false;
            std::vector<float> columns;     // スペクトラム: ドット列ごとの振幅
            BrailleBuffer render;
            std::vector<cchar_t> row;       // 点字 1 行ぶん(ncurses へ渡す形)
        };

        bool reads_wave(PaneKind k) { return k == PaneKind::Waveform; }
        bool reads_samples(PaneKind k) {
            return k == PaneKind::Scope || k == PaneKind::Lissajous || k == PaneKind::Pan || k == PaneKind::Spectrum;
        }

        // 表示中の枠が読む履歴だけを写す。
        void take_snapshots(const SharedState& st, const PaneSet& panes, Histories& h) {
            bool wave = false;
            bool samples = false;
            for (const auto& [id, s] : panes.settings) {
                wave = wave || reads_wave(s.kind);
                samples = samples || reads_samples(s.kind);
            }
            if (wave) st.wave.snapshot(h.wave);
            if (samples) st.samples.snapshot(h.samples, st.samples.capacity());
        }

        // 止めた瞬間は全部写す。止めたまま v で切り替えても、同じ時点の絵になるように。
        void take_all_snapshots(const SharedState& st, Histories& h) {
            st.wave.snapshot(h.wave);
            st.samples.snapshot(h.samples, st.samples.capacity());
        }

        // 最初に選ぶ枠。ビジュアライザがあればそれ(v / s がすぐ効くように)。
        tiling::PaneId first_focus(const PaneSet& set) {
            for (tiling::PaneId id : tiling::panes(set.layout)) {
                if (is_visualizer(set.settings.at(id).kind)) return id;
            }
            return tiling::panes(set.layout).front();
        }

        // 枠が消えたあとの後始末。選択と途中経過を、残っている枠に合わせる。
        void sync_after_change(TuiState& ts) {
            for (auto it = ts.runtime.begin(); it != ts.runtime.end();) {
                if (ts.panes.settings.count(it->first) == 0) it = ts.runtime.erase(it);
                else ++it;
            }
            if (!tiling::contains(ts.panes.layout, ts.focus)) ts.focus = first_focus(ts.panes);
            ts.editor.focus = ts.focus;
        }

        // ボタンを押したままの移動を端末に報告させる(xterm の 1002)。ncurses の mousemask は
        // 多くの terminfo で押した・離したしか有効にしないので、ここだけ自前で送る。
        constexpr const char* MOUSE_DRAG_ON = "\033[?1002h";
        constexpr const char* MOUSE_DRAG_OFF = "\033[?1002l";

        void init_screen(bool mouse) {
            setlocale(LC_ALL, "");

            initscr();
            cbreak();
            noecho();
            nodelay(stdscr, TRUE);
            keypad(stdscr, TRUE);
            curs_set(0);
            set_escdelay(25); // Esc でレイアウトモードを抜けるとき、既定の 1 秒待ちは長すぎる

            if (mouse && mousemask(BUTTON1_PRESSED | BUTTON1_RELEASED | REPORT_MOUSE_POSITION, nullptr) != 0) {
                mouseinterval(0); // 押した・離したをそのまま受ける(クリックにまとめる待ちを入れない)
                std::fputs(MOUSE_DRAG_ON, stdout);
                std::fflush(stdout);
            }

            if (has_colors()) {
                start_color();
                use_default_colors();
                init_pair(COLOR_OK, COLOR_GREEN, -1);
                init_pair(COLOR_WARN, COLOR_YELLOW, -1);
                init_pair(COLOR_ALERT, COLOR_RED, -1);
                init_pair(COLOR_INFO, COLOR_CYAN, -1);
            }
        }

        // 色は端末が対応しているときだけ。属性(太字など)は常に効かせる。
        void color_on(int pair, int attr = 0) {
            if (pair != 0 && has_colors()) attron(COLOR_PAIR(pair));
            if (attr != 0) attron(attr);
        }
        void color_off(int pair, int attr = 0) {
            if (pair != 0 && has_colors()) attroff(COLOR_PAIR(pair));
            if (attr != 0) attroff(attr);
        }

        std::optional<tiling::Direction> arrow_direction(int ch) {
            switch (ch) {
            case KEY_LEFT: return tiling::Direction::Left;
            case KEY_RIGHT: return tiling::Direction::Right;
            case KEY_UP: return tiling::Direction::Up;
            case KEY_DOWN: return tiling::Direction::Down;
            default: return std::nullopt;
            }
        }

        // ---- キー入力 ----

        // 選んでいる枠にだけ効くキー。意味は枠の中身ごとに違う。
        void handle_pane_key(TuiState& ts, int ch) {
            PaneSettings& p = ts.panes.settings.at(ts.focus);
            if (!is_visualizer(p.kind)) return;

            if (ch == 'v' || ch == 'V') {
                p.kind = next_visualizer(p.kind);
                ts.runtime.erase(ts.focus); // 前の中身の途中経過(auto 拡大・落下中の値)を持ち越さない
            } else if (ch == '{' || ch == '}') {
                p.gain_level = ch == '}' ? display_gain_up(p.gain_level) : display_gain_down(p.gain_level);
                // auto に入り直したら、ゆっくり上げずに目標へ飛ばす。
                if (!display_gain_is_auto(p.gain_level)) ts.runtime[ts.focus].auto_gain = 0.0f;
            } else if (p.kind == PaneKind::Scope && ch == '[') {
                p.scope_timebase = std::max(0, p.scope_timebase - 1);
            } else if (p.kind == PaneKind::Scope && ch == ']') {
                p.scope_timebase = std::min(SCOPE_TIMEBASE_COUNT - 1, p.scope_timebase + 1);
            } else if (ch == 's' || ch == 'S') {
                // s は中身ごとに意味が違う。リサージュと定位スコープでは軸の取り方、それ以外では描き方。
                if (p.kind == PaneKind::Lissajous) {
                    p.lissajous = p.lissajous == LissajousMode::LeftRight ? LissajousMode::MidSide
                                                                          : LissajousMode::LeftRight;
                } else if (p.kind == PaneKind::Pan) {
                    p.pan = p.pan == PanMode::Position ? PanMode::Phase : PanMode::Position;
                } else if (p.kind == PaneKind::Spectrum) {
                    p.spectrum = p.spectrum == SpectrumStyle::Bars ? SpectrumStyle::Line : SpectrumStyle::Bars;
                } else {
                    p.style = p.style == WaveformStyle::Envelope ? WaveformStyle::Line : WaveformStyle::Envelope;
                }
            }
        }

        void handle_normal_key(SharedState& st, TuiState& ts, int ch, tiling::Rect area) {
            if (st.relay_enabled && (ch == '+' || ch == '=')) {
                st.volume.store(std::clamp(st.volume.load() + 0.05f, 0.0f, 4.0f));
            } else if (st.relay_enabled && (ch == '-' || ch == '_')) {
                st.volume.store(std::clamp(st.volume.load() - 0.05f, 0.0f, 4.0f));
            } else if (st.relay_enabled && (ch == 'm' || ch == 'M')) {
                st.muted.store(!st.muted.load());
            } else if (ch == 'p' || ch == 'P' || ch == ' ') {
                ts.frozen = !ts.frozen;
            } else if (ch == 'd' || ch == 'D') {
                ts.panes = toggle_details(ts.panes, st.relay_enabled);
                sync_after_change(ts);
            } else if (ch == 'w' || ch == 'W') {
                ts.layout_mode = true;
                ts.editor.mode = tiling::EditMode::Select;
                ts.editor.focus = ts.focus;
            } else if (auto dir = arrow_direction(ch)) {
                const auto placement = tiling::place(ts.panes.layout, area, pane_place_options());
                if (auto n = tiling::neighbor(placement, ts.focus, *dir)) ts.focus = *n;
            } else if (ch == '\t' || ch == KEY_BTAB) {
                const auto ids = tiling::panes(ts.panes.layout);
                const auto it = std::find(ids.begin(), ids.end(), ts.focus);
                const std::size_t i = static_cast<std::size_t>(it - ids.begin());
                const std::size_t n = ids.size();
                ts.focus = ids[ch == '\t' ? (i + 1) % n : (i + n - 1) % n];
            } else {
                handle_pane_key(ts, ch);
            }
        }

        std::optional<tiling::EditInput> edit_input_of(int ch, tiling::EditMode mode) {
            using I = tiling::EditInput;
            switch (ch) {
            case KEY_LEFT: return I::Left;
            case KEY_RIGHT: return I::Right;
            case KEY_UP: return I::Up;
            case KEY_DOWN: return I::Down;
            case '\n':
            case '\r':
            case KEY_ENTER: return I::Confirm;
            case 27: return I::Cancel; // Esc
            case 'a':
            case 'A': return I::Add;
            case 'x':
            case 'X': return I::Close;
            case 'm':
            case 'M': return I::Move;
            case 'r': return I::Resize;
            case 'w':
            case 'W':
                // 入ったときと同じキーで抜けられるように(Select のときだけ)。
                if (mode == tiling::EditMode::Select) return I::Confirm;
                return std::nullopt;
            default: return std::nullopt;
            }
        }

        void handle_layout_key(TuiState& ts, int ch, tiling::Rect area, const PaneDefaults& defaults) {
            const bool selecting = ts.editor.mode == tiling::EditMode::Select;
            if (selecting && (ch == 'c' || ch == 'C')) {
                // 中身の切り替え。メーター・詳細も含めて全種類を巡回する。
                PaneSettings& p = ts.panes.settings.at(ts.editor.focus);
                p.kind = next_pane_kind(p.kind);
                ts.runtime.erase(ts.editor.focus);
                return;
            }
            if (selecting && ch == 'R') {
                // 既定に戻す。壊れたレイアウトが保存され続けるのを防ぐ逃げ道。
                ts.panes = default_panes(defaults);
                ts.runtime.clear();
                ts.focus = first_focus(ts.panes);
                ts.editor.focus = ts.focus;
                return;
            }
            const auto in = edit_input_of(ch, ts.editor.mode);
            if (!in) return;

            const tiling::EditResult r = tiling::edit(ts.panes.layout, ts.editor, *in, area, pane_place_options());
            ts.panes = apply_edit(ts.panes, r, defaults.style);
            ts.editor = r.state;
            ts.focus = r.state.focus;
            if (r.closed) ts.runtime.erase(*r.closed);
            if (r.finished) ts.layout_mode = false;
        }

        std::optional<tiling::PointerAction> pointer_action(mmask_t b) {
            if (b & BUTTON1_PRESSED) return tiling::PointerAction::Press;
            if (b & BUTTON1_RELEASED) return tiling::PointerAction::Release;
            if (b & REPORT_MOUSE_POSITION) return tiling::PointerAction::Motion;
            return std::nullopt;
        }

        // クリックで枠を選び、境界をつかんでドラッグで動かす。普段もレイアウトモード中も同じ。
        // 1 回の KEY_MOUSE の後ろに複数のイベントが溜まっていることがある(1 回の読み込みに
        // 移動と離しが一緒に届いたとき)。getmouse を 1 回で済ませると離しを取りこぼし、
        // つかんだままになる(実測)。ERR が返るまで全部取り出すこと。
        void handle_mouse(TuiState& ts, tiling::Rect area) {
            MEVENT ev;
            while (getmouse(&ev) == OK) {
                const auto action = pointer_action(ev.bstate);
                if (!action) continue;

                const tiling::PointerResult r =
                    tiling::pointer(ts.panes.layout, ts.pointer, *action, ev.x, ev.y, area, pane_place_options());
                ts.panes.layout = r.layout;
                ts.pointer = r.state;
                if (r.clicked) {
                    ts.focus = *r.clicked;
                    ts.editor.focus = ts.focus;
                    // 辺を選んでいる途中などで別の枠を選んだら、選び直しから(その枠に同じ辺があるとは限らない)
                    ts.editor.mode = tiling::EditMode::Select;
                }
            }
        }

        // 溜まっているキーをすべて処理する。
        void handle_keys(SharedState& st, TuiState& ts, tiling::Rect area, const PaneDefaults& defaults) {
            int ch = getch();
            while (ch != ERR) {
                if (ch == 'q' || ch == 'Q') st.request_stop();
                else if (ch == KEY_RESIZE) {}
                else if (ch == KEY_MOUSE) handle_mouse(ts, area);
                else if (ts.layout_mode) handle_layout_key(ts, ch, area, defaults);
                else handle_normal_key(st, ts, ch, area);
                ch = getch();
            }
        }

        // ---- 描画の小道具 ----

        // 1 行を [x, x + w) に収めて書く。セル幅で切る(日本語は 1 文字 2 セル)。
        void draw_text(int row, int x, int w, const std::string& text) {
            if (w <= 0) return;
            mvaddstr(row, x, shorten(text, w).c_str());
        }

        // 左から順に書いていき、枠の右端を越えないようにする。
        struct LineWriter {
            int row = 0;
            int x = 0;
            int end = 0;

            void put(const std::string& s, int color = 0, int attr = 0) {
                const int room = end - x;
                if (room <= 0) return;
                const std::string fitted = shorten(s, room);
                color_on(color, attr);
                mvaddstr(row, x, fitted.c_str());
                color_off(color, attr);
                x += display_width(fitted);
            }
        };

        enum class TitleStyle { Normal, Focused, Editing };

        // "── title ─────" の見出し。罫線は 1 セル 3 バイトなので、セル数で数えて伸ばす。
        void draw_title(int row, int x, int w, const std::string& title, TitleStyle style) {
            if (w <= 0) return;
            const int title_color = style == TitleStyle::Editing ? COLOR_WARN : COLOR_INFO;
            const int title_attr = style == TitleStyle::Normal ? 0 : (A_BOLD | A_REVERSE);

            LineWriter out{row, x, x + w};
            const std::string head = shorten(" " + title + " ", std::max(0, w - 3));
            out.put("──", COLOR_INFO);
            out.put(head, title_color, title_attr);
            std::string rest;
            for (int used = 2 + display_width(head); used < w; ++used) rest += "─";
            out.put(rest, COLOR_INFO);
        }

        // ---- ヘッダ・エラー・キー一覧 ----

        // 1 行目: 左にアプリ名と入出力、右に音量などの状態。
        void draw_header(const SharedState& st, const TuiState& ts, int row, int cols) {
            // 右側は ASCII だけで組む(バイト数 = セル数として右寄せできるように)。
            std::ostringstream right;
            if (st.relay_enabled) {
                right << "vol " << std::fixed << std::setprecision(0) << (st.volume.load() * 100.0f) << "%";
            } else {
                right << "visualize only";
            }
            const bool muted = st.relay_enabled && st.muted.load();
            std::string status = right.str();
            int right_len = static_cast<int>(status.size())
                            + (muted ? 6 : 0)          // " MUTED"
                            + (ts.frozen ? 7 : 0);     // " FROZEN"

            std::string flow = st.source_description;
            if (st.relay_enabled) {
                flow += " -> ";
                flow += st.sink_description.empty() ? std::string("(default sink)") : st.sink_description;
            }

            const std::string app = "AudioCaptureRelay  ";
            color_on(0, A_BOLD);
            draw_text(row, 0, cols - 1, app);
            color_off(0, A_BOLD);
            // 左は右側と重ならない幅で切る。
            const int left_room = cols - 1 - right_len - 2 - static_cast<int>(app.size());
            if (left_room > 0) mvaddstr(row, static_cast<int>(app.size()), shorten(flow, left_room).c_str());

            int col = cols - 1 - right_len;
            if (col <= static_cast<int>(app.size())) return; // 狭すぎるときは状態を諦める
            mvaddstr(row, col, status.c_str());
            col += static_cast<int>(status.size());
            if (muted) {
                color_on(COLOR_WARN, A_BOLD);
                mvaddstr(row, col, " MUTED");
                color_off(COLOR_WARN, A_BOLD);
                col += 6;
            }
            if (ts.frozen) {
                color_on(COLOR_INFO, A_BOLD);
                mvaddstr(row, col, " FROZEN");
                color_off(COLOR_INFO, A_BOLD);
            }
        }

        // エラーは stderr ではなくここに出す(TUI 中に stderr へ書くと画面が壊れる)。
        void draw_error(const ErrorLog::Snapshot& err, int row, int cols) {
            std::ostringstream line;
            line << "Error: " << err.message << "  (" << err.count << " total)";
            color_on(COLOR_ALERT);
            draw_text(row, 0, cols - 1, line.str());
            color_off(COLOR_ALERT);
        }

        // キー一覧。選んでいる枠とモードによって効くキーが違うので、毎回組み立てる。
        void draw_footer(const SharedState& st, const TuiState& ts, int row, int cols) {
            LineWriter out{row, 0, cols - 1};
            if (!ts.layout_mode) {
                const PaneKind kind = ts.panes.settings.at(ts.focus).kind;
                // レイアウトモードの入口(w)は狭い端末でも切れないよう前に置く。
                std::string s = "q quit  ";
                if (st.relay_enabled) s += "+/- vol  m mute  ";
                s += "w layout  ";
                if (tiling::panes(ts.panes.layout).size() > 1) s += "tab pane  ";
                if (is_visualizer(kind)) s += "v view  s style  { } gain  ";
                if (kind == PaneKind::Scope) s += "[ ] time  ";
                s += "p freeze  d details";
                out.put(s);
                return;
            }

            using M = tiling::EditMode;
            std::string mode;
            std::string keys;
            switch (ts.editor.mode) {
            case M::Select: {
                mode = "LAYOUT";
                const auto in = tiling::available_inputs(ts.panes.layout, ts.editor);
                const auto has = [&](tiling::EditInput i) { return std::find(in.begin(), in.end(), i) != in.end(); };
                if (has(tiling::EditInput::Left)) keys += "arrows select  ";
                keys += "a add  ";
                if (has(tiling::EditInput::Close)) keys += "x close  ";
                if (has(tiling::EditInput::Move)) keys += "m move  ";
                if (has(tiling::EditInput::Resize)) keys += "r resize  ";
                keys += "c content  R reset  Enter done";
                break;
            }
            case M::ChooseSide:
                mode = "ADD";
                keys = "arrows: side for the new pane  Esc cancel";
                break;
            case M::Move:
                mode = "MOVE";
                keys = "arrows: swap with the neighbor  Enter done";
                break;
            case M::ChooseEdge:
                mode = "RESIZE";
                keys = "arrows: pick an edge  Enter start  Esc cancel";
                break;
            case M::MoveEdge: {
                mode = "RESIZE";
                const bool lr = ts.editor.edge == tiling::Direction::Left || ts.editor.edge == tiling::Direction::Right;
                keys = std::string(lr ? "left/right" : "up/down") + ": move the edge  Enter done";
                break;
            }
            }
            out.put(" " + mode + " ", COLOR_WARN, A_BOLD | A_REVERSE);
            out.put("  " + keys);
        }

        // ---- 枠の中身 ----

        int zone_color(LevelZone z) {
            switch (z) {
            case LevelZone::Clip: return COLOR_ALERT;
            case LevelZone::Hot: return COLOR_WARN;
            case LevelZone::Normal: break;
            }
            return COLOR_OK;
        }

        // L / R の 2 行(+ 中継時はレイテンシ行)。バーは dBFS(-60〜0)で、rms を塗り・peak までを薄く塗る。
        void draw_meters(const SharedState& st, const RelayConfig& cfg, tiling::Rect body) {
            // "L " + バー + " pk -12.3dB" + "  CLIP 100.0%" が収まる幅にする。
            constexpr int fixed_cells = 2 + 11 + 13 + 1;
            const int bar_width = std::clamp(body.w - fixed_cells, 8, 64);

            const float clips = st.clip_ratio.load();
            std::ostringstream clip_text;
            if (clips > 0.0f) clip_text << "  CLIP " << std::fixed << std::setprecision(1) << (clips * 100.0f) << "%";
            else clip_text << "  clip none";

            const float rms[2] = {st.rms_l.load(), st.rms_r.load()};
            const float peak[2] = {st.peak_l.load(), st.peak_r.load()};
            for (int ch = 0; ch < 2 && ch < body.h; ++ch) {
                LineWriter out{body.y + ch, body.x, body.x + body.w};
                out.put(ch == 0 ? "L " : "R ");
                out.put(level_bar(rms[ch], peak[ch], bar_width), zone_color(level_zone(peak[ch])));
                std::ostringstream db;
                db << " pk " << std::setw(7) << format_db(peak[ch]); // 最長 7 文字に揃えて桁を動かさない
                out.put(db.str());
                // クリップ率は L / R 合算の値なので、R の行にだけ出す。
                if (ch == 1) {
                    if (clips > 0.0f) out.put(clip_text.str(), COLOR_ALERT, A_BOLD);
                    else out.put(clip_text.str());
                }
            }

            if (!st.relay_enabled || body.h < 3) return;
            const auto ms = [](std::int64_t frames) { return frames_to_ms(static_cast<double>(frames)); };
            const std::int64_t drift_ms = st.drift_ms.load();
            std::ostringstream line;
            line << std::fixed << std::setprecision(0)
            << "Latency " << ms(st.smoothed_total_frames.load()) << " / " << cfg.latency_ms << "ms";
            // 要求どおりに下げられない環境では、実際に狙っている水位も出す。
            if (st.raised_target.load()) line << " (floor " << ms(st.effective_target_frames.load()) << "ms)";
            line << "  ring " << ms(static_cast<std::int64_t>(st.ring.frames_buffered()))
            << " + out " << ms(st.downstream_frames.load())
            << "  drift " << (drift_ms >= 0 ? "+" : "") << drift_ms << "ms";
            draw_text(body.y + 2, body.x, body.w, line.str());
        }

        // 普段は要らないが、調べるときに要る値をまとめる。
        std::vector<std::string> details_lines(const SharedState& st, const RelayConfig& cfg) {
            std::vector<std::string> lines;
            lines.push_back("Source  " + st.source_name + (st.source_is_monitor ? "  [monitor]" : "  [input]"));
            if (st.relay_enabled) {
                lines.push_back("Sink    " + (st.sink_name.empty() ? std::string("(default sink)") : st.sink_name));
            }

            std::ostringstream stream;
            stream << "Stream  chunk " << cfg.chunk_ms << "ms | frames " << st.frames_captured.load()
            << " | rt threads " << st.realtime_threads.load()
            << " | errors " << st.errors.count();
            lines.push_back(stream.str());

            if (st.relay_enabled) {
                std::ostringstream c;
                c << "Fixes   stretch " << st.stretches.load() << "/" << st.stretch_frames.load() << "f"
                << " | drop " << st.drops.load() << "/" << st.drop_frames.load() << "f"
                << " | pad " << st.pads.load() << "/" << st.pad_frames.load() << "f"
                << " | underruns " << st.underruns.load() << "/" << st.underrun_frames.load() << "f"
                << " | waits " << st.capture_waits.load()
                << " | overflow trims " << st.overflow_trims.load();
                lines.push_back(c.str());
            }
            return lines;
        }

        void draw_details(const SharedState& st, const RelayConfig& cfg, tiling::Rect body) {
            const auto lines = details_lines(st, cfg);
            for (int i = 0; i < body.h && i < static_cast<int>(lines.size()); ++i) {
                draw_text(body.y + i, body.x, body.w, lines[static_cast<std::size_t>(i)]);
            }
        }

        // ドットのビット(0〜255)-> ncurses のセル。setlocale の後に初めて呼ばれること。
        const std::array<cchar_t, 256>& braille_cells() {
            static const std::array<cchar_t, 256> table = [] {
                std::array<cchar_t, 256> t{};
                for (std::size_t i = 0; i < t.size(); ++i) {
                    const wchar_t text[2] = {static_cast<wchar_t>(0x2800 + i), L'\0'};
                    setcchar(&t[i], text, A_NORMAL, 0, nullptr);
                }
                return t;
            }();
            return table;
        }

        // sc.render を body の幅で描く(render_braille_* に渡した cols は body.w であること)。
        // UTF-8 の lines を mvaddstr で渡すと、1 文字ずつの解釈に 200x43 で約 1.6ms かかり、
        // 表示スレッドの負荷の大半になる(実測)。変換済みのセルを行ごと渡せば約 0.1ms。
        void draw_braille(tiling::Rect body, Scratch& sc) {
            if (body.w <= 0) return;
            const auto& table = braille_cells();
            const std::size_t cols = static_cast<std::size_t>(body.w);
            const std::vector<unsigned char>& cells = sc.render.cells;
            sc.row.resize(cols);
            for (int y = 0; y < body.h && (static_cast<std::size_t>(y) + 1) * cols <= cells.size(); ++y) {
                const std::size_t first = static_cast<std::size_t>(y) * cols;
                for (std::size_t x = 0; x < cols; ++x) sc.row[x] = table[cells[first + x]];
                mvadd_wchnstr(body.y + y, body.x, sc.row.data(), body.w);
            }
        }

        // 描くもののピークから、今回使う拡大率を決める(auto ならここで 1 フレーム進める)。
        // 止めている間は auto を進めない(止めた時点の絵を保つ)。
        float applied_gain(const PaneSettings& p, PaneRuntime& rt, float peak, float dt) {
            if (!display_gain_is_auto(p.gain_level)) return display_gain_fixed(p.gain_level);
            rt.auto_gain = auto_gain_step(rt.auto_gain, peak, dt);
            return rt.auto_gain;
        }

        // 枠 1 つ分の見出しと本体。見出しの文字列を返し、本体はここで描く。
        std::string draw_visualizer(const PaneSettings& p, PaneRuntime& rt, tiling::Rect body,
                                    const Histories& h, Scratch& sc, bool frozen, float dt) {
            const float gain_dt = frozen ? 0.0f : dt;
            std::ostringstream title;
            switch (p.kind) {
            case PaneKind::Waveform: {
                const float gain = applied_gain(p, rt, wave_peak(h.wave), gain_dt);
                title << "waveform (mono) [" << waveform_style_name(p.style) << "] ["
                      << display_gain_label(p.gain_level, gain) << "]";
                render_braille_waveform(h.wave, body.w, body.h, p.style, sc.render, gain);
                draw_braille(body, sc);
                break;
            }
            case PaneKind::Scope: {
                const int ms = SCOPE_TIMEBASES_MS[p.scope_timebase];
                const auto window = static_cast<std::size_t>(frames_per_ms_span(ms));
                // 点字 1 セルは横 2 ドットなので、ドット列と同じ数に畳めば 1 列 = 1 バケットになる。
                const ScopeTrigger trig = make_scope_buckets(h.samples, window,
                                                             static_cast<std::size_t>(body.w) * 2, sc.scope);
                const float gain = applied_gain(p, rt, wave_peak(sc.scope), gain_dt);
                title << "scope (mono) " << ms << "ms [" << waveform_style_name(p.style) << "] ["
                      << display_gain_label(p.gain_level, gain) << "]";
                if (!trig.triggered) title << " [no trigger]";
                render_braille_waveform(sc.scope, body.w, body.h, p.style, sc.render, gain);
                draw_braille(body, sc);
                break;
            }
            case PaneKind::Lissajous: {
                const float gain = applied_gain(p, rt, lissajous_peak(h.samples, p.lissajous), gain_dt);
                title << "lissajous [" << lissajous_mode_label(p.lissajous) << "] ["
                      << display_gain_label(p.gain_level, gain) << "]";
                render_braille_lissajous(h.samples, body.w, body.h, p.lissajous, gain, sc.render);
                draw_braille(body, sc);
                break;
            }
            case PaneKind::Pan: {
                // 高さに余裕があれば下に目盛りの行、さらに余裕があれば位相相関の行を置く。
                const bool axis = body.h >= 4;
                const bool corr = body.h >= 6;
                const int plot_rows = body.h - (axis ? 1 : 0) - (corr ? 1 : 0);
                const float gain = applied_gain(p, rt, pan_peak(h.samples, p.pan), gain_dt);
                title << "pan [" << pan_mode_label(p.pan) << "] [" << display_gain_label(p.gain_level, gain) << "]";
                render_braille_pan(h.samples, body.w, plot_rows, p.pan, gain, sc.render);
                draw_braille(body, sc);
                if (axis) {
                    color_on(COLOR_INFO);
                    mvaddstr(body.y + plot_rows, body.x, pan_axis(body.w, p.pan).c_str());
                    color_off(COLOR_INFO);
                }
                if (corr) {
                    // 逆相寄り(負)は赤、それ以外は普段の色。
                    const auto c = stereo_correlation(h.samples);
                    const int color = c && *c < 0.0f ? COLOR_ALERT : COLOR_INFO;
                    color_on(color);
                    mvaddstr(body.y + plot_rows + 1, body.x, correlation_bar(c, body.w).c_str());
                    color_off(color);
                }
                break;
            }
            case PaneKind::Spectrum: {
                // 高さに余裕があれば最下行を周波数の目盛りにする。
                const bool axis = body.h >= 4;
                const int plot_rows = axis ? body.h - 1 : body.h;

                if (!sc.bins_ready) {
                    sc.analyzer.analyze(h.samples, sc.bins);
                    sc.bins_ready = true;
                }
                spectrum_columns(sc.bins, body.w * 2, sc.columns);
                // 止めている間は落とさない(止めた時点の表示を保つ)。
                hold_spectrum(rt.held_db, sc.columns, gain_dt);

                float peak = 0.0f;
                for (float a : sc.columns) peak = std::max(peak, a);
                const float gain = applied_gain(p, rt, peak, gain_dt);

                title << "spectrum (mono) [" << spectrum_style_name(p.spectrum) << "] ["
                      << display_gain_label(p.gain_level, gain) << "]";
                render_braille_spectrum(rt.held_db, body.w, plot_rows, p.spectrum, gain, sc.render);
                draw_braille(body, sc);
                if (axis) {
                    color_on(COLOR_INFO);
                    mvaddstr(body.y + plot_rows, body.x, spectrum_axis(body.w).c_str());
                    color_off(COLOR_INFO);
                }
                break;
            }
            case PaneKind::Meters:
            case PaneKind::Details: break;
            }
            if (frozen) title << " [frozen]";
            return title.str();
        }

        void draw_pane(const SharedState& st, const RelayConfig& cfg, TuiState& ts, const tiling::Placed& placed,
                       const Histories& h, Scratch& sc, float dt) {
            const tiling::Rect r = placed.rect;
            if (r.w <= 0 || r.h <= 0) return;
            const PaneSettings& p = ts.panes.settings.at(placed.pane);
            const tiling::Rect body{r.x, r.y + PANE_TITLE_ROWS, r.w, r.h - PANE_TITLE_ROWS};

            std::string title;
            if (p.kind == PaneKind::Meters) {
                title = "levels";
                draw_meters(st, cfg, body);
            } else if (p.kind == PaneKind::Details) {
                title = "details";
                draw_details(st, cfg, body);
            } else {
                title = draw_visualizer(p, ts.runtime[placed.pane], body, h, sc, ts.frozen, dt);
            }

            TitleStyle style = TitleStyle::Normal;
            if (placed.pane == ts.focus) style = ts.layout_mode ? TitleStyle::Editing : TitleStyle::Focused;
            draw_title(r.y, r.x, r.w, title, style);
        }

        // 左右に並んだ枠の間の縦線。
        void draw_separators(const tiling::Placement& placement) {
            color_on(COLOR_INFO);
            for (const tiling::Separator& s : placement.separators) {
                if (s.axis != tiling::Axis::Row) continue;
                for (int i = 0; i < s.length; ++i) mvaddstr(s.y + i, s.x, "│");
            }
            color_off(COLOR_INFO);
        }

        // pane の edge の辺を太線で示す。
        void draw_edge(const tiling::Placement& placement, tiling::PaneId pane, tiling::Direction edge, tiling::Rect area) {
            const auto it = std::find_if(placement.panes.begin(), placement.panes.end(),
                                         [&](const tiling::Placed& p) { return p.pane == pane; });
            if (it == placement.panes.end()) return;
            const tiling::Rect r = it->rect;
            const int bottom = area.y + area.h;
            const int right = area.x + area.w;

            color_on(COLOR_WARN, A_BOLD);
            switch (edge) {
            case tiling::Direction::Left:
            case tiling::Direction::Right: {
                const int x = edge == tiling::Direction::Right ? r.x + r.w : r.x - 1;
                if (x >= area.x && x < right)
                    for (int y = r.y; y < r.y + r.h; ++y) mvaddstr(y, x, "┃");
                break;
            }
            case tiling::Direction::Up:
            case tiling::Direction::Down: {
                // 上下の境界は下側の枠の見出しの行。その行の、この枠の幅の分だけを太線にする。
                const int y = edge == tiling::Direction::Up ? r.y : r.y + r.h;
                if (y >= area.y && y < bottom)
                    for (int x = r.x; x < r.x + r.w && x < right; ++x) mvaddstr(y, x, "━");
                break;
            }
            }
            color_off(COLOR_WARN, A_BOLD);
        }

        // マウスでつかんでいる境界、またはレイアウトモードで選んでいる辺。
        void draw_selected_edge(const TuiState& ts, const tiling::Placement& placement, tiling::Rect area) {
            if (tiling::dragging(ts.pointer)) {
                draw_edge(placement, ts.pointer.edge->pane, ts.pointer.edge->edge, area);
                return;
            }
            if (!ts.layout_mode) return;
            if (ts.editor.mode != tiling::EditMode::ChooseEdge && ts.editor.mode != tiling::EditMode::MoveEdge) return;
            draw_edge(placement, ts.focus, ts.editor.edge, area);
        }

    } // namespace

    PaneSet run_tui(SharedState& st, const RelayConfig& cfg, const TuiSettings& initial) {
        init_screen(initial.mouse);

        TuiState ts;
        ts.panes = initial.panes;
        ts.focus = first_focus(ts.panes);
        ts.editor.focus = ts.focus;

        Histories histories;
        Scratch scratch;
        bool was_frozen = false;
        auto last_frame = std::chrono::steady_clock::now();

        while (st.is_running()) {
            int rows = 0, cols = 0;
            getmaxyx(stdscr, rows, cols);
            const auto err = st.errors.snapshot();

            LayoutRequest req;
            req.rows = rows;
            req.cols = cols;
            req.error_line = err.count > 0;
            const ScreenLayout l = layout_screen(req);

            handle_keys(st, ts, l.panes, initial.defaults);

            const auto now = std::chrono::steady_clock::now();
            const float dt = std::chrono::duration<float>(now - last_frame).count();
            last_frame = now;

            // 止めている間は写し直さない(手元のデータで描き直す)。
            if (ts.frozen && !was_frozen) take_all_snapshots(st, histories);
            else if (!ts.frozen) take_snapshots(st, ts.panes, histories);
            was_frozen = ts.frozen;

            erase();

            if (!l.fits) {
                mvaddstr(0, 0, "Terminal too small.");
                refresh();
                std::this_thread::sleep_for(std::chrono::milliseconds(80));
                continue;
            }

            draw_header(st, ts, l.header_row, cols);
            if (l.error_row >= 0) draw_error(err, l.error_row, cols);

            const tiling::Placement placement = tiling::place(ts.panes.layout, l.panes, pane_place_options());
            scratch.bins_ready = false;
            for (const tiling::Placed& p : placement.panes) draw_pane(st, cfg, ts, p, histories, scratch, dt);
            draw_separators(placement);
            draw_selected_edge(ts, placement, l.panes);
            draw_footer(st, ts, l.footer_row, cols);

            refresh();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        if (initial.mouse) {
            std::fputs(MOUSE_DRAG_OFF, stdout);
            std::fflush(stdout);
        }
        endwin();
        return ts.panes;
    }

} // namespace acr
