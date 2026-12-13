#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>
#include <sqlite3.h>

#include "common/protocol/bytes.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "common/utf.h"
#include "directory/base_directorio.h"
#include "directory/buzon.h"
#include "directory/consultas_directorio.h"

using namespace ventrik;
using namespace ventrik::directorio;

namespace {

using Bytes = std::vector<std::uint8_t>;
using std::chrono::seconds;

constexpr std::array<std::uint8_t, 32> kDesafio = {0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40,
                                                    0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40,
                                                    0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40};

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

class Cursor {
 public:
  explicit Cursor(gsl::span<const std::uint8_t> datos) : datos_(datos) {}
  bool hay() const { return pos_ < datos_.size(); }
  std::uint8_t u8() { return hay() ? datos_[pos_++] : std::uint8_t{0}; }
  std::uint16_t u16() {
    const auto bajo = u8();
    return static_cast<std::uint16_t>(bajo | (u8() << 8));
  }
  std::uint32_t u32() {
    const auto bajo = u16();
    return static_cast<std::uint32_t>(bajo) | (static_cast<std::uint32_t>(u16()) << 16);
  }
  Bytes tomar(std::size_t cuantos) {
    cuantos = std::min(cuantos, datos_.size() - pos_);
    Bytes salida(datos_.begin() + static_cast<std::ptrdiff_t>(pos_),
                 datos_.begin() + static_cast<std::ptrdiff_t>(pos_ + cuantos));
    pos_ += cuantos;
    return salida;
  }
  Bytes resto() { return tomar(datos_.size() - pos_); }
  std::string texto(std::size_t cuantos) {
    const auto bytes = tomar(cuantos);
    return std::string(bytes.begin(), bytes.end());
  }

