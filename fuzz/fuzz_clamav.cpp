#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include <gsl/gsl>

#include "common/antivirus/antivirus.h"

namespace {

void probar_clamscan(std::string_view salida) {
  using namespace ventrik;
  const std::vector<std::wstring> rutas = {L"C:\\a\\uno.dat", L"C:\\a\\dos.dat", L"C:\\a\\tres.dat"};
  const auto leido = antivirus::leer_salida_de_clamscan(salida, rutas);
  if (leido) {
    for (const auto& r : leido->resultados) {
      (void)r.conclusion;
      (void)r.firma.size();
    }
  }
}

void probar_freshclam(std::string_view salida) {
  const auto leido = ventrik::antivirus::leer_salida_de_freshclam(salida);
  if (leido) {
    (void)leido->errores;
    (void)leido->enfriamiento;
    if (leido->primer_error.size() > 200 ||
        std::any_of(leido->primer_error.begin(), leido->primer_error.end(), [](char c) { return c < 0x20 || c > 0x7E; })) {
      std::abort();
    }
  }
}

void probar_cabecera(gsl::span<const std::uint8_t> datos) {
  std::vector<std::uint8_t> cabecera(ventrik::antivirus::kBytesCabeceraCvd, 0);
  const std::size_t copiar = datos.size() < cabecera.size() ? datos.size() : cabecera.size();
  for (std::size_t i = 0; i < copiar; ++i) {
    cabecera[i] = datos[i];
  }
  const auto leido = ventrik::antivirus::leer_cabecera_cvd(gsl::span<const std::uint8_t>(cabecera.data(), cabecera.size()));
  if (leido) {
    (void)leido->version;
    (void)leido->fecha_s;
  }
}

void probar_cvd(gsl::span<const std::uint8_t> datos) {
  if (datos.empty()) {
    return;
  }
  const auto cual = static_cast<ventrik::protocolo::BaseDeVirus>(datos[0] % 4);
  const auto resto = datos.subspan(1);
  (void)ventrik::antivirus::verificar_cvd(resto, cual);
  const auto info = ventrik::antivirus::base_dentro_del_cvd(resto);
  if (info) {
    (void)info->nombre.size();
    (void)info->primera_linea.size();
  }
  std::array<std::uint8_t, 16> md5{};
  const std::size_t cuantos = resto.size() < md5.size() ? resto.size() : md5.size();
  for (std::size_t i = 0; i < cuantos; ++i) {
    md5[i] = resto[i];
  }
  const std::string_view firma(reinterpret_cast<const char*>(resto.data()) + cuantos, resto.size() - cuantos);
  (void)ventrik::antivirus::firma_de_cvd_valida(firma, md5);
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const std::string_view resto(reinterpret_cast<const char*>(datos + 1), largo - 1);
  switch (datos[0] % 4) {
    case 0:
      probar_clamscan(resto);
      break;
    case 1:
      probar_freshclam(resto);
      break;
    case 2:
      probar_cabecera(gsl::span<const std::uint8_t>(datos + 1, largo - 1));
      break;
    default:
      probar_cvd(gsl::span<const std::uint8_t>(datos + 1, largo - 1));
      break;
  }
  return 0;
}
