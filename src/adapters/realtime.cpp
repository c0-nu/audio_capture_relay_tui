#include "adapters/realtime.h"

#if defined(ACR_HAVE_DBUS) && defined(__linux__)

#include <dbus/dbus.h>

#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>

namespace acr {

    namespace {

        // PipeWire のデータスレッド(rtkit 経由で 20)より下げる。音を出す本体を邪魔しないため。
        constexpr dbus_uint32_t PRIORITY = 10;

        // rtkit が受け付ける条件: 休まず走り続けてよい時間の上限(RLIMIT_RTTIME)が 200ms 以下。
        // 超えるとカーネルがプロセスを止めるが、どのスレッドも 1 チャンクごとに必ず待つので届かない。
        constexpr rlim_t RTTIME_LIMIT_USEC = 200000;

        constexpr int CALL_TIMEOUT_MS = 1000;

        // libpulse の threaded mainloop が付けるスレッド名(カーネルが 15 文字までに切る)。
        constexpr const char* PULSE_THREAD_NAME = "threaded-ml";

        bool limit_rttime() {
            rlimit lim{};
            if (getrlimit(RLIMIT_RTTIME, &lim) != 0) return false;
            if (lim.rlim_max <= RTTIME_LIMIT_USEC) return true; // すでに十分低い(無制限は最大値)
            lim.rlim_cur = lim.rlim_max = RTTIME_LIMIT_USEC;
            return setrlimit(RLIMIT_RTTIME, &lim) == 0;
        }

        bool is_realtime(pid_t tid) {
            const int policy = sched_getscheduler(tid);
            return policy >= 0 && (policy & ~SCHED_RESET_ON_FORK) != SCHED_OTHER;
        }

        bool call_rtkit(DBusConnection* bus, pid_t tid) {
            DBusMessage* msg = dbus_message_new_method_call(
                "org.freedesktop.RealtimeKit1", "/org/freedesktop/RealtimeKit1",
                "org.freedesktop.RealtimeKit1", "MakeThreadRealtime");
            if (!msg) return false;

            const dbus_uint64_t thread = static_cast<dbus_uint64_t>(tid);
            const dbus_uint32_t priority = PRIORITY;
            DBusMessage* reply = nullptr;
            if (dbus_message_append_args(msg, DBUS_TYPE_UINT64, &thread,
                                         DBUS_TYPE_UINT32, &priority, DBUS_TYPE_INVALID)) {
                reply = dbus_connection_send_with_reply_and_block(bus, msg, CALL_TIMEOUT_MS, nullptr);
            }
            dbus_message_unref(msg);
            if (!reply) return false;
            dbus_message_unref(reply);
            return true;
        }

        void promote(SharedState& st, pid_t tid) {
            // capture と playback は同時に起動し、互いの通信スレッドも見つける。確認から依頼までを
            // 一続きにしないと、同じスレッドを二重に頼んで二重に数える。起動時だけなので待たせてよい。
            static std::mutex mutex;
            const std::lock_guard lock(mutex);
            if (is_realtime(tid) || !limit_rttime()) return;

            dbus_threads_init_default();
            DBusConnection* bus = dbus_bus_get_private(DBUS_BUS_SYSTEM, nullptr);
            if (!bus) return;
            dbus_connection_set_exit_on_disconnect(bus, FALSE);
            if (call_rtkit(bus, tid)) st.realtime_threads.fetch_add(1);
            dbus_connection_close(bus);
            dbus_connection_unref(bus);
        }

    } // namespace

    void promote_current_thread(SharedState& st) {
        promote(st, static_cast<pid_t>(syscall(SYS_gettid)));
    }

    void promote_pulse_threads(SharedState& st) {
        std::error_code ec;
        std::filesystem::directory_iterator it("/proc/self/task", ec);
        for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
            std::ifstream comm(it->path() / "comm");
            std::string name;
            if (!std::getline(comm, name) || name != PULSE_THREAD_NAME) continue;

            const std::string id = it->path().filename().string();
            pid_t tid = 0;
            if (std::from_chars(id.data(), id.data() + id.size(), tid).ec == std::errc{}) promote(st, tid);
        }
    }

} // namespace acr

#else

namespace acr {

    void promote_current_thread(SharedState&) {}
    void promote_pulse_threads(SharedState&) {}

} // namespace acr

#endif