 private:
  gsl::span<const std::uint8_t> datos_;
  std::size_t pos_ = 0;
};

std::unique_ptr<BaseDirectorio>& base_en_memoria() {
  static auto abierta = BaseDirectorio::abrir(L"");
  static unsigned usos = 0;
  if (++usos % 512 == 0) {
    abierta = BaseDirectorio::abrir(L"");
  }
  return abierta;
}

std::wstring ruta_del_archivo() {
  wchar_t carpeta[MAX_PATH + 1] = {};
  const DWORD largo = GetTempPathW(MAX_PATH, carpeta);
  exigir(largo > 0 && largo < MAX_PATH);
  return std::wstring(carpeta, largo) + L"fuzz_buzon_" + std::to_wstring(GetCurrentProcessId()) + L".db";
}

std::unique_ptr<BaseDirectorio>& base_de_archivo() {
  static auto abierta = [] {
    const auto ruta = ruta_del_archivo();
    DeleteFileW(ruta.c_str());
    return BaseDirectorio::abrir(ruta);
  }();
  return abierta;
}

sqlite3* segunda_conexion() {
  static sqlite3* abierta = [] {
    base_de_archivo();
    const auto ruta = ruta_del_archivo();
    const int largo = WideCharToMultiByte(CP_UTF8, 0, ruta.c_str(), static_cast<int>(ruta.size()), nullptr, 0, nullptr, nullptr);
    exigir(largo > 0);
    std::string utf8(static_cast<std::size_t>(largo), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ruta.c_str(), static_cast<int>(ruta.size()), &utf8[0], largo, nullptr, nullptr);
    sqlite3* conexion = nullptr;
    if (sqlite3_open_v2(utf8.c_str(), &conexion, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
      sqlite3_close(conexion);
      return static_cast<sqlite3*>(nullptr);
    }
    sqlite3_busy_timeout(conexion, 0);
    return conexion;
  }();
  return abierta;
}

RegistroDelDirectorio& registro() {
  static RegistroDelDirectorio unico(elegir_idioma("es"), [](const std::string&) {});
  return unico;
}

red::Direccion direccion_de(Cursor& cursor) {
  const std::string texto = "203.0.113." + std::to_string(1 + cursor.u8() % 6) + ":" + std::to_string(1024 + cursor.u16() % 60000);
  auto leida = red::leer_direccion(texto);
  return leida ? *leida : red::Direccion{};
}

struct Montaje {
  OpcionesDirectorio opciones;
  Instante arranque = Instante{} + std::chrono::hours(10);
  Instante ahora = arranque + seconds(400);
  Huella huella{};
  Libro libro{opciones, arranque};
  TopesDeLista listas{opciones, arranque};
  TopesDeConsultas consultas{opciones};
  relay::PruebasDePuerto pruebas{opciones.pruebas, arranque};
  servidor::Proteccion proteccion{opciones.proteccion};
  DondeEstoy donde;
  std::uint64_t ms_de_pared = 1700000000000ULL;
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base_en_memoria().get(), registro(), proteccion, donde, ms_de_pared, false};
  Buzon buzon{opciones};

  Montaje() {
    huella[0] = 7;
    contexto.buzon = &buzon;
  }

  void avanzar(std::uint16_t segundos) {
    ahora += seconds(segundos);
    ms_de_pared += static_cast<std::uint64_t>(segundos) * 1000;
    contexto.ms_de_pared = ms_de_pared;
  }
};

void revisar_salida(const ConsultaDirectorio& consulta, Montaje& m) {
  exigir(consulta.conexion.por_enviar().size() <= relay::kMaximoSalidaConsulta);
  exigir(m.contexto.base->reportes_abiertos() <= kMaximoReportes);
}

void revisar_linea(std::string_view linea) {
  exigir(es_utf8_valido(linea));
  for (const char c : linea) {
    const auto byte = static_cast<std::uint8_t>(c);
    exigir(byte >= 0x20 && byte != 0x7F);
  }
}

Bytes cuerpo_de_reporte(Cursor& cursor, const Montaje& m, std::uint8_t dificultad, bool& armado) {
  armado = false;
  protocolo::DirectorioMandarReporte reporte;
  for (auto& byte : reporte.secreto) {
    byte = cursor.u8();
  }
  reporte.tipo = (cursor.u8() & 1) ? protocolo::TipoDeReporte::tengo_una_idea : protocolo::TipoDeReporte::algo_anda_mal;
  reporte.despues_de_un_cierre = cursor.u8() & 1;
  reporte.texto = cursor.texto(cursor.u8());
  if (cursor.u8() & 1) {
    protocolo::DatosTecnicos datos;
    datos.compilacion = (cursor.u8() & 1) ? protocolo::Compilacion::clasica : protocolo::Compilacion::moderna;
    datos.windows = cursor.texto(cursor.u8() % 80);
    datos.procesador = cursor.texto(cursor.u8() % 80);
    datos.memoria_mb = cursor.u32();
    datos.registro = cursor.texto(cursor.u16() % 600);
    reporte.datos = datos;
  }
  reporte.contacto = cursor.texto(cursor.u8() % 140);
  if (dificultad > 0) {
    for (std::uint64_t prueba = 0; prueba < 256; ++prueba) {
      if (protocolo::prueba_de_trabajo_valida(kDesafio, m.huella, prueba, dificultad)) {
        reporte.prueba_de_trabajo = prueba;
        break;
      }
    }
  }
  protocolo::Escritor escritor;
  escribir(escritor, reporte);
  if (!escritor.ok()) {
    return {};
  }
  armado = true;
  return escritor.datos();
}

std::unique_ptr<ConsultaDirectorio> consulta_nueva(Montaje& m, Cursor& cursor, std::uint8_t dificultad, Tarea tarea) {
  auto consulta = std::make_unique<ConsultaDirectorio>(1, direccion_de(cursor));
  consulta->saludada = true;
  consulta->version = 12;
  consulta->tarea = tarea;
  consulta->desafio = kDesafio;
  consulta->dificultad = dificultad;
  static_cast<void>(m);
  return consulta;
}

void modo_mandar(Cursor& cursor) {
  Montaje m;
  const std::uint8_t dificultad = cursor.u8() & 1;
  const bool estructurado = cursor.u8() & 1;
  const auto repeticiones = 1 + cursor.u8() % 4;
  for (int i = 0; i < repeticiones; ++i) {
    auto consulta = consulta_nueva(m, cursor, dificultad, Tarea::reporte);
    bool armado = false;
    Bytes cuerpo = estructurado ? cuerpo_de_reporte(cursor, m, dificultad, armado) : Bytes{};
    if (!armado) {
      cuerpo = cursor.tomar(cursor.u16() % 4096);
    }
    protocolo::Marco marco;
    marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_mandar_reporte);
    marco.cuerpo = std::move(cuerpo);
    m.avanzar(cursor.u8());
    mandar_reporte(*consulta, marco, m.contexto, m.ahora);
    revisar_salida(*consulta, m);
  }
}

