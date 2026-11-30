#pragma once
#include "Input.h"

// Bildschirmseiten und Navigation.
//  Drehen        = Seite wechseln
//  Drücken       = Seite bedienen (Bearbeiten-Modus)
//  BUT1 (Zurück) = Bearbeiten verlassen
namespace Ui {

void begin();
void handle(Input::Event e);
void update();   // zeichnet höchstens alle UI_REFRESH_MS

}  // namespace Ui
