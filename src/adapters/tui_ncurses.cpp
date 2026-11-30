#include "adapters/tui_ncurses.h"

#include "domain/display_gain.h"
#include "domain/lissajous.h"
#include "domain/meter_display.h"
#include "domain/oscilloscope.h"
#include "domain/screen_layout.h"
#include "domain/spectrum.h"
#include "domain/text_util.h"
#include "domain/waveform.h"

#include <ncurses.h>

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <locale.h>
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

        // 表示スレッドだけが持つ状態。他のスレッドは知らなくてよいので SharedState に置かない。
        struct ViewState {
            ViewKind view = ViewKind::Waveform;
            WaveformStyle style = WaveformStyle::Envelope; // 波形とオシロで共通
            LissajousMode lissajous = LissajousMode::LeftRight; // リサージュでの s の切り替え先
            SpectrumStyle spectrum = SpectrumStyle::Bars;       // スペクトラムでの s の切り替え先
            bool details = false;
            bool frozen = false; // 主表示の更新を止めて眺める。音とメーターは止めない
            int scope_timebase = SCOPE_DEFAULT_TIMEBASE; // SCOPE_TIMEBASES_MS の添字
            int gain_level = DISPLAY_GAIN_DEFAULT;       // 主表示の縦の拡大(波形とオシロで共通)
            float auto_gain = 0.0f;                      // auto のときの現在値。0 は未決定
        };

        // 主表示が描画間で使い回すバッファ。20fps のループでヒープ確保を繰り返さないよう保持する。
        // 止めている間はここを取り直さないので、描き方・時間軸・端末幅を変えても手元のデータで描き直せる。
        struct ViewBuffers {
            std::vector<WaveBucket> wave;      // 波形: WaveHistory の写し
            std::vector<StereoFrame> samples;  // オシロ・リサージュ: SampleHistory の写し
            std::vector<WaveBucket> scope;     // オシロ: samples を列ごとに畳んだもの
            SpectrumAnalyzer analyzer;         // スペクトラム: 窓関数と FFT の作業領域
            std::vector<float> bins;           // スペクトラム: ビンごとの振幅
            std::vector<float> columns;        // スペクトラム: ドット列ごとの振幅
            std::vector<float> held_db;        // スペクトラム: ゆっくり落とした表示値(dB)
            WaveformRenderBuffer render;
        };

        // 表示中の主表示が読む履歴だけを写す。
        void take_snapshot(const SharedState& st, ViewKind view, ViewBuffers& buf) {
            switch (view) {
            case ViewKind::Waveform: st.wave.snapshot(buf.wave); break;
            case ViewKind::Scope:
            case ViewKind::Lissajous:
            case ViewKind::Spectrum: st.samples.snapshot(buf.samples, st.samples.capacity()); break;
            case ViewKind::Hidden: break;
            }
        }

        // 止めた瞬間は全部写す。止めたまま v で切り替えても、同じ時点の絵になるように。
        void take_all_snapshots(const SharedState& st, ViewBuffers& buf) {
            st.wave.snapshot(buf.wave);
            st.samples.snapshot(buf.samples, st.samples.capacity());
        }

        void init_screen() {
            setlocale(LC_ALL, "");

            initscr();
            cbreak();
            noecho();
            nodelay(stdscr, TRUE);
            keypad(stdscr, TRUE);
            curs_set(0);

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

        // 溜まっているキーをすべて処理する。
        void handle_keys(SharedState& st, ViewState& vs) {
            int ch = getch();
            while (ch != ERR) {
                if (ch == 'q' || ch == 'Q') {
                    st.request_stop();
                } else if (st.relay_enabled && (ch == '+' || ch == '=')) {
                    st.volume.store(std::clamp(st.volume.load() + 0.05f, 0.0f, 4.0f));
                } else if (st.relay_enabled && (ch == '-' || ch == '_')) {
                    st.volume.store(std::clamp(st.volume.load() - 0.05f, 0.0f, 4.0f));
                } else if (st.relay_enabled && (ch == 'm' || ch == 'M')) {
                    st.muted.store(!st.muted.load());
                } else if (ch == 'v' || ch == 'V') {
                    vs.view = next_view(vs.view);
                } else if (vs.view != ViewKind::Hidden && (ch == '{' || ch == '}')) {
                    vs.gain_level = ch == '}' ? display_gain_up(vs.gain_level) : display_gain_down(vs.gain_level);
                    // auto に入り直したら、ゆっくり上げずに目標へ飛ばす。
                    if (!display_gain_is_auto(vs.gain_level)) vs.auto_gain = 0.0f;
                } else if (vs.view == ViewKind::Scope && ch == '[') {
                    vs.scope_timebase = std::max(0, vs.scope_timebase - 1);
                } else if (vs.view == ViewKind::Scope && ch == ']') {
                    vs.scope_timebase = std::min(SCOPE_TIMEBASE_COUNT - 1, vs.scope_timebase + 1);
                } else if (ch == 's' || ch == 'S') {
                    // s は主表示ごとに意味が違う。リサージュでは軸の取り方、それ以外では描き方。
                    if (vs.view == ViewKind::Lissajous) {
                        vs.lissajous = vs.lissajous == LissajousMode::LeftRight ? LissajousMode::MidSide
                                                                                : LissajousMode::LeftRight;
                    } else if (vs.view == ViewKind::Spectrum) {
                        vs.spectrum = vs.spectrum == SpectrumStyle::Bars ? SpectrumStyle::Line : SpectrumStyle::Bars;
                    } else {
                        vs.style = vs.style == WaveformStyle::Envelope ? WaveformStyle::Line : WaveformStyle::Envelope;
                    }
                } else if (ch == 'p' || ch == 'P' || ch == ' ') {
                    vs.frozen = !vs.frozen;
                } else if (ch == 'd' || ch == 'D') {
                    vs.details = !vs.details;
                }
                ch = getch();
            }
        }

        // ASCII / 日本語混じりの 1 行。端末幅を超えないようセル幅で切る。
        void draw_text(int row, int col, int cols, const std::string& text) {
            const int room = cols - 1 - col;
            if (room <= 0) return;
            mvaddstr(row, col, shorten(text, room).c_str());
        }

        // "── title ─────" の見出し。罫線は 1 セル 3 バイトなので、セル数で数えて伸ばす。
        void draw_rule(int row, int cols, const std::string& title) {
            std::string line = "── ";
            const std::string head = shorten(title, std::max(0, cols - 6));
            line += head;
            line += ' ';
            int used = 3 + display_width(head) + 1;
            for (; used < cols - 1; ++used) line += "─";
            color_on(COLOR_INFO);
            mvaddstr(row, 0, line.c_str());
            color_off(COLOR_INFO);
        }

        // 1 行目: 左にアプリ名と入出力、右に音量などの状態。
        void draw_header(const SharedState& st, const ViewState& vs, int row, int cols) {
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
                            + (vs.frozen ? 7 : 0);     // " FROZEN"

            std::string flow = st.source_description;
            if (st.relay_enabled) {
                flow += " -> ";
                flow += st.sink_description.empty() ? std::string("(default sink)") : st.sink_description;
            }

            const std::string app = "AudioCaptureRelay  ";
            color_on(0, A_BOLD);
            draw_text(row, 0, cols, app);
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
            if (vs.frozen) {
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
            draw_text(row, 0, cols, line.str());
            color_off(COLOR_ALERT);
        }

        int zone_color(LevelZone z) {
            switch (z) {
            case LevelZone::Clip: return COLOR_ALERT;
            case LevelZone::Hot: return COLOR_WARN;
            case LevelZone::Normal: break;
            }
            return COLOR_OK;
        }

        // L / R の 2 行。バーは dBFS(-60〜0)で、rms を塗り・peak までを薄く塗る。
        void draw_meters(const SharedState& st, int row, int cols) {
            // "L " + バー + " pk -12.3dB" + "  CLIP 100.0%" が収まる幅にする。
            constexpr int fixed_cells = 2 + 11 + 13 + 1;
            const int bar_width = std::clamp(cols - fixed_cells, 8, 64);

            const float clips = st.clip_ratio.load();
            std::ostringstream clip_text;
            if (clips > 0.0f) clip_text << "  CLIP " << std::fixed << std::setprecision(1) << (clips * 100.0f) << "%";
            else clip_text << "  clip none";

            const float rms[2] = {st.rms_l.load(), st.rms_r.load()};
            const float peak[2] = {st.peak_l.load(), st.peak_r.load()};
            for (int ch = 0; ch < 2; ++ch) {
                const int r = row + ch;
                mvaddstr(r, 0, ch == 0 ? "L " : "R ");
                const int color = zone_color(level_zone(peak[ch]));
                color_on(color);
                addstr(level_bar(rms[ch], peak[ch], bar_width).c_str()); // ちょうど bar_width セル
                color_off(color);
                std::ostringstream db;
                db << " pk " << std::setw(7) << format_db(peak[ch]); // 最長 7 文字に揃えて桁を動かさない
                addstr(db.str().c_str());

                // クリップ率は L / R 合算の値なので、R の行にだけ出す。
                if (ch == 1) {
                    if (clips > 0.0f) color_on(COLOR_ALERT, A_BOLD);
                    addstr(clip_text.str().c_str());
                    if (clips > 0.0f) color_off(COLOR_ALERT, A_BOLD);
                }
            }
        }

        void draw_latency(const SharedState& st, const RelayConfig& cfg, int row, int cols) {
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
            draw_text(row, 0, cols, line.str());
        }

        // d で開く詳細。普段は要らないが、調べるときに要る値をまとめる。
        std::vector<std::string> details_lines(const SharedState& st, const RelayConfig& cfg) {
            std::vector<std::string> lines;
            lines.push_back("Source  " + st.source_name + (st.source_is_monitor ? "  [monitor]" : "  [input]"));
            if (st.relay_enabled) {
                lines.push_back("Sink    " + (st.sink_name.empty() ? std::string("(default sink)") : st.sink_name));
            }

            std::ostringstream stream;
            stream << "Stream  chunk " << cfg.chunk_ms << "ms | frames " << st.frames_captured.load()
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

        void draw_braille(const ScreenLayout& l, const WaveformRenderBuffer& render) {
            for (int i = 0; i < static_cast<int>(render.lines.size()) && i < l.view_body_rows; ++i) {
                mvaddstr(l.view_body_row + i, 0, render.lines[static_cast<std::size_t>(i)].c_str());
            }
        }

        // 描くもののピークから、今回使う拡大率を決める(auto ならここで 1 フレーム進める)。
        float applied_gain(ViewState& vs, float peak, float dt_seconds) {
            if (!display_gain_is_auto(vs.gain_level)) return display_gain_fixed(vs.gain_level);
            vs.auto_gain = auto_gain_step(vs.auto_gain, peak, dt_seconds);
            return vs.auto_gain;
        }

        void draw_waveform(ViewState& vs, const ScreenLayout& l, int cols, ViewBuffers& buf, float dt) {
            const float gain = applied_gain(vs, wave_peak(buf.wave), dt);
            draw_rule(l.view_title_row, cols,
                      std::string("waveform (mono) [") + waveform_style_name(vs.style) + "] ["
                      + display_gain_label(vs.gain_level, gain) + "]"
                      + (vs.frozen ? " [frozen]" : ""));
            render_braille_waveform(buf.wave, std::max(1, cols - 1), l.view_body_rows, vs.style, buf.render, gain);
            draw_braille(l, buf.render);
        }

        void draw_scope(ViewState& vs, const ScreenLayout& l, int cols, ViewBuffers& buf, float dt) {
            const int width = std::max(1, cols - 1);
            const int ms = SCOPE_TIMEBASES_MS[vs.scope_timebase];
            const auto window = static_cast<std::size_t>(frames_per_ms_span(ms));
            // 点字 1 セルは横 2 ドットなので、ドット列と同じ数に畳めば 1 列 = 1 バケットになる。
            const ScopeTrigger trig = make_scope_buckets(buf.samples, window,
                                                         static_cast<std::size_t>(width) * 2, buf.scope);

            const float gain = applied_gain(vs, wave_peak(buf.scope), dt);

            std::ostringstream title;
            title << "scope (mono) " << ms << "ms [" << waveform_style_name(vs.style) << "] ["
                  << display_gain_label(vs.gain_level, gain) << "]";
            if (!trig.triggered) title << " [no trigger]";
            if (vs.frozen) title << " [frozen]";
            draw_rule(l.view_title_row, cols, title.str());

            render_braille_waveform(buf.scope, width, l.view_body_rows, vs.style, buf.render, gain);
            draw_braille(l, buf.render);
        }

        void draw_lissajous(ViewState& vs, const ScreenLayout& l, int cols, ViewBuffers& buf, float dt) {
            const float gain = applied_gain(vs, lissajous_peak(buf.samples, vs.lissajous), dt);
            draw_rule(l.view_title_row, cols,
                      std::string("lissajous [") + lissajous_mode_label(vs.lissajous) + "] ["
                      + display_gain_label(vs.gain_level, gain) + "]"
                      + (vs.frozen ? " [frozen]" : ""));
            render_braille_lissajous(buf.samples, std::max(1, cols - 1), l.view_body_rows, vs.lissajous, gain, buf.render);
            draw_braille(l, buf.render);
        }

        void draw_spectrum(ViewState& vs, const ScreenLayout& l, int cols, ViewBuffers& buf, float dt) {
            const int width = std::max(1, cols - 1);
            // 高さに余裕があれば最下行を周波数の目盛りにする。
            const bool axis = l.view_body_rows >= 4;
            const int plot_rows = axis ? l.view_body_rows - 1 : l.view_body_rows;

            buf.analyzer.analyze(buf.samples, buf.bins);
            spectrum_columns(buf.bins, width * 2, buf.columns);
            // 止めている間は落とさない(止めた時点の表示を保つ)。
            hold_spectrum(buf.held_db, buf.columns, vs.frozen ? 0.0f : dt);

            float peak = 0.0f;
            for (float a : buf.columns) peak = std::max(peak, a);
            const float gain = applied_gain(vs, peak, dt);

            draw_rule(l.view_title_row, cols,
                      std::string("spectrum (mono) [") + spectrum_style_name(vs.spectrum) + "] ["
                      + display_gain_label(vs.gain_level, gain) + "]"
                      + (vs.frozen ? " [frozen]" : ""));
            render_braille_spectrum(buf.held_db, width, plot_rows, vs.spectrum, gain, buf.render);
            draw_braille(l, buf.render);
            if (axis) {
                color_on(COLOR_INFO);
                mvaddstr(l.view_body_row + plot_rows, 0, spectrum_axis(width).c_str());
                color_off(COLOR_INFO);
            }
        }

        void draw_view(ViewState& vs, const ScreenLayout& l, int cols, ViewBuffers& buf, float dt) {
            switch (vs.view) {
            case ViewKind::Waveform: draw_waveform(vs, l, cols, buf, dt); return;
            case ViewKind::Scope: draw_scope(vs, l, cols, buf, dt); return;
            case ViewKind::Lissajous: draw_lissajous(vs, l, cols, buf, dt); return;
            case ViewKind::Spectrum: draw_spectrum(vs, l, cols, buf, dt); return;
            case ViewKind::Hidden: break;
            }
            draw_rule(l.view_title_row, cols, "view hidden (v to cycle)");
        }

        // キー一覧。主表示によって効くキーが違うので、毎回組み立てる。
        std::string footer_text(const SharedState& st, const ViewState& vs) {
            std::string s = "q quit  ";
            if (st.relay_enabled) s += "+/- volume  m mute  ";
            s += "v view  ";
            if (vs.view != ViewKind::Hidden) s += "s style  { } gain  ";
            if (vs.view == ViewKind::Scope) s += "[ ] time  ";
            s += "p freeze  d details";
            return s;
        }

    } // namespace

    void run_tui(SharedState& st, const RelayConfig& cfg, const TuiSettings& initial) {
        init_screen();

        ViewState vs;
        vs.view = initial.view;
        vs.style = initial.waveform_style;
        vs.details = initial.details;

        ViewBuffers view_buffers;
        bool was_frozen = false;
        auto last_frame = std::chrono::steady_clock::now();

        while (st.is_running()) {
            handle_keys(st, vs);

            const auto now = std::chrono::steady_clock::now();
            const float dt = std::chrono::duration<float>(now - last_frame).count();
            last_frame = now;

            // 止めている間は写し直さない(手元のデータで描き直す)。
            if (vs.frozen && !was_frozen) take_all_snapshots(st, view_buffers);
            else if (!vs.frozen) take_snapshot(st, vs.view, view_buffers);
            was_frozen = vs.frozen;

            erase();

            int rows = 0, cols = 0;
            getmaxyx(stdscr, rows, cols);

            const auto err = st.errors.snapshot();
            const std::vector<std::string> details = vs.details ? details_lines(st, cfg) : std::vector<std::string>{};

            LayoutRequest req;
            req.rows = rows;
            req.cols = cols;
            req.error_line = err.count > 0;
            req.latency_line = st.relay_enabled;
            req.details_lines = static_cast<int>(details.size());
            const ScreenLayout l = layout_screen(req);

            if (!l.fits) {
                mvaddstr(0, 0, "Terminal too small.");
                refresh();
                std::this_thread::sleep_for(std::chrono::milliseconds(80));
                continue;
            }

            draw_header(st, vs, l.header_row, cols);
            if (l.error_row >= 0) draw_error(err, l.error_row, cols);
            draw_meters(st, l.meter_row, cols);
            if (l.latency_row >= 0) draw_latency(st, cfg, l.latency_row, cols);
            for (int i = 0; i < l.details_rows; ++i) {
                draw_text(l.details_row + i, 0, cols, details[static_cast<std::size_t>(i)]);
            }
            draw_view(vs, l, cols, view_buffers, dt);
            draw_text(l.footer_row, 0, cols, footer_text(st, vs));

            refresh();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        endwin();
    }

} // namespace acr
