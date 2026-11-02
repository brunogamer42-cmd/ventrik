#include "common/tipos_de_archivo.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "common/texto.h"
#include "common/utf.h"

namespace ventrik::tipos {
namespace {

constexpr std::uint16_t lee_u16(const std::uint8_t* datos) {
  return static_cast<std::uint16_t>(datos[0] | (static_cast<std::uint16_t>(datos[1]) << 8));
}

constexpr std::uint32_t lee_u32(const std::uint8_t* datos) {
  return static_cast<std::uint32_t>(datos[0]) | (static_cast<std::uint32_t>(datos[1]) << 8) |
         (static_cast<std::uint32_t>(datos[2]) << 16) | (static_cast<std::uint32_t>(datos[3]) << 24);
}

bool es_texto(gsl::span<const std::uint8_t> cabecera) {
  if (cabecera.empty()) {
    return false;
  }
  std::size_t inicio = 0;
  if (cabecera.size() >= 3 && cabecera[0] == 0xEF && cabecera[1] == 0xBB && cabecera[2] == 0xBF) {
    inicio = 3;
  }
  const std::size_t tam = cabecera.size() - inicio;
  if (tam == 0) {
    return false;
  }
  for (std::size_t i = 0; i < tam; ++i) {
    const std::uint8_t b = cabecera[inicio + i];
    if (b == 0x00 || b == 0x7F) {
      return false;
    }
    if (b < 0x20 && b != 0x09 && b != 0x0A && b != 0x0C && b != 0x0D) {
      return false;
    }
  }
  const std::string_view texto(reinterpret_cast<const char*>(cabecera.data() + inicio), tam);
  if (ventrik::es_utf8_valido(texto)) {
    return true;
  }
  if (cabecera.size() != kBytesParaReconocer) {
    return false;
  }
  for (std::size_t corte = 1; corte <= 3; ++corte) {
    if (tam >= corte && ventrik::es_utf8_valido(texto.substr(0, tam - corte))) {
      return true;
    }
  }
  return false;
}

bool leer_vint(const std::uint8_t* datos, std::size_t tam, std::size_t& pos, std::uint64_t& valor) {
  valor = 0;
  std::size_t desplazamiento = 0;
  std::size_t contador = 0;
  while (true) {
    if (pos >= tam || contador >= 10) {
      return false;
    }
    const std::uint8_t b = datos[pos++];
    valor |= static_cast<std::uint64_t>(b & 0x7F) << desplazamiento;
    if ((b & 0x80) == 0) {
      return true;
    }
    desplazamiento += 7;
    ++contador;
  }
}

std::string a_minusculas_ascii(std::string_view texto) {
  std::string resultado;
  resultado.reserve(texto.size());
  for (const char c : texto) {
    resultado.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c);
  }
  return resultado;
}

template <std::size_t N>
bool esta_en(std::string_view ext, const std::string_view (&lista)[N]) {
  return std::find(std::begin(lista), std::end(lista), ext) != std::end(lista);
}

}

