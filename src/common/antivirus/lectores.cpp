#include "common/antivirus/antivirus.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ventrik::antivirus {
namespace {

std::optional<std::uint64_t> numero(std::string_view texto, std::size_t maximo_digitos) {
  if (texto.empty() || texto.size() > maximo_digitos) {
    return std::nullopt;
  }
  std::uint64_t valor = 0;
  for (char c : texto) {
    if (c < '0' || c > '9') {
      return std::nullopt;
    }
    valor = valor * 10 + static_cast<std::uint64_t>(c - '0');
  }
  return valor;
}

bool es_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

std::uint8_t valor_hex(char c) {
  if (c >= '0' && c <= '9') {
    return static_cast<std::uint8_t>(c - '0');
  }
  return static_cast<std::uint8_t>(c - 'a' + 10);
}

bool es_base64(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' ||
         c == '=';
}

bool es_impreso(char c) {
  return static_cast<unsigned char>(c) >= 0x20 && static_cast<unsigned char>(c) <= 0x7E;
}

bool es_visible(char c) {
  return static_cast<unsigned char>(c) >= 0x21 && static_cast<unsigned char>(c) <= 0x7E;
}

bool leer_md5(std::string_view s, std::array<std::uint8_t, 16>& md5) {
  if (s.size() != 32 || !std::all_of(s.begin(), s.end(), es_hex)) {
    return false;
  }
  for (std::size_t i = 0; i < md5.size(); ++i) {
    md5[i] = static_cast<std::uint8_t>((valor_hex(s[i * 2]) << 4) | valor_hex(s[i * 2 + 1]));
  }
  return true;
}

std::vector<std::string_view> dividir_lineas(std::string_view texto) {
  std::vector<std::string_view> lineas;
  std::size_t pos = 0;
  while (pos < texto.size()) {
    std::size_t fin = texto.find('\n', pos);
    if (fin == std::string_view::npos) {
      fin = texto.size();
    }
    std::string_view linea = texto.substr(pos, fin - pos);
    if (!linea.empty() && linea.back() == '\r') {
      linea.remove_suffix(1);
    }
    lineas.push_back(linea);
    pos = fin + 1;
  }
  return lineas;
}

struct EstadoRuta {
  int ok_cnt = 0;
  bool no_se_pudo = false;
  bool tiene_firma = false;
  std::string firma;
};

}

std::optional<CabeceraCvd> leer_cabecera_cvd(gsl::span<const std::uint8_t> cabecera) {
  if (cabecera.size() != kBytesCabeceraCvd) {
    return std::nullopt;
  }
  std::string_view txt(reinterpret_cast<const char*>(cabecera.data()), cabecera.size());
  std::size_t fin = txt.size();
  while (fin > 0 && (txt[fin - 1] == ' ' || txt[fin - 1] == '\0')) {
    --fin;
  }
  txt = txt.substr(0, fin);
  if (txt.empty() || txt.rfind("ClamAV-VDB:", 0) != 0 || !std::all_of(txt.begin(), txt.end(), es_impreso)) {
    return std::nullopt;
  }
  std::array<std::string_view, 9> campos{};
  std::size_t inicio = 0;
  for (std::size_t i = 0; i < 8; ++i) {
    const std::size_t pos = txt.find(':', inicio);
    if (pos == std::string_view::npos) {
      return std::nullopt;
    }
    campos[i] = txt.substr(inicio, pos - inicio);
    inicio = pos + 1;
  }
  campos[8] = txt.substr(inicio);
  if (campos[0] != "ClamAV-VDB" || campos[1].empty()) {
    return std::nullopt;
  }
  const auto version = numero(campos[2], 9);
  const auto firmas = numero(campos[3], 9);
  const auto nivel = numero(campos[4], 9);
  const auto segundos = numero(campos[8], 12);
  CabeceraCvd cab{};
  if (!version || *version == 0 || !firmas || !nivel || !segundos || *segundos == 0 || !leer_md5(campos[5], cab.md5)) {
    return std::nullopt;
  }
  if (campos[6].empty() || campos[6].size() > 512 || !std::all_of(campos[6].begin(), campos[6].end(), es_base64)) {
    return std::nullopt;
  }
  if (campos[7].empty() || campos[7].size() > 64 || !std::all_of(campos[7].begin(), campos[7].end(), es_visible)) {
    return std::nullopt;
  }
  cab.version = static_cast<std::uint32_t>(*version);
  cab.firmas = static_cast<std::uint32_t>(*firmas);
  cab.nivel = static_cast<std::uint32_t>(*nivel);
  cab.fecha_s = *segundos;
  return cab;
}

