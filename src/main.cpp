// Sharkie – DMX-/Netzwerk-Tester
// Hauptschleife: alle Module kooperativ nacheinander aufrufen, nichts blockiert.

#include <Arduino.h>
#include "config.h"
#include "Router.h"
#include "net/Network.h"
#include "net/ArtNet.h"
#include "net/Sacn.h"
#include "dmx/DmxPort.h"
#include "ui/Input.h"
#include "ui/Ui.h"
#include "sys/Settings.h"
#include "sys/Updater.h"
#include "sys/WebUi.h"
#include "sys/Power.h"
#include "sys/Ble.h"

void setup() {
    Serial.begin(115200);
    Serial.printf("\n%s v%s startet\n", SHARKIE_NAME, SHARKIE_VERSION);

    Settings::begin();
    Power::begin();
    Ui::begin();
    Input::begin();
    Dmx::begin();
    Network::begin();
    ArtNet::begin();
    Sacn::begin();
    WebUi::begin();
    Updater::begin();
}

void loop() {
    Network::update();
    Dmx::update();
    ArtNet::update();
    Sacn::update();
    Router::update();
    WebUi::update();
    Updater::update();
    Power::update();
    Ble::update();
    Ui::handle(Input::poll());
    Ui::update();
}
