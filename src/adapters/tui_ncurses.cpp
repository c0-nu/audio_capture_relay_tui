#include "adapters/tui_ncurses.h"

#include "domain/meter_display.h"
#include "domain/screen_layout.h"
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
            bool show_view = true;
            WaveformStyle style = WaveformStyle::Envelope;
            bool details = false;
            bool frozen = false; // 主表示の更新を止めて眺める。音とメーターは止めない
        };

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
                    // 主表示はいまは波形だけなので、出す / 隠すの 2 択。ビジュアライザが増えたらここで巡回させる。
                    vs.show_view = !vs.show_view;
                } else if (ch == 's' || ch == 'S') {
                    vs.style = vs.style == WaveformStyle::Envelope ? WaveformStyle::Line : WaveformStyle::Envelope;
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

        void draw_view(SharedState& st,
                       const ViewState& vs,
                       const ScreenLayout& l,
                       int cols,
                       std::vector<WaveBucket>& buckets,
                       WaveformRenderBuffer& render_buffer) {
            if (!vs.show_view) {
                draw_rule(l.view_title_row, cols, "view hidden (v to show)");
                return;
            }

            draw_rule(l.view_title_row, cols,
                      std::string("waveform (mono) [") + waveform_style_name(vs.style) + "]"
                      + (vs.frozen ? " [frozen]" : ""));

            // 止めている間は履歴を取り直さない。描き方の切り替えや端末のリサイズは、
            // 手元に残っているバケットで描き直せる。
            if (!vs.frozen) st.wave.snapshot(buckets);

            render_braille_waveform(buckets, std::max(1, cols - 1), l.view_body_rows, vs.style, render_buffer);
            for (int i = 0; i < static_cast<int>(render_buffer.lines.size()) && i < l.view_body_rows; ++i) {
                mvaddstr(l.view_body_row + i, 0, render_buffer.lines[static_cast<std::size_t>(i)].c_str());
            }
        }

    } // namespace

    void run_tui(SharedState& st, const RelayConfig& cfg, const TuiSettings& initial) {
        init_screen();

        ViewState vs;
        vs.show_view = initial.show_view;
        vs.style = initial.waveform_style;
        vs.details = initial.details;

        // 20fps の描画ループでヒープ確保を繰り返さないよう、呼び出し間で保持する。
        std::vector<WaveBucket> wave_buckets;
        WaveformRenderBuffer wave_render_buffer;

        const char* footer = st.relay_enabled
                             ? "q quit  +/- volume  m mute  v view  s style  p freeze  d details"
                             : "q quit  v view  s style  p freeze  d details";

        while (st.is_running()) {
            handle_keys(st, vs);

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
            draw_view(st, vs, l, cols, wave_buckets, wave_render_buffer);
            draw_text(l.footer_row, 0, cols, footer);

            refresh();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        endwin();
    }

} // namespace acr