Reconocido reconocer(gsl::span<const std::uint8_t> cabecera) {
  const std::size_t tam = cabecera.size();
  const std::uint8_t* data = cabecera.data();

  if (tam >= 2 && data[0] == 'M' && data[1] == 'Z') {
    return {Real::programa, protocolo::TipoArchivo::programa};
  }
  if (tam >= 4 && data[0] == 'P' && data[1] == 'K' &&
      ((data[2] == 0x03 && data[3] == 0x04) || (data[2] == 0x05 && data[3] == 0x06) ||
       (data[2] == 0x07 && data[3] == 0x08))) {
    return {Real::zip, protocolo::TipoArchivo::comprimido};
  }
  if (tam >= 8 && data[0] == 'R' && data[1] == 'a' && data[2] == 'r' && data[3] == '!' && data[4] == 0x1A &&
      data[5] == 0x07 && data[6] == 0x01 && data[7] == 0x00) {
    return {Real::rar5, protocolo::TipoArchivo::comprimido};
  }
  if (tam >= 7 && data[0] == 'R' && data[1] == 'a' && data[2] == 'r' && data[3] == '!' && data[4] == 0x1A &&
      data[5] == 0x07 && data[6] == 0x00) {
    return {Real::rar4, protocolo::TipoArchivo::comprimido};
  }
  static const std::array<std::uint8_t, 6> firma7z = {0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C};
  if (tam >= 6 && std::equal(firma7z.begin(), firma7z.end(), data)) {
    return {Real::siete_z, protocolo::TipoArchivo::comprimido};
  }
  if (tam >= 5 && data[0] == '%' && data[1] == 'P' && data[2] == 'D' && data[3] == 'F' && data[4] == '-') {
    return {Real::pdf, protocolo::TipoArchivo::documento};
  }
  static const std::array<std::uint8_t, 8> firma_png = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
  if (tam >= 8 && std::equal(firma_png.begin(), firma_png.end(), data)) {
    return {Real::png, protocolo::TipoArchivo::imagen};
  }
  if (tam >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
    return {Real::jpeg, protocolo::TipoArchivo::imagen};
  }
  if (tam >= 6 && data[0] == 'G' && data[1] == 'I' && data[2] == 'F' && data[3] == '8' &&
      (data[4] == '7' || data[4] == '9') && data[5] == 'a') {
    return {Real::gif, protocolo::TipoArchivo::imagen};
  }
  if (tam >= 12 && data[0] == 'R' && data[1] == 'I' && data[2] == 'F' && data[3] == 'F') {
    const std::string_view sub(reinterpret_cast<const char*>(data + 8), 4);
    if (sub == "WEBP") {
      return {Real::webp, protocolo::TipoArchivo::imagen};
    }
    if (sub == "WAVE") {
      return {Real::wav, protocolo::TipoArchivo::audio};
    }
    if (sub == "AVI ") {
      return {Real::avi, protocolo::TipoArchivo::video};
    }
  }
  if (tam >= 14 && data[0] == 'B' && data[1] == 'M') {
    return {Real::bmp, protocolo::TipoArchivo::imagen};
  }
  if (tam >= 4 && std::equal(data, data + 4, "OggS")) {
    return {Real::ogg, protocolo::TipoArchivo::audio};
  }
  if (tam >= 4 && std::equal(data, data + 4, "fLaC")) {
    return {Real::flac, protocolo::TipoArchivo::audio};
  }
  if (tam >= 3 && data[0] == 'I' && data[1] == 'D' && data[2] == '3') {
    return {Real::mp3, protocolo::TipoArchivo::audio};
  }
  if (tam >= 2 && data[0] == 0xFF && (data[1] & 0xE0) == 0xE0 && ((data[1] >> 1) & 3) != 0 &&
      ((data[1] >> 3) & 3) != 1) {
    return {Real::mp3, protocolo::TipoArchivo::audio};
  }
  if (tam >= 8 && std::equal(data + 4, data + 8, "ftyp")) {
    return {Real::mp4, protocolo::TipoArchivo::video};
  }
  if (tam >= 4 && data[0] == 0x1A && data[1] == 0x45 && data[2] == 0xDF && data[3] == 0xA3) {
    return {Real::matroska, protocolo::TipoArchivo::video};
  }
  if (tam >= 8 && data[0] == 0xD0 && data[1] == 0xCF && data[2] == 0x11 && data[3] == 0xE0 && data[4] == 0xA1 &&
      data[5] == 0xB1 && data[6] == 0x1A && data[7] == 0xE1) {
    return {Real::ole, protocolo::TipoArchivo::documento};
  }
  if (es_texto(cabecera)) {
    return {Real::texto, protocolo::TipoArchivo::texto};
  }
  return {Real::desconocido, protocolo::TipoArchivo::otro};
}

bool es_comprimido(Real real) {
  return real == Real::zip || real == Real::rar4 || real == Real::rar5 || real == Real::siete_z;
}

