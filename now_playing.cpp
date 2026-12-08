#include "now_playing.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

namespace playing {
using namespace winrt::Windows::Media::Control;
using Manager = GlobalSystemMediaTransportControlsSessionManager;
using Session = GlobalSystemMediaTransportControlsSession;
namespace {
std::mutex titleMutex;
std::wstring published;

// Read status only for nonselected players. Never inspect their titles.
Session select(Manager const& manager) {
    auto active = [](Session const& s) {
        return s && s.GetPlaybackInfo().PlaybackStatus() ==
            GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
    };
    if (auto current = manager.GetCurrentSession(); active(current)) return current;
    Session candidate{nullptr};
    unsigned count = 0;
    for (auto const& session : manager.GetSessions()) {
        if (active(session)) { candidate = session; ++count; }
    }
    return useCandidate(false, count) ? candidate : Session{nullptr};
}

// Watch the request interval for item or playback changes. Handlers own their
// counter so even a queued notification remains safe after revocation.
std::wstring sample(Manager const& manager) {
    auto session = select(manager);
    if (!session) return {};
    auto revision = std::make_shared<std::atomic_uint64_t>(0);
    auto changed = [revision](auto const&, auto const&) { ++*revision; };
    auto media = session.MediaPropertiesChanged(winrt::auto_revoke, changed);
    auto status = session.PlaybackInfoChanged(winrt::auto_revoke, changed);
    auto current = manager.CurrentSessionChanged(winrt::auto_revoke, changed);
    auto before = revision->load();
    auto properties = session.TryGetMediaPropertiesAsync().get();
    if (!properties) return {};
    auto title = properties.Title();
    bool matches = select(manager) == session;
    return displayTitle(std::wstring(title), matches, before, revision->load());
}
}
// UI takes a snapshot under a short lock. No Windows calls occur under it.
std::wstring latest() {
    std::lock_guard guard(titleMutex);
    return published;
}

// A dedicated MTA serializes reads. Poll once a second even for players that
// omit notifications; recreate the manager on a broker error.
void monitor(std::stop_token stop) {
    using namespace std::chrono_literals;
    try {
        winrt::init_apartment();
        {
            Manager manager{nullptr};
            while (!stop.stop_requested()) {
                std::wstring next;
                try {
                    if (!manager) manager = Manager::RequestAsync().get();
                    if (manager) next = sample(manager);
                } catch (winrt::hresult_error const&) { manager = nullptr; }
                { std::lock_guard guard(titleMutex); published = std::move(next); }
                for (int i = 0; i < 10 && !stop.stop_requested(); ++i)
                    std::this_thread::sleep_for(100ms);
            }
        }
        winrt::uninit_apartment();
    } catch (winrt::hresult_error const&) { /* Optional desktop metadata. */ }
}
}
