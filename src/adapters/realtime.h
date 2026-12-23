#pragma once

#include "domain/shared_state.h"

namespace acr {

    // 呼んだスレッドをリアルタイム優先度にするよう rtkit へ頼む。
    // 失敗しても音は出せるので止めない。通った本数は st.realtime_threads で見える。
    void promote_current_thread(SharedState& st);

    // libpulse がこのプロセスの中に作った通信スレッドも同じように頼む。
    // pa_simple はサーバとの送受信をこのスレッドで行うので、ここが普通の優先度のままだと
    // capture / playback だけ上げても負荷中に待たされる。pa_simple_new の後に呼ぶこと。
    void promote_pulse_threads(SharedState& st);

} // namespace acr
