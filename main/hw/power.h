#pragma once

// Schaltet die Platine aus. Kehrt nicht zurück; mit USB-Versorgung startet das Gerät neu.
[[noreturn]] void power_off();
