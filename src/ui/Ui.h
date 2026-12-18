#pragma once
#include "Input.h"

// Bildschirmseiten und Navigation.
//  Hauptmenü     = alle Seiten untereinander (System ganz unten)
//                  Drehen = Punkt wählen, Drücken = Seite öffnen
//  Drücken       = Seite bedienen (Bearbeiten-Modus)
//  BUT1 (Zurück) = Bearbeiten verlassen, sonst zurück ins Menü
//  Lang drücken  = zurück (RDM: neu suchen, Senden: Ziel wechseln)
// Touch (nach Kalibrierung):
//  Wischen       = im Menü blättern
//  Antippen      = wie Drücken (Menüpunkte und Zeilen direkt antippen)
//  Halten        = wie langes Drücken
//  Ziehen        = wie Drehen (im Bearbeiten-Modus)
//  Kopfzeile     = Zurück
namespace Ui {

void begin();
void handle(Input::Event e);
void update();   // zeichnet höchstens alle UI_REFRESH_MS

}  // namespace Ui
