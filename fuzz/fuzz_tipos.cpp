#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "common/tipos_de_archivo.h"

namespace {
using namespace ventrik::tipos;
using ventrik::protocolo::TipoArchivo;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

std::optional<std::vector<std::uint32_t>> decodificar(std::string_view texto) {
  struct Forma {
    std::uint8_t desde, hasta, segundo_desde, segundo_hasta;
    int largo;
  };
  static const Forma kFormas[] = {
      {0x00, 0x7F, 0, 0, 1},       {0xC2, 0xDF, 0x80, 0xBF, 2}, {0xE0, 0xE0, 0xA0, 0xBF, 3},
      {0xE1, 0xEC, 0x80, 0xBF, 3}, {0xED, 0xED, 0x80, 0x9F, 3}, {0xEE, 0xEF, 0x80, 0xBF, 3},
      {0xF0, 0xF0, 0x90, 0xBF, 4}, {0xF1, 0xF3, 0x80, 0xBF, 4}, {0xF4, 0xF4, 0x80, 0x8F, 4},
  };
  std::vector<std::uint32_t> puntos;
  for (std::size_t i = 0; i < texto.size();) {
    const auto byte = [&](std::size_t k) { return static_cast<std::uint8_t>(texto[i + k]); };
    const auto forma = std::find_if(std::begin(kFormas), std::end(kFormas),
                                    [&](const Forma& f) { return byte(0) >= f.desde && byte(0) <= f.hasta; });
    if (forma == std::end(kFormas) || texto.size() - i < static_cast<std::size_t>(forma->largo)) {
      return std::nullopt;
    }
    std::uint32_t punto = byte(0) & (forma->largo == 1 ? 0x7Fu : 0x7Fu >> forma->largo);
    for (int k = 1; k < forma->largo; ++k) {
      const auto b = byte(static_cast<std::size_t>(k));
      const bool bien = k == 1 ? b >= forma->segundo_desde && b <= forma->segundo_hasta : b >= 0x80 && b <= 0xBF;
      if (!bien) {
        return std::nullopt;
      }
      punto = (punto << 6) | (b & 0x3Fu);
    }
    puntos.push_back(punto);
    i += static_cast<std::size_t>(forma->largo);
  }
  return puntos;
}

bool en(std::uint32_t punto, std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> rangos) {
  return std::any_of(rangos.begin(), rangos.end(), [punto](const auto& r) { return punto >= r.first && punto <= r.second; });
}

bool prohibido(std::uint32_t p) {
  return (p & 0xFFFE) == 0xFFFE ||
         en(p, {{0x00, 0x1F},        {0x7F, 0x9F},     {0x202A, 0x202E},   {0x2066, 0x2069},   {0x00A0, 0x00A0},
                {0x00AD, 0x00AD},    {0x034F, 0x034F}, {0x061C, 0x061C},   {0x2800, 0x2800},   {0x13430, 0x1343F},
                {0x1BCA0, 0x1BCA3},  {0x115F, 0x1160}, {0x1680, 0x1680},   {0x17B4, 0x17B5},   {0x180B, 0x180F},
                {0x2000, 0x200F},    {0x2028, 0x202F}, {0x205F, 0x206F},   {0x3000, 0x3000},   {0x3164, 0x3164},
                {0xFDD0, 0xFDEF},    {0xFE00, 0xFE0F}, {0xFEFF, 0xFEFF},   {0xFFA0, 0xFFA0},   {0xFFF0, 0xFFFB},
                {0x1D173, 0x1D17A},  {0xE0000, 0xE0FFF}});
}

std::uint32_t minuscula(std::uint32_t p) { return p >= 'A' && p <= 'Z' ? p + ('a' - 'A') : p; }

bool nombre_esperado(std::string_view texto) {
  const auto puntos = decodificar(texto);
  if (!puntos || puntos->empty() || texto.size() > 512) {
    return false;
  }
  std::size_t unidades = 0;
  for (const std::uint32_t p : *puntos) {
    unidades += p > 0xFFFF ? 2 : 1;
    if (prohibido(p) || p == '\\' || p == '/' || p == ':' || p == '*' || p == '?' || p == '"' || p == '<' || p == '>' ||
        p == '|') {
      return false;
    }
  }
  const std::uint32_t ultimo = puntos->back();
  if (unidades > 255 || ultimo == '.' || ultimo == ' ' || texto == "." || texto == ".." ||
      std::adjacent_find(puntos->begin(), puntos->end(),
                         [](std::uint32_t a, std::uint32_t b) { return a == ' ' && b == ' '; }) != puntos->end()) {
    return false;
  }
  std::vector<std::uint32_t> base(puntos->begin(), std::find(puntos->begin(), puntos->end(), std::uint32_t{'.'}));
  while (!base.empty() && base.back() == ' ') {
    base.pop_back();
  }
  std::transform(base.begin(), base.end(), base.begin(), minuscula);
  const auto es = [&base](std::u32string_view palabra) {
    return base.size() == palabra.size() && std::equal(base.begin(), base.end(), palabra.begin());
  };
  if (es(U"con") || es(U"prn") || es(U"aux") || es(U"nul") || es(U"conin$") || es(U"conout$")) {
    return false;
  }
  const bool com_o_lpt = base.size() == 4 && ((base[0] == 'c' && base[1] == 'o' && base[2] == 'm') ||
                                              (base[0] == 'l' && base[1] == 'p' && base[2] == 't'));
  return !(com_o_lpt && ((base[3] >= '0' && base[3] <= '9') || base[3] == 0xB9 || base[3] == 0xB2 || base[3] == 0xB3));
}

std::string minusculas(std::string_view texto) {
  std::string resultado(texto);
  for (char& letra : resultado) {
    letra = letra >= 'A' && letra <= 'Z' ? static_cast<char>(letra + ('a' - 'A')) : letra;
  }
  return resultado;
}

TipoArchivo tipo_de(Real real) {
  switch (real) {
    case Real::programa: return TipoArchivo::programa;
    case Real::zip:
    case Real::rar4:
    case Real::rar5:
    case Real::siete_z: return TipoArchivo::comprimido;
    case Real::pdf:
    case Real::ole: return TipoArchivo::documento;
    case Real::png:
    case Real::jpeg:
    case Real::gif:
    case Real::webp:
    case Real::bmp: return TipoArchivo::imagen;
    case Real::wav:
    case Real::mp3:
    case Real::ogg:
    case Real::flac: return TipoArchivo::audio;
    case Real::mp4:
    case Real::matroska:
    case Real::avi: return TipoArchivo::video;
    case Real::texto: return TipoArchivo::texto;
    case Real::desconocido: break;
  }
  return TipoArchivo::otro;
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  const auto cabecera = gsl::make_span(datos, largo);
  const Reconocido reconocido = reconocer(cabecera);
  exigir((largo >= 2 && datos[0] == 'M' && datos[1] == 'Z') == (reconocido.real == Real::programa));
  exigir(reconocido.tipo == tipo_de(reconocido.real));
  exigir(es_comprimido(reconocido.real) == (reconocido.tipo == TipoArchivo::comprimido));
  for (const Real real : {Real::zip, Real::rar4, Real::rar5, Real::siete_z, Real::pdf, Real::desconocido}) {
    const Contrasena contrasena = contrasena_por_cabecera(real, cabecera);
    exigir(es_comprimido(real) || contrasena == Contrasena::no);
    exigir(real != Real::siete_z || contrasena == Contrasena::no_se_sabe);
  }
  if (largo > kBytesParaReconocer) {
    reconocer(cabecera.first(kBytesParaReconocer));
  }
  const std::string texto(reinterpret_cast<const char*>(datos), largo);
  const bool valido = es_nombre_de_archivo_valido(texto);
  exigir(valido == nombre_esperado(texto));
  const std::size_t punto = texto.rfind('.');
  exigir(extension_final(texto) == (punto == std::string::npos ? std::string() : minusculas(texto.substr(punto + 1))));
  exigir(!se_puede_bajar_solo(texto) || !es_peligroso(texto));
  exigir(es_tipo_prohibido(texto + ".lnk"));
  if (valido) {
    const std::string exe = con_extension_real(texto, Real::programa);
    exigir(es_nombre_de_archivo_valido(exe));
    const std::string extension = extension_final(texto);
    const bool ya_es = extension == "exe" || extension == "com" || extension == "scr" || extension == "dll" ||
                       extension == "sys" || extension == "ocx" || extension == "cpl";
    exigir(ya_es ? exe == texto : exe.size() >= 4 && exe.compare(exe.size() - 4, 4, ".exe") == 0);
    exigir(con_extension_real(texto, Real::jpeg) == texto);
  }
  std::wstring ancho;
  for (std::size_t i = 0; i + 1 < largo; i += 2) {
    ancho.push_back(static_cast<wchar_t>(datos[i] | (datos[i + 1] << 8)));
  }
  const std::size_t maximo = largo > 0 ? datos[0] : 0;
  const std::wstring corto = acortar_nombre(ancho, maximo);
  if (ancho.size() <= maximo) {
    exigir(corto == ancho);
  } else if (maximo == 0) {
    exigir(corto.empty());
  } else {
    exigir(corto.size() <= maximo && corto.find(static_cast<wchar_t>(0x2026)) != std::wstring::npos);
  }
  return 0;
}
