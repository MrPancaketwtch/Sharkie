#include "Ping.h"
#include <ping/ping_sock.h>
#include <lwip/ip_addr.h>

namespace Ping {
namespace {
esp_ping_handle_t session = nullptr;
Stats st;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// Callbacks laufen im Ping-Task von lwIP
void onSuccess(esp_ping_handle_t h, void*) {
    uint32_t elapsed = 0;
    uint8_t ttl = 0;
    esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &elapsed, sizeof(elapsed));
    esp_ping_get_profile(h, ESP_PING_PROF_TTL, &ttl, sizeof(ttl));
    portENTER_CRITICAL(&lock);
    st.sent++;
    st.received++;
    st.lastOk = true;
    st.lastMs = elapsed;
    st.ttl = ttl;
    if (st.received == 1 || elapsed < st.minMs) st.minMs = elapsed;
    if (elapsed > st.maxMs) st.maxMs = elapsed;
    st.sumMs += elapsed;
    portEXIT_CRITICAL(&lock);
}

void onTimeout(esp_ping_handle_t, void*) {
    portENTER_CRITICAL(&lock);
    st.sent++;
    st.lastOk = false;
    portEXIT_CRITICAL(&lock);
}
}  // namespace

void start(const IPAddress& target) {
    stop();
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    IP_ADDR4(&cfg.target_addr, target[0], target[1], target[2], target[3]);
    cfg.count = ESP_PING_COUNT_INFINITE;
    cfg.interval_ms = 1000;
    cfg.timeout_ms = 1000;
    esp_ping_callbacks_t cbs = {};
    cbs.on_ping_success = onSuccess;
    cbs.on_ping_timeout = onTimeout;
    portENTER_CRITICAL(&lock);
    st = Stats{};
    st.target = target;
    portEXIT_CRITICAL(&lock);
    if (esp_ping_new_session(&cfg, &cbs, &session) == ESP_OK && esp_ping_start(session) == ESP_OK) {
        portENTER_CRITICAL(&lock);
        st.running = true;
        portEXIT_CRITICAL(&lock);
    }
}

void stop() {
    if (!session) return;
    esp_ping_stop(session);
    esp_ping_delete_session(session);
    session = nullptr;
    portENTER_CRITICAL(&lock);
    st.running = false;
    portEXIT_CRITICAL(&lock);
}

Stats stats() {
    portENTER_CRITICAL(&lock);
    Stats copy = st;
    portEXIT_CRITICAL(&lock);
    return copy;
}

}  // namespace Ping
