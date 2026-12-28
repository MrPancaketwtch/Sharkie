#pragma once
#include <Arduino.h>
#include "Input.h"

class TFT_eSprite;

// Bildschirmtastatur: Ziffernblock (IP-Adressen) oder Text (QWERTZ, z. B. WLAN).
// Bedienung per Touch (Taste antippen) oder Drehknopf (drehen = Taste wählen,
// drücken = Taste auslösen, BUT1 / lang drücken = abbrechen).
namespace Keyboard {

enum class Layout : uint8_t { Numeric, Text };
enum class Result : uint8_t { None, Done, Cancel };

void open(Layout layout, const String& title, const String& value, uint8_t maxLen);
void close();
bool active();
const String& value();
void setError(const String& msg);   // ersetzt den Titel bis zur nächsten Taste

void draw(TFT_eSprite& f, int top);
Result tap(int16_t x, int16_t y);
Result input(Input::Event e);

}  // namespace Keyboard
