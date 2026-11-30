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

void setup() {
    Serial.begin(115200);
    Serial.printf("\n%s v%s startet\n", SHARKIE_NAME, SHARKIE_VERSION);

    Ui::begin();
    Input::begin();
    Dmx::begin();
    Network::begin();
    ArtNet::begin();
    Sacn::begin();
}

void loop() {
    Dmx::update();
    ArtNet::update();
    Sacn::update();
    Router::update();
    Ui::handle(Input::poll());
    Ui::update();
}
