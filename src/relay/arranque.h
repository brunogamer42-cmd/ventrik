#pragma once

#include "relay/relay.h"

#include <windows.h>

#include <string>

namespace ventrik::relay {

int arrancar(Relay& el_relay, const OpcionesRelay& opciones, const std::wstring& carpeta, HANDLE evento,
             Idioma idioma, const servidor::Registro::Escribir& escribir);

}
