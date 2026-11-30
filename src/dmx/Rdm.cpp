#include "Rdm.h"
#include <esp_dmx.h>
#include <rdm/controller.h>
#include <rdm/controller/include/utils.h>
#include <rdm/controller/include/discovery.h>
#include <rdm/controller/include/device_control.h>
#include <rdm/controller/include/dmx_setup.h>
#include <rdm/controller/include/product_info.h>
#include "DmxPort.h"
#include "Router.h"

namespace Rdm {
namespace {

enum class Op : uint8_t { Discover, Identify, SetAddress };

struct Job {
    Op op;
    uint8_t index;
    uint16_t value;
};

Device devices[MAX_DEVICES];
uint8_t nDevices = 0;
State st = State::Idle;
char msg[48] = "";
volatile bool running = false;
Job job;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

void setMsg(State s, const char* text) {
    portENTER_CRITICAL(&lock);
    st = s;
    strncpy(msg, text, sizeof(msg) - 1);
    msg[sizeof(msg) - 1] = 0;
    portEXIT_CRITICAL(&lock);
}

rdm_uid_t uidOf(const Device& d) {
    rdm_uid_t u;
    u.man_id = d.manId;
    u.dev_id = d.devId;
    return u;
}

void readLabel(dmx_port_t port, const rdm_uid_t* uid, rdm_pid_t pid, char* out, size_t size) {
    rdm_ack_t ack;
    const rdm_request_t req = {.dest_uid = uid, .sub_device = RDM_SUB_DEVICE_ROOT,
                               .cc = RDM_CC_GET_COMMAND, .pid = pid};
    char buf[33] = "";
    if (rdm_send_request(port, &req, "a$", buf, sizeof(buf), &ack) && ack.type == RDM_RESPONSE_TYPE_ACK) {
        buf[32] = 0;
        strncpy(out, buf, size - 1);
        out[size - 1] = 0;
    }
}

void readDevice(dmx_port_t port, Device& d) {
    rdm_uid_t uid = uidOf(d);
    rdm_ack_t ack;
    rdm_device_info_t info;
    if (rdm_send_get_device_info(port, &uid, RDM_SUB_DEVICE_ROOT, &info, &ack) &&
        ack.type == RDM_RESPONSE_TYPE_ACK) {
        d.infoOk = true;
        d.modelId = info.model_id;
        d.footprint = info.footprint;
        d.address = info.dmx_start_address;
        d.personality = info.personality.current;
        d.personalities = info.personality.count;
    }
    readLabel(port, &uid, RDM_PID_DEVICE_LABEL, d.label, sizeof(d.label));
    readLabel(port, &uid, RDM_PID_MANUFACTURER_LABEL, d.manufacturer, sizeof(d.manufacturer));
    readLabel(port, &uid, RDM_PID_DEVICE_MODEL_DESCRIPTION, d.model, sizeof(d.model));
}

void doDiscover(dmx_port_t port) {
    setMsg(State::Busy, "suche Geraete ...");
    static rdm_uid_t uids[MAX_DEVICES];
    int found = rdm_discover_devices_simple(port, uids, MAX_DEVICES);
    if (found < 0) found = 0;
    if (found > MAX_DEVICES) found = MAX_DEVICES;

    static Device fresh[MAX_DEVICES];
    for (int i = 0; i < found; i++) {
        fresh[i] = Device{};
        fresh[i].manId = uids[i].man_id;
        fresh[i].devId = uids[i].dev_id;
        char text[48];
        snprintf(text, sizeof(text), "lese Geraet %d/%d ...", i + 1, found);
        setMsg(State::Busy, text);
        readDevice(port, fresh[i]);
    }
    portENTER_CRITICAL(&lock);
    memcpy(devices, fresh, sizeof(Device) * found);
    nDevices = found;
    portEXIT_CRITICAL(&lock);

    char text[48];
    snprintf(text, sizeof(text), found ? "%d Geraet(e) gefunden" : "keine RDM-Geraete gefunden", found);
    setMsg(State::Done, text);
}

void doIdentify(dmx_port_t port, uint8_t index, bool on) {
    if (index >= nDevices) return;
    rdm_uid_t uid = uidOf(devices[index]);
    rdm_ack_t ack;
    bool ok = rdm_send_set_identify_device(port, &uid, RDM_SUB_DEVICE_ROOT, on ? 1 : 0, &ack);
    if (ok) {
        portENTER_CRITICAL(&lock);
        devices[index].identify = on;
        portEXIT_CRITICAL(&lock);
    }
    setMsg(ok ? State::Done : State::Error, ok ? (on ? "Identify an" : "Identify aus") : "Geraet antwortet nicht");
}

void doSetAddress(dmx_port_t port, uint8_t index, uint16_t address) {
    if (index >= nDevices) return;
    rdm_uid_t uid = uidOf(devices[index]);
    rdm_ack_t ack;
    bool ok = rdm_send_set_dmx_start_address(port, &uid, RDM_SUB_DEVICE_ROOT, address, &ack);
    uint16_t now = 0;
    // zur Kontrolle zurücklesen
    if (ok && rdm_send_get_dmx_start_address(port, &uid, RDM_SUB_DEVICE_ROOT, &now, &ack) &&
        ack.type == RDM_RESPONSE_TYPE_ACK) {
        portENTER_CRITICAL(&lock);
        devices[index].address = now;
        portEXIT_CRITICAL(&lock);
    }
    char text[48];
    if (ok) snprintf(text, sizeof(text), "Adresse jetzt %u", now ? now : address);
    else snprintf(text, sizeof(text), "Adresse nicht gesetzt (NACK)");
    setMsg(ok ? State::Done : State::Error, text);
}

void task(void*) {
    dmx_port_t port = Dmx::port();
    switch (job.op) {
        case Op::Discover:   doDiscover(port); break;
        case Op::Identify:   doIdentify(port, job.index, job.value); break;
        case Op::SetAddress: doSetAddress(port, job.index, job.value); break;
    }
    Dmx::pause(false);
    running = false;
    vTaskDelete(nullptr);
}

void startJob(Op op, uint8_t index = 0, uint16_t value = 0) {
    if (running) return;
    job = {op, index, value};
    running = true;
    // RDM braucht den Port für sich: Senden stoppen, normalen DMX-Betrieb pausieren
    Router::stop();
    Dmx::pause(true);
    if (xTaskCreatePinnedToCore(task, "rdm", 6144, nullptr, 2, nullptr, 1) != pdPASS) {
        Dmx::pause(false);
        running = false;
    }
}
}  // namespace

void discover() { startJob(Op::Discover); }
void identify(uint8_t index, bool on) { startJob(Op::Identify, index, on); }
void setAddress(uint8_t index, uint16_t address) { startJob(Op::SetAddress, index, address); }

bool busy() { return running; }

State state() {
    portENTER_CRITICAL(&lock);
    State s = st;
    portEXIT_CRITICAL(&lock);
    return s;
}

String message() {
    portENTER_CRITICAL(&lock);
    String m = msg;
    portEXIT_CRITICAL(&lock);
    return m;
}

uint8_t count() { return nDevices; }

Device device(uint8_t index) {
    portENTER_CRITICAL(&lock);
    Device d = index < nDevices ? devices[index] : Device{};
    portEXIT_CRITICAL(&lock);
    return d;
}

String uidText(const Device& d) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%04X:%08lX", d.manId, (unsigned long)d.devId);
    return String(buf);
}

}  // namespace Rdm