void modo_consultar(Cursor& cursor) {
  Montaje m;
  const auto repeticiones = 1 + cursor.u8() % 4;
  for (int i = 0; i < repeticiones; ++i) {
    auto consulta = consulta_nueva(m, cursor, 0, Tarea::estado);
    protocolo::Marco marco;
    marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_consultar_reportes);
    if (cursor.u8() & 1) {
      protocolo::DirectorioConsultarReportes pedido;
      const std::size_t cuantos = cursor.u8() % 24u;
      for (std::size_t k = 0; k < cuantos; ++k) {
        std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte> secreto{};
        for (auto& byte : secreto) {
          byte = cursor.u8();
        }
        pedido.secretos.push_back(secreto);
      }
      protocolo::Escritor escritor;
      escribir(escritor, pedido);
      marco.cuerpo = escritor.datos();
    } else {
      marco.cuerpo = cursor.tomar(cursor.u16() % 1200);
    }
    m.avanzar(cursor.u8());
    consultar_reportes(*consulta, marco, m.contexto, m.ahora);
    revisar_salida(*consulta, m);
  }
}

std::string orden_de(Cursor& cursor) {
  static const char* const kPalabras[] = {"lista", "list", "ver", "show", "resuelto", "resolved", "ayuda", "help", "VER", " Lista "};
  static const char* const kNumeros[] = {"1", "42", "R-0042", "r-42", "0", "R-", "40-45", "45-40", "1-300", "1-201", "999999999",
                                         "1234567890", "-5", "4x"};
  if (cursor.u8() & 1) {
    return cursor.texto(cursor.u16() % 320);
  }
  std::string linea = kPalabras[cursor.u8() % (sizeof(kPalabras) / sizeof(kPalabras[0]))];
  if (cursor.u8() & 1) {
    linea += ' ';
    linea += kNumeros[cursor.u8() % (sizeof(kNumeros) / sizeof(kNumeros[0]))];
  }
  if (cursor.u8() & 1) {
    linea += cursor.texto(cursor.u8() % 8);
  }
  return linea;
}

void modo_ordenes(Cursor& cursor) {
  const auto idioma = elegir_idioma((cursor.u8() & 1) ? "es" : "en");
  Montaje m;
  auto& base = *m.contexto.base;
  const std::size_t cuantas = 1u + cursor.u8() % 6u;
  for (std::size_t i = 0; i < cuantas; ++i) {
    if (cursor.u8() % 3 == 0) {
      bool armado = false;
      auto consulta = consulta_nueva(m, cursor, 0, Tarea::reporte);
      protocolo::Marco marco;
      marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_mandar_reporte);
      marco.cuerpo = cuerpo_de_reporte(cursor, m, 0, armado);
      m.avanzar(static_cast<std::uint16_t>(900 * (cursor.u8() % 5)));
      mandar_reporte(*consulta, marco, m.contexto, m.ahora);
    }
    const auto linea = orden_de(cursor);
    const auto orden = leer_orden(linea, idioma);
    if (orden.que == OrdenDeConsola::Que::resuelto || orden.que == OrdenDeConsola::Que::ver) {
      exigir(orden.desde > 0 && orden.hasta >= orden.desde && orden.hasta - orden.desde < kMaximoRangoDeOrden);
    }
    if (linea.size() > kMaximoLargoDeOrden) {
      exigir(orden.que == OrdenDeConsola::Que::desconocida);
    }
    ejecutar_orden(orden, base, idioma, 1700000000000ULL + static_cast<std::uint64_t>(cursor.u32()),
                   [](std::string_view salida) { revisar_linea(salida); });
  }
}

