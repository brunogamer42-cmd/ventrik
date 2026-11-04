#include "common/antivirus/antivirus.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <mbedtls/bignum.h>
#include <mbedtls/md5.h>
#include <miniz.h>

namespace ventrik::antivirus {
namespace {

constexpr char kClaveClamav[] =
    "118640995551645342603070001658453189751527774412027743746599405743243142607464144767361060640655844749760788890022"
    "283424922762488917565551002467771109669598189410434699034532232228621591089508178591428456220796841621637175567590"
    "476666928698770143328137383952820383197532047771780196576957695822641224262693037";
constexpr mbedtls_mpi_sint kExponenteClamav = 100001027;
constexpr std::uint64_t kSegundosPorDia = 86400;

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

bool es_letra_de_firma(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/';
}

int valor_de_firma(char c) {
  if (c >= 'a' && c <= 'z') {
    return c - 'a';
  }
  if (c >= 'A' && c <= 'Z') {
    return c - 'A' + 26;
  }
  if (c >= '0' && c <= '9') {
    return c - '0' + 52;
  }
  if (c == '+') {
    return 62;
  }
  if (c == '/') {
    return 63;
  }
  return -1;
}

std::string_view info_de_base(protocolo::BaseDeVirus cual) {
  switch (cual) {
    case protocolo::BaseDeVirus::principal:
      return "main.info";
    case protocolo::BaseDeVirus::diaria:
      return "daily.info";
    case protocolo::BaseDeVirus::bytecode:
      return "bytecode.info";
    default:
      break;
  }
  return std::string_view();
}

std::optional<std::size_t> largo_de_cabecera_gzip(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 10 || datos[0] != 0x1F || datos[1] != 0x8B || datos[2] != 8) {
    return std::nullopt;
  }
  const std::uint8_t flg = datos[3];
  if ((flg & 0xE0) != 0) {
    return std::nullopt;
  }
  std::size_t pos = 10;
  const auto saltar_hasta_cero = [&datos, &pos]() -> bool {
    for (std::size_t i = pos; i < datos.size(); ++i) {
      if (datos[i] == 0) {
        pos = i + 1;
        return true;
      }
    }
    return false;
  };
  if ((flg & 0x04) != 0) {
    if (datos.size() - pos < 2) {
      return std::nullopt;
    }
    const std::size_t xlen = static_cast<std::size_t>(datos[pos]) | (static_cast<std::size_t>(datos[pos + 1]) << 8);
    pos += 2;
    if (datos.size() - pos < xlen) {
      return std::nullopt;
    }
    pos += xlen;
  }
  if ((flg & 0x08) != 0 && !saltar_hasta_cero()) {
    return std::nullopt;
  }
  if ((flg & 0x10) != 0 && !saltar_hasta_cero()) {
    return std::nullopt;
  }
  if ((flg & 0x02) != 0) {
    if (datos.size() - pos < 2) {
      return std::nullopt;
    }
    pos += 2;
  }
  if (pos > datos.size()) {
    return std::nullopt;
  }
  return pos;
}

bool es_impreso(char c) {
  return static_cast<unsigned char>(c) >= 0x20 && static_cast<unsigned char>(c) <= 0x7E;
}

bool es_visible(char c) {
  return static_cast<unsigned char>(c) >= 0x21 && static_cast<unsigned char>(c) <= 0x7E;
}

bool info_coincide(std::string_view linea, const CabeceraCvd& cabecera) {
  if (linea.empty() || linea.size() > 512 || !std::all_of(linea.begin(), linea.end(), es_impreso)) {
    return false;
  }
  std::array<std::string_view, 9> campos{};
  std::size_t inicio = 0;
  for (std::size_t i = 0; i < 8; ++i) {
    const std::size_t fin = linea.find(':', inicio);
    if (fin == std::string_view::npos) {
      return false;
    }
    campos[i] = linea.substr(inicio, fin - inicio);
    inicio = fin + 1;
  }
  campos[8] = linea.substr(inicio);
  const auto version = numero(campos[2], 9);
  const auto firmas = numero(campos[3], 9);
  const auto nivel = numero(campos[4], 9);
  const auto segundos = numero(campos[8], 12);
  return campos[0] == "ClamAV-VDB" && version && firmas && nivel && segundos && *version == cabecera.version &&
         *firmas == cabecera.firmas && *nivel == cabecera.nivel && *segundos == cabecera.fecha_s;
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

std::optional<std::vector<std::string_view>> dividir_lineas(std::string_view texto, std::size_t maximo) {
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
    if (lineas.size() >= maximo) {
      return std::nullopt;
    }
    lineas.push_back(linea);
    pos = fin + 1;
  }
  return lineas;
}

using MapaDeRutas = std::map<std::string, std::size_t, std::less<>>;

std::optional<MapaDeRutas> mapa_de_rutas(const std::vector<std::wstring>& rutas) {
  MapaDeRutas mapa;
  for (std::size_t i = 0; i < rutas.size(); ++i) {
    std::string ruta;
    ruta.reserve(rutas[i].size());
    for (const wchar_t c : rutas[i]) {
      if (c < 0x20 || c > 0x7E) {
        return std::nullopt;
      }
      ruta.push_back(static_cast<char>(c));
    }
    if (!mapa.emplace(std::move(ruta), i).second) {
      return std::nullopt;
    }
  }
  return mapa;
}

struct EstadoRuta {
  int ok_cnt = 0;
  bool encontrado = false;
  bool no_se_pudo = false;
  bool tiene_firma = false;
  std::string firma;
};

enum class LineaDeRuta : std::uint8_t { cuenta, no_cuenta, mala };

LineaDeRuta leer_linea_de_ruta(std::string_view linea, const MapaDeRutas& rutas, std::vector<EstadoRuta>& estados) {
  const std::size_t sep = linea.find(": ");
  if (sep == std::string_view::npos) {
    return LineaDeRuta::mala;
  }
  const std::string_view ruta = linea.substr(0, sep);
  const std::string_view resto = linea.substr(sep + 2);
  const auto it = rutas.find(ruta);
  if (it == rutas.end()) {
    return LineaDeRuta::mala;
  }
  EstadoRuta& est = estados[it->second];
  if (resto == "OK" || resto == "Empty file") {
    ++est.ok_cnt;
    return LineaDeRuta::cuenta;
  }
  const bool es_encontrado = resto.size() >= 6 && resto.substr(resto.size() - 6) == " FOUND";
  const bool es_error = !es_encontrado && resto.size() >= 6 && resto.substr(resto.size() - 6) == " ERROR";
  if (es_encontrado) {
    const std::string_view nombre = resto.substr(0, resto.size() - 6);
    if (nombre.empty() || nombre.size() > kMaximoFirma || !std::all_of(nombre.begin(), nombre.end(), es_impreso)) {
      return LineaDeRuta::mala;
    }
    if (nombre.rfind("Heuristics.Limits.Exceeded", 0) == 0 || nombre.rfind("Heuristics.Encrypted", 0) == 0) {
      est.no_se_pudo = true;
    } else if (!est.tiene_firma) {
      est.firma.assign(nombre.begin(), nombre.end());
      est.tiene_firma = true;
    }
    const bool repetida = est.encontrado;
    est.encontrado = true;
    return repetida ? LineaDeRuta::no_cuenta : LineaDeRuta::cuenta;
  }
  if (es_error) {
    est.no_se_pudo = true;
    return LineaDeRuta::cuenta;
  }
  return LineaDeRuta::mala;
}

bool leer_linea_de_resumen(std::string_view linea, ResumenDeClamscan& resumen, bool& kv_ok, bool& engine_ok,
                           bool& files_ok) {
  const std::size_t sep = linea.find(": ");
  if (sep == std::string_view::npos) {
    return false;
  }
  const std::string_view clave = linea.substr(0, sep);
  const std::string_view valor = linea.substr(sep + 2);
  if (clave == "Known viruses") {
    const auto opt = numero(valor, 9);
    if (kv_ok || !opt) {
      return false;
    }
    resumen.firmas = static_cast<std::uint32_t>(*opt);
    kv_ok = true;
    return true;
  }
  if (clave == "Engine version") {
    if (engine_ok || valor.empty() || valor.size() > 32 || !std::all_of(valor.begin(), valor.end(), es_visible)) {
      return false;
    }
    resumen.motor.assign(valor.begin(), valor.end());
    engine_ok = true;
    return true;
  }
  if (clave == "Scanned files") {
    const auto opt = numero(valor, 9);
    if (files_ok || !opt) {
      return false;
    }
    resumen.archivos = static_cast<std::uint32_t>(*opt);
    files_ok = true;
    return true;
  }
  return clave == "Scanned directories" || clave == "Infected files" || clave == "Total errors" ||
         clave == "Data scanned" || clave == "Data read" || clave == "Time" || clave == "Start Date" ||
         clave == "End Date";
}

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
  if (campos[6].empty() || campos[6].size() > 512 ||
      !std::all_of(campos[6].begin(), campos[6].end(), es_letra_de_firma)) {
    return std::nullopt;
  }
  if (campos[7].empty() || campos[7].size() > 64 || !std::all_of(campos[7].begin(), campos[7].end(), es_visible)) {
    return std::nullopt;
  }
  cab.version = static_cast<std::uint32_t>(*version);
  cab.firmas = static_cast<std::uint32_t>(*firmas);
  cab.nivel = static_cast<std::uint32_t>(*nivel);
  cab.fecha_s = *segundos;
  cab.firma.assign(campos[6].begin(), campos[6].end());
  return cab;
}

