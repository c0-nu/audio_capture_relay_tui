#pragma once

#include "domain/audio_format.h"
#include "domain/braille_canvas.h"
#include "domain/sample_history.h"

#include <complex>
#include <cstddef>
#include <string>
#include <vector>

namespace acr {

    // FFT の点数(約 85ms、分解能は約 11.7Hz)。2 の冪であること。
    constexpr std::size_t SPECTRUM_FFT_SIZE = 4096;
    static_assert((SPECTRUM_FFT_SIZE & (SPECTRUM_FFT_SIZE - 1)) == 0, "FFT size must be a power of two");
    static_assert(SPECTRUM_FFT_SIZE <= SAMPLE_HISTORY_FRAMES, "SampleHistory is too short for the spectrum");

    constexpr float SPECTRUM_MIN_HZ = 20.0f;
    constexpr float SPECTRUM_MAX_HZ = 20000.0f;
    constexpr float SPECTRUM_FLOOR_DB = -90.0f; // 画面の下端
    // 表示を下げる速さ(dB / 秒)。上げるのは即座。毎フレームそのまま出すと、ちらついて読めない。
    constexpr float SPECTRUM_FALL_DB_PER_SEC = 30.0f;

    enum class SpectrumStyle {
        Bars, // 下から塗る
        Line, // 外形だけを線で繋ぐ
    };

    const char* spectrum_style_name(SpectrumStyle style);

    // 基数 2 の FFT(その場で書き換え)。a.size() は 2 の冪であること。
    void fft_inplace(std::vector<std::complex<float>>& a);

    // 窓関数と作業領域を持ち回す解析器。表示フレームごとに確保しないよう、表示スレッドが 1 つ持つ。
    class SpectrumAnalyzer {
    public:
        SpectrumAnalyzer();

        // frames(古い順)の末尾 SPECTRUM_FFT_SIZE 個のモノラルミックスに Hann 窓を掛けて FFT し、
        // ビンごとの振幅を amplitudes へ書く(0..N/2 の N/2+1 個)。
        // 振幅はフルスケールの正弦波が 1(= 0dBFS)になるよう正規化してある。
        // 足りないときは前を 0 で埋める。
        void analyze(const std::vector<StereoFrame>& frames, std::vector<float>& amplitudes);

    private:
        std::vector<float> window_;
        std::vector<std::complex<float>> work_;
    };

    // 周波数 -> 横位置(0..columns-1 の実数、対数軸)。目盛りと列の割り当てで共有する。
    float spectrum_x_of_hz(float hz, int columns);

    // ビンの振幅を、対数軸で columns 本の列に割り当てる(列ごとに範囲内の最大を取る)。
    // 低域では 1 列がビンの間に落ちるので、そのときは隣のビンから補間する。
    void spectrum_columns(const std::vector<float>& amplitudes, int columns, std::vector<float>& out);

    // 列ごとの振幅を dB にして held_db へ反映する。上がるときは即座、下がるときは
    // SPECTRUM_FALL_DB_PER_SEC までの速さで落とす。列数が変わったら作り直す。
    void hold_spectrum(std::vector<float>& held_db, const std::vector<float>& column_amplitudes, float dt_seconds);

    // held_db(ドット列ごと、cols*2 本)を cols x rows セルに描く。
    // gain は表示だけの拡大率(dB に足す)。上端は 0dBFS、下端は SPECTRUM_FLOOR_DB。
    void render_braille_spectrum(const std::vector<float>& held_db,
                                 int cols,
                                 int rows,
                                 SpectrumStyle style,
                                 float gain,
                                 BrailleBuffer& out);

    // 周波数の目盛り行(ASCII、ちょうど cols 文字)。50 / 100 / 200 / 500 / 1k ... を、
    // 重ならない範囲で目盛りの位置から左寄せで置く。
    std::string spectrum_axis(int cols);

} // namespace acr
