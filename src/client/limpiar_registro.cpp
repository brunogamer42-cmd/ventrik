#include "client/reportes.h"

#include "common/utf.h"
#include <windows.h>
#include <string>
#include <string_view>
#include <vector>

namespace ventrik::cliente {

namespace {

void reemplazar_en_ambas(std::wstring& original, std::wstring& baja,
                         const std::wstring& privada, const std::wstring& reemplazo) {
  std::size_t pos = 0;
  const std::size_t largo = privada.size();
  while ((pos = baja.find(privada, pos)) != std::wstring::npos) {
    original.replace(pos, largo, reemplazo);
    baja.replace(pos, largo, reemplazo);
    pos += reemplazo.size();
  }
}

}

std::string limpiar_linea(std::string_view linea, const std::vector<std::string>& privadas) {
  std::string limpio = tapar_ipv4(tapar_ipv6(tapar_enlaces_y_correos(linea)));

  if (limpio.empty()) {
    return limpio;
  }

  std::vector<std::string_view> usables;
  for (const std::string& privada : privadas) {
    if (privada.empty()) {
      continue;
    }
    if (cantidad_de_letras(privada) < kMinimoPalabraPrivada) {
      continue;
    }
    usables.push_back(privada);
  }

  if (usables.empty()) {
    return limpio;
  }

  std::wstring original16 = a_utf16(limpio);
  if (original16.empty()) {
    return "***";
  }

  std::wstring baja16 = original16;
  CharLowerBuffW(&baja16[0], static_cast<DWORD>(baja16.size()));

  const std::string baja8 = a_utf8(baja16);
  const std::wstring reemplazo = L"***";

  for (const std::string_view privada : usables) {
    if (baja8.find(privada) == std::string::npos) {
      continue;
    }

    const std::wstring privada16 = a_utf16(privada);
    if (privada16.empty()) {
      continue;
    }

    reemplazar_en_ambas(original16, baja16, privada16, reemplazo);
  }

  return a_utf8(original16);
}

}