const wchar_t* nombre_de_base(protocolo::BaseDeVirus cual) {
  switch (cual) {
    case protocolo::BaseDeVirus::principal:
      return L"main.cvd";
    case protocolo::BaseDeVirus::diaria:
      return L"daily.cvd";
    case protocolo::BaseDeVirus::bytecode:
      return L"bytecode.cvd";
    default:
      break;
  }
  return nullptr;
}

std::optional<SalidaDeClamscan> leer_salida_de_clamscan(std::string_view salida,
                                                        const std::vector<std::wstring>& rutas) {
  if (rutas.empty() || salida.size() > 4u * 1024u * 1024u) {
    return std::nullopt;
  }
  std::vector<std::string> rutas_ascii;
  rutas_ascii.reserve(rutas.size());
  for (const auto& w : rutas) {
    for (wchar_t wc : w) {
      if (wc < 0x20 || wc > 0x7E) {
        return std::nullopt;
      }
    }
    std::string s;
    s.reserve(w.size());
    for (wchar_t wc : w) {
      s.push_back(static_cast<char>(wc));
    }
    if (std::find(rutas_ascii.begin(), rutas_ascii.end(), s) != rutas_ascii.end()) {
      return std::nullopt;
    }
    rutas_ascii.push_back(std::move(s));
  }

  std::vector<std::string_view> lineas = dividir_lineas(salida);
  if (lineas.empty()) {
    return std::nullopt;
  }
  const std::size_t max_lineas = 4u * rutas.size() + 64u;
  std::size_t linea_no_vacia_cnt = 0;
  for (const auto& l : lineas) {
    if (!l.empty()) {
      ++linea_no_vacia_cnt;
      if (l.size() > 8192) {
        return std::nullopt;
      }
    }
  }
  if (linea_no_vacia_cnt > max_lineas) {
    return std::nullopt;
  }

  std::vector<EstadoRuta> estados(rutas.size());
  bool en_resumen = false;
  ResumenDeClamscan resumen{};
  bool kv_ok = false;
  bool engine_ok = false;
  bool files_ok = false;

  for (const std::string_view line : lineas) {
    if (line.empty()) {
      continue;
    }
    if (line == "----------- SCAN SUMMARY -----------") {
      if (en_resumen) {
        return std::nullopt;
      }
      en_resumen = true;
      continue;
    }
    const std::size_t sep = line.find(": ");
    if (sep == std::string_view::npos) {
      return std::nullopt;
    }
    if (!en_resumen) {
      const std::string_view ruta_sv = line.substr(0, sep);
      const std::string_view resto = line.substr(sep + 2);
      const auto it = std::find(rutas_ascii.begin(), rutas_ascii.end(), ruta_sv);
      if (it == rutas_ascii.end()) {
        return std::nullopt;
      }
      EstadoRuta& est = estados[static_cast<std::size_t>(it - rutas_ascii.begin())];
      if (resto == "OK" || resto == "Empty file") {
        ++est.ok_cnt;
        continue;
      }
      if (resto.size() >= 6 && resto.substr(resto.size() - 6) == " FOUND") {
        const std::string_view nombre = resto.substr(0, resto.size() - 6);
        if (nombre.empty() || nombre.size() > kMaximoFirma || !std::all_of(nombre.begin(), nombre.end(), es_impreso)) {
          return std::nullopt;
        }
        if (nombre.rfind("Heuristics.Limits.Exceeded", 0) == 0 || nombre.rfind("Heuristics.Encrypted", 0) == 0) {
          est.no_se_pudo = true;
        } else if (!est.tiene_firma) {
          est.firma.assign(nombre.begin(), nombre.end());
          est.tiene_firma = true;
        }
        continue;
      }
      if (resto.size() >= 6 && resto.substr(resto.size() - 6) == " ERROR") {
        est.no_se_pudo = true;
        continue;
      }
      return std::nullopt;
    }
    const std::string_view clave = line.substr(0, sep);
    const std::string_view valor = line.substr(sep + 2);
    if (clave == "Known viruses") {
      const auto opt = numero(valor, 9);
      if (kv_ok || !opt) {
        return std::nullopt;
      }
      resumen.firmas = static_cast<std::uint32_t>(*opt);
      kv_ok = true;
    } else if (clave == "Engine version") {
      if (engine_ok || valor.empty() || valor.size() > 32 || !std::all_of(valor.begin(), valor.end(), es_visible)) {
        return std::nullopt;
      }
      resumen.motor.assign(valor.begin(), valor.end());
      engine_ok = true;
    } else if (clave == "Scanned files") {
      const auto opt = numero(valor, 9);
      if (files_ok || !opt) {
        return std::nullopt;
      }
      resumen.archivos = static_cast<std::uint32_t>(*opt);
      files_ok = true;
    } else if (clave != "Scanned directories" && clave != "Infected files" && clave != "Total errors" &&
               clave != "Data scanned" && clave != "Data read" && clave != "Time" && clave != "Start Date" &&
               clave != "End Date") {
      return std::nullopt;
    }
  }

  if (!en_resumen || !kv_ok || !engine_ok || !files_ok || resumen.archivos > rutas.size()) {
    return std::nullopt;
  }
  SalidaDeClamscan salida_res;
  salida_res.resultados.reserve(rutas.size());
  for (const EstadoRuta& est : estados) {
    if (est.ok_cnt > 1 || (est.ok_cnt == 1 && (est.tiene_firma || est.no_se_pudo))) {
      return std::nullopt;
    }
    Resultado r;
    if (est.tiene_firma) {
      r.conclusion = Conclusion::virus;
      r.firma = est.firma;
    } else if (est.no_se_pudo) {
      r.conclusion = Conclusion::no_se_pudo;
    } else if (est.ok_cnt == 1) {
      r.conclusion = Conclusion::limpio;
    } else {
      r.conclusion = Conclusion::no_se_pudo;
    }
    salida_res.resultados.push_back(std::move(r));
  }
  salida_res.resumen = std::move(resumen);
  return salida_res;
}

