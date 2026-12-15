#pragma once
#include "Input.h"

// Bildschirmseiten und Navigation.
//  Drehen        = Seite wechseln
//  Drücken       = Seite bedienen (Bearbeiten-Modus)
//  BUT1 (Zurück) = Bearbeiten verlassen
//  Lang drücken  = beim Bearbeiten: zurück wie BUT1, sonst je nach Seite
// Touch (nach Kalibrierung):
//  Wischen       = Seite wechseln
//  Antippen      = wie Drücken (Zeilen in Menüs direkt antippen)
//  Halten        = wie langes Drücken
//  Ziehen        = wie Drehen (im Bearbeiten-Modus)
//  Kopfzeile     = Zurück
namespace Ui {

void begin();
void handle(Input::Event e);
void update();   // zeichnet höchstens alle UI_REFRESH_MS

}  // namespace Ui
