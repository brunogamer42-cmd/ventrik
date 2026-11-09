#pragma once

#include <string>
#include <string_view>

namespace ventrik {

constexpr wchar_t kOpcionSinAdministrador[] = L"--sin-administrador";

bool es_administrador();

enum class Reapertura { no_hace_falta, reabierto, fallo };

Reapertura volver_a_abrir_sin_administrador(const wchar_t* linea_de_comandos, unsigned long& salida);

std::wstring linea_sin_administrador(std::wstring_view linea_de_comandos);

}
