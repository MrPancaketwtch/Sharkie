#pragma once
#include <Arduino.h>

// Drehencoder + Tasten -> Ereignisse
namespace Input {

enum class Event { None, Left, Right, Click, LongPress, Back };

void begin();
Event poll();   // liefert pro Aufruf höchstens ein Ereignis

}  // namespace Input
