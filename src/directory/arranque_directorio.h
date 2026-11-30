#pragma once

#include "common/textos.h"
#include "directory/directorio.h"
#include "directory/opciones_directorio.h"
#include "server/registro.h"

#include <windows.h>

#include <string>

namespace ventrik::directorio {
int arrancar(Directorio& el_directorio, const OpcionesDirectorio& opciones, const std::wstring& carpeta, HANDLE evento,
             Idioma idioma, const servidor::Registro::Escribir& escribir);
}