std::optional<SalidaDeFreshclam> leer_salida_de_freshclam(std::string_view salida) {
  if (salida.size() > 1024u * 1024u) {
    return std::nullopt;
  }
  const std::vector<std::string_view> lineas = dividir_lineas(salida);
  SalidaDeFreshclam out{};
  std::size_t no_vacias = 0;
  for (const auto& l : lineas) {
    if (l.empty()) {
      continue;
    }
    if (++no_vacias > 2000u || l.size() > 8192) {
      return std::nullopt;
    }
    for (char c : l) {
      const auto uc = static_cast<unsigned char>(c);
      if (uc != '\t' && (uc < 0x20 || uc == 0x7F)) {
        return std::nullopt;
      }
    }
    if (l.rfind("ERROR:", 0) == 0 || l.rfind("LibClamAV Error:", 0) == 0) {
      ++out.errores;
    }
    if (l.find("cool-down") != std::string_view::npos || l.find("error code 429") != std::string_view::npos ||
        l.find("error code 403") != std::string_view::npos) {
      out.enfriamiento = true;
    }
    if (l.find("OUTDATED") != std::string_view::npos) {
      out.vieja = true;
    }
  }
  return out;
}

std::vector<std::wstring> argumentos_de_clamscan(const std::wstring& base, const std::wstring& temporal,
                                                 const std::wstring& lista, std::chrono::milliseconds por_archivo,
                                                 bool solo_oficial) {
  return {L"--database=" + base,
          L"--tempdir=" + temporal,
          solo_oficial ? std::wstring(L"--official-db-only=yes") : std::wstring(L"--official-db-only=no"),
          L"--fail-if-cvd-older-than=" + std::to_wstring(kDiasBaseVencida),
          L"--alert-encrypted=yes",
          L"--alert-exceeds-max=yes",
          L"--allmatch=yes",
          L"--max-filesize=4000M",
          L"--max-scansize=4000M",
          L"--max-scantime=" + std::to_wstring(por_archivo.count()),
          L"--file-list=" + lista};
}

Clave clave_de_problema(Problema problema) {
  switch (problema) {
    case Problema::ninguno:
      return Clave::antivirus_listo;
    case Problema::falta:
      return Clave::antivirus_falta;
    case Problema::huella_distinta:
      return Clave::antivirus_huella_distinta;
    case Problema::sobra_archivo:
      return Clave::antivirus_sobra_archivo;
    case Problema::sin_base:
      return Clave::antivirus_sin_base;
    case Problema::base_vencida:
      return Clave::antivirus_base_vencida;
    case Problema::sin_memoria:
      return Clave::antivirus_sin_memoria;
    case Problema::un_nucleo_en_voz:
      return Clave::antivirus_un_nucleo_en_voz;
    case Problema::sin_caja:
      return Clave::antivirus_sin_caja;
    case Problema::fallo:
      return Clave::antivirus_fallo;
    default:
      break;
  }
  return Clave::antivirus_fallo;
}

}