Contrasena contrasena_por_cabecera(Real real, gsl::span<const std::uint8_t> cabecera) {
  const std::size_t tam = cabecera.size();
  const std::uint8_t* data = cabecera.data();

  if (real == Real::zip) {
    std::size_t p = 0;
    while (p + 30 <= tam && data[p] == 'P' && data[p + 1] == 'K' && data[p + 2] == 0x03 && data[p + 3] == 0x04) {
      const std::uint16_t flags = lee_u16(data + p + 6);
      if ((flags & 1) != 0) {
        return Contrasena::si;
      }
      if ((flags & 8) != 0) {
        break;
      }
      const std::uint64_t siguiente = static_cast<std::uint64_t>(p) + 30ULL +
                                      static_cast<std::uint64_t>(lee_u16(data + p + 26)) +
                                      static_cast<std::uint64_t>(lee_u16(data + p + 28)) +
                                      static_cast<std::uint64_t>(lee_u32(data + p + 18));
      if (siguiente >= static_cast<std::uint64_t>(tam)) {
        break;
      }
      p = static_cast<std::size_t>(siguiente);
    }
    return Contrasena::no;
  }

  if (real == Real::rar4) {
    if (tam >= 14) {
      const std::uint8_t tipo = data[9];
      const std::uint16_t flags = lee_u16(data + 10);
      const std::uint16_t largo = lee_u16(data + 12);
      if (tipo == 0x73 && (flags & 0x0080) != 0) {
        return Contrasena::si;
      }
      if (largo >= 7) {
        const std::size_t q = 7 + static_cast<std::size_t>(largo);
        if (q + 5 <= tam && data[q + 2] == 0x74 && (lee_u16(data + q + 3) & 0x0004) != 0) {
          return Contrasena::si;
        }
      }
    }
    return Contrasena::no;
  }

  if (real == Real::rar5) {
    std::size_t p = 8;
    for (std::size_t bloques = 0; bloques < 16; ++bloques) {
      if (p + 4 > tam) {
        break;
      }
      std::size_t h = p + 4;
      std::uint64_t largo_cabecera = 0;
      if (!leer_vint(data, tam, h, largo_cabecera) || largo_cabecera > static_cast<std::uint64_t>(tam - h)) {
        break;
      }
      const std::size_t fin = h + static_cast<std::size_t>(largo_cabecera);
      std::uint64_t tipo = 0;
      std::uint64_t banderas = 0;
      std::uint64_t extra = 0;
      std::uint64_t datos = 0;
      if (!leer_vint(data, fin, h, tipo)) {
        break;
      }
      if (tipo == 4) {
        return Contrasena::si;
      }
      if (!leer_vint(data, fin, h, banderas) || ((banderas & 1) != 0 && !leer_vint(data, fin, h, extra)) ||
          ((banderas & 2) != 0 && !leer_vint(data, fin, h, datos))) {
        break;
      }
      if ((tipo == 2 || tipo == 3) && extra > 0 && extra <= static_cast<std::uint64_t>(fin - h)) {
        std::size_t registro = fin - static_cast<std::size_t>(extra);
        while (registro < fin) {
          std::uint64_t largo_registro = 0;
          if (!leer_vint(data, fin, registro, largo_registro) ||
              largo_registro > static_cast<std::uint64_t>(fin - registro)) {
            break;
          }
          const std::size_t despues_del_largo = registro;
          std::size_t dentro = despues_del_largo;
          std::uint64_t tipo_registro = 0;
          if (!leer_vint(data, despues_del_largo + static_cast<std::size_t>(largo_registro), dentro, tipo_registro)) {
            break;
          }
          if (tipo_registro == 1) {
            return Contrasena::si;
          }
          registro = despues_del_largo + static_cast<std::size_t>(largo_registro);
        }
      }
      if (datos > static_cast<std::uint64_t>(tam - fin)) {
        break;
      }
      const std::size_t siguiente = fin + static_cast<std::size_t>(datos);
      if (siguiente <= p) {
        break;
      }
      p = siguiente;
    }
    return Contrasena::no;
  }

  if (real == Real::siete_z) {
    return Contrasena::no_se_sabe;
  }
  return Contrasena::no;
}

bool es_nombre_de_archivo_valido(std::string_view nombre) {
  if (nombre.empty() || nombre.size() > protocolo::kMaximoBytesNombreArchivo || !ventrik::es_utf8_valido(nombre) ||
      ventrik::a_utf16(nombre).size() > kMaximoCaracteresNombreArchivo || !ventrik::solo_caracteres_visibles(nombre)) {
    return false;
  }
  if (nombre.find_first_of("\\/:*?\"<>|") != std::string_view::npos || nombre.back() == '.' || nombre.back() == ' ' ||
      nombre.find("  ") != std::string_view::npos || nombre == "." || nombre == "..") {
    return false;
  }
  std::string_view base = nombre.substr(0, nombre.find('.'));
  while (!base.empty() && base.back() == ' ') {
    base.remove_suffix(1);
  }
  const std::string minusculas = a_minusculas_ascii(base);
  static const std::string_view reservados[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};
  if (esta_en(minusculas, reservados)) {
    return false;
  }
  const std::string_view prefijo = std::string_view(minusculas).substr(0, 3);
  if (prefijo != "com" && prefijo != "lpt") {
    return true;
  }
  const std::string_view resto = std::string_view(minusculas).substr(3);
  if (resto.size() == 1 && resto[0] >= '0' && resto[0] <= '9') {
    return false;
  }
  return !(resto == "\xC2\xB9" || resto == "\xC2\xB2" || resto == "\xC2\xB3");
}

std::string extension_final(std::string_view nombre) {
  const std::size_t pos = nombre.rfind('.');
  if (pos == std::string_view::npos) {
    return std::string();
  }
  return a_minusculas_ascii(nombre.substr(pos + 1));
}

bool es_tipo_prohibido(std::string_view nombre) {
  static const std::string_view extensiones[] = {
      "lnk", "url", "pif", "scf", "library-ms", "searchconnector-ms", "settingcontent-ms", "appref-ms"};
  static const std::string_view nombres[] = {"desktop.ini", "autorun.inf", "folder.htt", "thumbs.db"};
  return esta_en(extension_final(nombre), extensiones) || esta_en(a_minusculas_ascii(nombre), nombres);
}