bool firma_de_cvd_valida(std::string_view firma, const std::array<std::uint8_t, 16>& md5) {
  if (firma.empty() || firma.size() > 512) {
    return false;
  }
  mbedtls_mpi n;
  mbedtls_mpi e;
  mbedtls_mpi c;
  mbedtls_mpi p;
  mbedtls_mpi_init(&n);
  mbedtls_mpi_init(&e);
  mbedtls_mpi_init(&c);
  mbedtls_mpi_init(&p);
  const auto liberar = gsl::finally([&] {
    mbedtls_mpi_free(&n);
    mbedtls_mpi_free(&e);
    mbedtls_mpi_free(&c);
    mbedtls_mpi_free(&p);
  });
  if (mbedtls_mpi_read_string(&n, 10, kClaveClamav) != 0 || mbedtls_mpi_lset(&e, kExponenteClamav) != 0 ||
      mbedtls_mpi_lset(&c, 0) != 0) {
    return false;
  }
  for (auto letra = firma.rbegin(); letra != firma.rend(); ++letra) {
    const int valor = valor_de_firma(*letra);
    if (valor < 0 || mbedtls_mpi_shift_l(&c, 6) != 0 ||
        mbedtls_mpi_add_int(&c, &c, static_cast<mbedtls_mpi_sint>(valor)) != 0) {
      return false;
    }
  }
  if (mbedtls_mpi_exp_mod(&p, &c, &e, &n, nullptr) != 0 || mbedtls_mpi_bitlen(&p) > 128u) {
    return false;
  }
  std::array<std::uint8_t, 16> bytes{};
  if (mbedtls_mpi_write_binary(&p, bytes.data(), bytes.size()) != 0) {
    return false;
  }
  return bytes == md5;
}

