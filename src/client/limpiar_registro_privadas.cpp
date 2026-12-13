#include "client/reportes.h"
#include "common/utf.h"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace ventrik::cliente {

namespace {

struct Juntadas {
  std::set<std::string> vistas;
  std::vector<std::string> orden;
  void insert(const std::string& palabra) {
    if (orden.size() < kMaximoPalabrasPrivadas && vistas.insert(palabra).second) {
      orden.push_back(palabra);
    }
  }
};

std::string a_minusculas_utf8(std::string_view texto) {
  if (texto.empty()) {
    return std::string{};
  }
  const std::wstring utf16 = ventrik::a_utf16(texto);
  if (utf16.empty()) {
    return std::string{};
  }
  std::wstring minus = utf16;
  CharLowerBuffW(&minus[0], static_cast<DWORD>(minus.size()));
  return ventrik::a_utf8(minus);
}

}

std::vector<std::string> palabras_privadas(const Guardados& guardados) {
  Juntadas sin_repetir;
  std::vector<std::string> result;

  wchar_t nombre_usuario[257] = {};
  DWORD largo = 257;
  if (GetUserNameW(nombre_usuario, &largo) != 0 && largo >= 2 && largo <= 256) {
    std::wstring usuario(nombre_usuario, largo - 1);
    CharLowerBuffW(&usuario[0], static_cast<DWORD>(usuario.size()));
    const std::string user_utf8 = ventrik::a_utf8(usuario);
    if (!user_utf8.empty() && ventrik::cantidad_de_letras(user_utf8) >= kMinimoPalabraPrivada) {
      sin_repetir.insert(user_utf8);
    }
  }

  wchar_t perfil[MAX_PATH] = {};
  DWORD tam_perfil = GetEnvironmentVariableW(L"USERPROFILE", perfil, MAX_PATH);
  if (tam_perfil > 0 && tam_perfil < MAX_PATH) {
    std::wstring ruta(perfil, tam_perfil);
    CharLowerBuffW(&ruta[0], static_cast<DWORD>(ruta.size()));
    const std::string ruta_utf8 = ventrik::a_utf8(ruta);
    if (!ruta_utf8.empty() && ventrik::cantidad_de_letras(ruta_utf8) >= kMinimoPalabraPrivada) {
      sin_repetir.insert(ruta_utf8);
    }
  }

  if (!guardados.nombre.empty()) {
    const std::string nombre_min = a_minusculas_utf8(guardados.nombre);
    if (!nombre_min.empty() && ventrik::cantidad_de_letras(nombre_min) >= kMinimoPalabraPrivada) {
      sin_repetir.insert(nombre_min);
    }
  }

  for (const auto& servidor : guardados.servidores) {
    if (!servidor.nombre.empty()) {
      const std::string s = a_minusculas_utf8(servidor.nombre);
      if (!s.empty() && ventrik::cantidad_de_letras(s) >= kMinimoPalabraPrivada) {
        sin_repetir.insert(s);
      }
    }
    if (!servidor.nombre_canal.empty()) {
      const std::string s = a_minusculas_utf8(servidor.nombre_canal);
      if (!s.empty() && ventrik::cantidad_de_letras(s) >= kMinimoPalabraPrivada) {
        sin_repetir.insert(s);
      }
    }
    if (!servidor.nombre_servidor.empty()) {
      const std::string s = a_minusculas_utf8(servidor.nombre_servidor);
      if (!s.empty() && ventrik::cantidad_de_letras(s) >= kMinimoPalabraPrivada) {
        sin_repetir.insert(s);
      }
    }
    for (const auto& persona : servidor.personas) {
      if (!persona.nombre.empty()) {
        const std::string s = a_minusculas_utf8(persona.nombre);
        if (!s.empty() && ventrik::cantidad_de_letras(s) >= kMinimoPalabraPrivada) {
          sin_repetir.insert(s);
        }
      }
    }
  }

  result = sin_repetir.orden;
  std::stable_sort(result.begin(), result.end(),
                   [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
  return result;
}

std::string registro_para_reporte(const std::vector<EventoAnotado>& anteriores,
                                  const std::vector<EventoAnotado>& actuales, Idioma idioma,
                                  const std::vector<std::string>& privadas) {
  if (anteriores.empty() && actuales.empty()) {
    return std::string{};
  }

  std::vector<std::string> lineas;
  lineas.reserve(anteriores.size() + actuales.size());

  for (const auto& e : anteriores) {
    lineas.push_back(limpiar_linea(linea_de_evento(e, idioma), privadas));
  }
  for (const auto& e : actuales) {
    lineas.push_back(limpiar_linea(linea_de_evento(e, idioma), privadas));
  }

  std::size_t inicio = lineas.size() > protocolo::kMaximoLineasRegistro ? lineas.size() - protocolo::kMaximoLineasRegistro : 0;
  std::size_t total = 0;
  for (std::size_t i = inicio; i < lineas.size(); ++i) {
    total += lineas[i].size() + (i > inicio ? 1 : 0);
  }
  while (inicio < lineas.size() && total > protocolo::kMaximoBytesRegistro) {
    total -= lineas[inicio].size() + (inicio + 1 < lineas.size() ? 1 : 0);
    ++inicio;
  }
  std::string unido;
  unido.reserve(total);
  for (std::size_t i = inicio; i < lineas.size(); ++i) {
    if (i > inicio) {
      unido.push_back('\n');
    }
    unido += lineas[i];
  }
  return unido;
}

}