bool es_peligroso(std::string_view nombre) {
  static const std::string_view lista[] = {
      "accde",      "ade",        "adp",       "application", "appref-ms", "appx",
      "appxbundle", "bas",        "bat",       "bash",        "cab",       "chm",
      "cmd",        "cnt",        "com",       "cpl",         "crt",       "csh",
      "der",        "diagcab",    "diagcfg",   "diagpkg",     "dll",       "drv",
      "exe",        "gadget",     "hlp",       "hta",         "htm",       "html",
      "img",        "inf",        "ins",       "isp",         "iso",       "its",
      "jar",        "jnlp",       "js",        "jse",         "ksh",       "lnk",
      "mad",        "maf",        "mag",       "mam",         "maq",       "mar",
      "mas",        "mat",        "mav",       "maw",         "mcf",       "mda",
      "mdb",        "mde",        "mdt",       "mdz",         "mht",       "mhtml",
      "msc",        "msh",        "msh1",      "msh1xml",     "msh2",      "msh2xml",
      "mshxml",     "msi",        "msix",      "msixbundle",  "msp",       "mst",
      "ocx",        "pcd",        "pif",       "pl",          "plg",       "prf",
      "prg",        "ps1",        "ps1xml",    "ps2",         "ps2xml",    "psc1",
      "psc2",       "psd1",       "psm1",      "py",          "pyc",       "pyo",
      "pyw",        "pyz",        "rb",        "reg",         "scf",       "scr",
      "sct",        "searchconnector-ms",    "settingcontent-ms",       "sh",        "shb",
      "shs",        "svg",        "sys",       "theme",       "themepack", "url",
      "vb",         "vbe",        "vbs",       "vhd",         "vhdx",      "vsmacros",
      "vsw",        "website",    "ws",        "wsb",         "wsc",       "wsf",
      "wsh",        "xbap",       "xht",       "xhtml",       "xll",       "library-ms",
      "rdp",        "iqy",        "slk",       "appinstaller", "msu",      "one",
      "onepkg",     "cer",        "search-ms", "xnk",         "pyzw"};
  return esta_en(extension_final(nombre), lista);
}

bool se_puede_bajar_solo(std::string_view nombre) {
  static const std::string_view permitidas[] = {"jpg", "jpeg", "png", "gif", "webp", "bmp",
                                                              "mp3", "ogg",  "opus", "wav", "flac", "m4a",
                                                              "mp4", "webm", "mkv",  "txt"};
  return esta_en(extension_final(nombre), permitidas) && !es_peligroso(nombre);
}

std::string con_extension_real(std::string_view nombre, Real real) {
  static const std::string_view de_programa[] = {"exe", "com", "scr", "dll", "sys", "ocx", "cpl"};
  if (real != Real::programa || esta_en(extension_final(nombre), de_programa)) {
    return std::string(nombre);
  }
  std::string base(nombre);
  while (!base.empty() && (base.size() + 4 > protocolo::kMaximoBytesNombreArchivo ||
                           ventrik::a_utf16(base).size() + 4 > kMaximoCaracteresNombreArchivo)) {
    std::size_t i = base.size() - 1;
    while (i > 0 && (static_cast<std::uint8_t>(base[i]) & 0xC0) == 0x80) {
      --i;
    }
    base.resize(i);
  }
  while (!base.empty() && (base.back() == ' ' || base.back() == '.')) {
    base.pop_back();
  }
  return base + ".exe";
}

std::wstring acortar_nombre(std::wstring_view nombre, std::size_t maximo) {
  if (nombre.size() <= maximo) {
    return std::wstring(nombre);
  }
  if (maximo == 0) {
    return std::wstring();
  }
  const std::size_t pos = nombre.rfind(L'.');
  const bool con_extension = pos != std::wstring_view::npos && pos > 0 && (nombre.size() - pos) + 2 <= maximo;
  const std::wstring_view extension = con_extension ? nombre.substr(pos) : std::wstring_view();
  const std::wstring_view base = con_extension ? nombre.substr(0, pos) : nombre;
  const std::size_t disponible = maximo - extension.size() - 1;
  std::size_t cabeza = (disponible + 1) / 2;
  std::size_t cola = disponible - cabeza;
  if (cabeza > 0 && base[cabeza - 1] >= 0xD800 && base[cabeza - 1] <= 0xDBFF) {
    --cabeza;
  }
  if (cola > 0 && base[base.size() - cola] >= 0xDC00 && base[base.size() - cola] <= 0xDFFF) {
    --cola;
  }
  std::wstring resultado(base.substr(0, cabeza));
  resultado.push_back(static_cast<wchar_t>(0x2026));
  resultado.append(base.substr(base.size() - cola));
  resultado.append(extension);
  return resultado;
}

}