void meter_fila(sqlite3* conexion, Cursor& cursor) {
  static constexpr char kInsertar[] =
      "INSERT OR REPLACE INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tecnicos, contacto, tamano) "
      "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12)";
  sqlite3_stmt* sentencia = nullptr;
  if (sqlite3_prepare_v2(conexion, kInsertar, -1, &sentencia, nullptr) != SQLITE_OK) {
    return;
  }
  const auto secreto = cursor.tomar(cursor.u8() % 40);
  sqlite3_bind_blob(sentencia, 1, secreto.data(), static_cast<int>(secreto.size()), SQLITE_TRANSIENT);
  sqlite3_bind_int(sentencia, 2, cursor.u8());
  const auto version = cursor.texto(cursor.u8() % 16);
  sqlite3_bind_text(sentencia, 3, version.data(), static_cast<int>(version.size()), SQLITE_TRANSIENT);
  sqlite3_bind_int(sentencia, 4, cursor.u8());
  sqlite3_bind_int(sentencia, 5, cursor.u8());
  sqlite3_bind_int(sentencia, 6, cursor.u8() % 6);
  sqlite3_bind_int64(sentencia, 7, static_cast<sqlite3_int64>(cursor.u32()) * 3600000);
  sqlite3_bind_int64(sentencia, 8, static_cast<sqlite3_int64>(cursor.u32()) * 3600000);
  const auto texto = cursor.texto(cursor.u16() % 700);
  sqlite3_bind_text(sentencia, 9, texto.data(), static_cast<int>(texto.size()), SQLITE_TRANSIENT);
  const auto tecnicos = cursor.texto(cursor.u8() % 120);
  if (cursor.u8() & 1) {
    sqlite3_bind_null(sentencia, 10);
  } else if (cursor.u8() & 1) {
    sqlite3_bind_blob(sentencia, 10, tecnicos.data(), static_cast<int>(tecnicos.size()), SQLITE_TRANSIENT);
  } else {
    sqlite3_bind_text(sentencia, 10, tecnicos.data(), static_cast<int>(tecnicos.size()), SQLITE_TRANSIENT);
  }
  const auto contacto = cursor.texto(cursor.u8() % 140);
  if (cursor.u8() & 1) {
    sqlite3_bind_null(sentencia, 11);
  } else {
    sqlite3_bind_text(sentencia, 11, contacto.data(), static_cast<int>(contacto.size()), SQLITE_TRANSIENT);
  }
  sqlite3_bind_int64(sentencia, 12, cursor.u32());
  sqlite3_step(sentencia);
  sqlite3_finalize(sentencia);
}

void modo_filas_danadas(Cursor& cursor) {
  auto* conexion = segunda_conexion();
  auto& base = *base_de_archivo();
  if (conexion == nullptr) {
    return;
  }
  sqlite3_exec(conexion, "DELETE FROM reportes", nullptr, nullptr, nullptr);
  const std::size_t filas = 1u + cursor.u8() % 8u;
  for (std::size_t i = 0; i < filas; ++i) {
    meter_fila(conexion, cursor);
  }
  const auto idioma = elegir_idioma((cursor.u8() & 1) ? "es" : "en");
  const auto mostrar = [](std::string_view salida) { revisar_linea(salida); };
  exigir(base.reportes_abiertos() <= kMaximoReportes);
  const auto abiertos = base.ultimos_abiertos(kMaximoLineasDeLista);
  exigir(abiertos.size() <= kMaximoLineasDeLista);
  for (const auto& fila : abiertos) {
    revisar_linea(linea_de_lista(fila, idioma));
    mostrar_reporte(fila, idioma, mostrar);
  }
  for (std::uint32_t numero = 1; numero <= 10; ++numero) {
    if (const auto fila = base.reporte(numero)) {
      exigir(fila->numero == numero);
      revisar_linea(linea_de_lista(*fila, idioma));
      mostrar_reporte(*fila, idioma, mostrar);
    }
  }
  ejecutar_orden(leer_orden("lista", idioma), base, idioma, 1700000000000ULL, mostrar);
  ejecutar_orden(leer_orden("ver 1", idioma), base, idioma, 1700000000000ULL, mostrar);
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t tamano) {
  if (tamano == 0) {
    return 0;
  }
  Cursor cursor(gsl::span<const std::uint8_t>(datos, tamano));
  switch (cursor.u8() % 4) {
    case 0:
      modo_mandar(cursor);
      break;
    case 1:
      modo_consultar(cursor);
      break;
    case 2:
      modo_ordenes(cursor);
      break;
    default:
      modo_filas_danadas(cursor);
      break;
  }
  return 0;
}