std::optional<InfoDelCvd> base_dentro_del_cvd(gsl::span<const std::uint8_t> comprimido) {
  const auto inicio = largo_de_cabecera_gzip(comprimido);
  if (!inicio) {
    return std::nullopt;
  }
  const auto entrada = comprimido.subspan(*inicio, std::min(kBytesParaBuscarLaBase, comprimido.size() - *inicio));
  std::vector<std::uint8_t> tar(kBytesParaBuscarLaBase);
  auto descompresor = std::make_unique<tinfl_decompressor>();
  tinfl_init(descompresor.get());
  std::size_t largo_entrada = entrada.size();
  std::size_t producidos = tar.size();
  const tinfl_status estado =
      tinfl_decompress(descompresor.get(), entrada.data(), &largo_entrada, tar.data(), tar.data(), &producidos,
                       TINFL_FLAG_HAS_MORE_INPUT | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  if (estado < 0 || producidos > tar.size()) {
    return std::nullopt;
  }
  const gsl::span<const std::uint8_t> salida = gsl::span<const std::uint8_t>(tar).first(producidos);
  std::size_t lugar = 0;
  for (int encabezados = 0; encabezados < 64 && salida.size() - lugar >= 512; ++encabezados) {
    const auto bloque = salida.subspan(lugar, 512);
    std::size_t fin_nombre = 0;
    while (fin_nombre < 100 && bloque[fin_nombre] != 0) {
      if (bloque[fin_nombre] < 0x21 || bloque[fin_nombre] > 0x7E) {
        return std::nullopt;
      }
      ++fin_nombre;
    }
    if (fin_nombre == 0 || fin_nombre == 100) {
      return std::nullopt;
    }
    std::size_t pos = 124;
    while (pos < 136 && bloque[pos] == ' ') {
      ++pos;
    }
    std::uint64_t tamano = 0;
    std::size_t digitos = 0;
    while (pos < 136 && digitos < 11 && bloque[pos] >= '0' && bloque[pos] <= '7') {
      tamano = tamano * 8 + static_cast<std::uint64_t>(bloque[pos] - '0');
      ++pos;
      ++digitos;
    }
    if (digitos == 0) {
      return std::nullopt;
    }
    for (; pos < 136; ++pos) {
      if (bloque[pos] != ' ' && bloque[pos] != 0) {
        return std::nullopt;
      }
    }
    const std::string_view nombre(reinterpret_cast<const char*>(bloque.data()), fin_nombre);
    if (nombre.size() >= 6 && nombre.compare(nombre.size() - 5, 5, ".info") == 0) {
      const std::uint64_t mirar = std::min<std::uint64_t>(tamano, 1024);
      if (mirar > static_cast<std::uint64_t>(salida.size() - lugar - 512)) {
        return std::nullopt;
      }
      const auto contenido = salida.subspan(lugar + 512, static_cast<std::size_t>(mirar));
      std::size_t fin_linea = 0;
      while (fin_linea < contenido.size() && contenido[fin_linea] != '\n') {
        ++fin_linea;
      }
      if (fin_linea == contenido.size()) {
        return std::nullopt;
      }
      if (fin_linea > 0 && contenido[fin_linea - 1] == '\r') {
        --fin_linea;
      }
      InfoDelCvd info;
      info.nombre.assign(nombre.begin(), nombre.end());
      info.primera_linea.assign(reinterpret_cast<const char*>(contenido.data()), fin_linea);
      return info;
    }
    const std::uint64_t avance = 512 + ((tamano + 511) / 512) * 512;
    if (avance > static_cast<std::uint64_t>(salida.size() - lugar)) {
      return std::nullopt;
    }
    lugar += static_cast<std::size_t>(avance);
  }
  return std::nullopt;
}

bool cvd_es_oficial(const CabeceraCvd& cabecera, const std::array<std::uint8_t, 16>& md5_del_resto,
                    gsl::span<const std::uint8_t> inicio_del_resto, protocolo::BaseDeVirus cual) {
  if (md5_del_resto != cabecera.md5 || !firma_de_cvd_valida(cabecera.firma, md5_del_resto)) {
    return false;
  }
  const std::string_view esperado = info_de_base(cual);
  const auto info = base_dentro_del_cvd(inicio_del_resto);
  return !esperado.empty() && info && info->nombre == esperado && info_coincide(info->primera_linea, cabecera);
}

std::optional<CabeceraCvd> verificar_cvd(gsl::span<const std::uint8_t> contenido, protocolo::BaseDeVirus cual) {
  if (contenido.size() <= kBytesCabeceraCvd || contenido.size() > kMaximoBytesBase) {
    return std::nullopt;
  }
  auto cabecera = leer_cabecera_cvd(contenido.first(kBytesCabeceraCvd));
  if (!cabecera) {
    return std::nullopt;
  }
  const auto resto = contenido.subspan(kBytesCabeceraCvd);
  std::array<std::uint8_t, 16> md5{};
  if (mbedtls_md5(resto.data(), resto.size(), md5.data()) != 0 || !cvd_es_oficial(*cabecera, md5, resto, cual)) {
    return std::nullopt;
  }
  return cabecera;
}

bool se_puede_instalar(const CabeceraCvd& nueva, const std::optional<CabeceraCvd>& instalada, protocolo::BaseDeVirus cual,
                       std::uint64_t ahora_s) {
  if (cual == protocolo::BaseDeVirus::diaria && ahora_s > nueva.fecha_s &&
      (ahora_s - nueva.fecha_s) / kSegundosPorDia >= kDiasBaseVencida) {
    return false;
  }
  return !instalada || nueva.version >= instalada->version;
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
  const auto rutas_ascii = mapa_de_rutas(rutas);
  if (!rutas_ascii) {
    return std::nullopt;
  }
  const std::size_t maximo = 4u * rutas.size() + 64u;
  std::size_t contadas = 0;
  std::vector<EstadoRuta> estados(rutas.size());
  bool en_resumen = false;
  ResumenDeClamscan resumen{};
  bool kv_ok = false;
  bool engine_ok = false;
  bool files_ok = false;
  std::size_t pos = 0;
  while (pos < salida.size()) {
    const std::size_t fin = salida.find('\n', pos);
    const std::size_t largo = fin == std::string_view::npos ? salida.size() - pos : fin - pos;
    std::string_view linea = salida.substr(pos, largo);
    if (!linea.empty() && linea.back() == '\r') {
      linea.remove_suffix(1);
    }
    pos = fin == std::string_view::npos ? salida.size() : fin + 1;
    if (linea.size() > 8192) {
      return std::nullopt;
    }
    bool cuenta = true;
    if (!linea.empty()) {
      if (linea == "----------- SCAN SUMMARY -----------") {
        if (en_resumen) {
          return std::nullopt;
        }
        en_resumen = true;
      } else if (!en_resumen) {
        const LineaDeRuta tipo = leer_linea_de_ruta(linea, *rutas_ascii, estados);
        if (tipo == LineaDeRuta::mala) {
          return std::nullopt;
        }
        cuenta = tipo == LineaDeRuta::cuenta;
      } else if (!leer_linea_de_resumen(linea, resumen, kv_ok, engine_ok, files_ok)) {
        return std::nullopt;
      }
    }
    if (cuenta) {
      ++contadas;
      if (contadas > maximo) {
        return std::nullopt;
      }
    }
  }
  if (!en_resumen || !kv_ok || !engine_ok || !files_ok || static_cast<std::size_t>(resumen.archivos) > rutas.size()) {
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
  const auto lineas = dividir_lineas(salida, 4000u);
  if (!lineas) {
    return std::nullopt;
  }
  SalidaDeFreshclam out{};
  for (const auto& l : *lineas) {
    if (l.size() > 8192) {
      return std::nullopt;
    }
    for (char c : l) {
      const auto uc = static_cast<unsigned char>(c);
      if (uc != '\t' && (uc < 0x20 || uc == 0x7F)) {
        return std::nullopt;
      }
    }
    const std::size_t prefijo = l.rfind("ERROR:", 0) == 0 ? 6u : l.rfind("LibClamAV Error:", 0) == 0 ? 16u : 0u;
    if (prefijo != 0) {
      ++out.errores;
    }
    if (prefijo != 0 && out.primer_error.empty()) {
      const std::string_view resto = l.substr(prefijo);
      out.primer_error.assign(resto.substr(std::min(resto.find_first_not_of(" \t"), resto.size()), 200));
      std::replace_if(out.primer_error.begin(), out.primer_error.end(), [](char c) { return c < 0x20 || c > 0x7E; },
                      '?');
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
  std::vector<std::wstring> argumentos;
  if (solo_oficial) {
    argumentos.push_back(L"--database=" + base + L"\\daily.cvd");
    argumentos.push_back(L"--database=" + base + L"\\main.cvd");
    argumentos.push_back(L"--database=" + base + L"\\bytecode.cvd");
    argumentos.push_back(L"--official-db-only=yes");
  } else {
    argumentos.push_back(L"--database=" + base);
    argumentos.push_back(L"--official-db-only=no");
  }
  argumentos.push_back(L"--tempdir=" + temporal);
  argumentos.push_back(L"--alert-encrypted=yes");
  argumentos.push_back(L"--alert-exceeds-max=yes");
  argumentos.push_back(L"--allmatch=yes");
  argumentos.push_back(L"--max-filesize=2048M");
  argumentos.push_back(L"--max-scansize=2048M");
  argumentos.push_back(L"--max-scantime=" + std::to_wstring(por_archivo.count()));
  argumentos.push_back(L"--file-list=" + lista);
  return argumentos;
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
