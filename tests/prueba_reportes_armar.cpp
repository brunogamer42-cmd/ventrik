#include <ostream>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "client/reportes.h"
#include "common/protocol/pedidos.h"
#include "common/texto.h"
#include "common/utf.h"

using ventrik::Clave;
using ventrik::cliente::Frecuencia;
using ventrik::cliente::FormularioDeReporte;
using ventrik::cliente::Secreto;
using ventrik::cliente::armar_reporte;
using ventrik::cliente::guardar_como_pendiente;
using ventrik::cliente::sacar_invisibles;
using ventrik::cliente::texto_del_reporte;
using ventrik::protocolo::DatosTecnicos;
using ventrik::protocolo::DirectorioMandarReporte;
using ventrik::protocolo::TipoDeReporte;

namespace {
DatosTecnicos datos_de_prueba() {
  DatosTecnicos datos;
  datos.version = ventrik::kVersionPrograma;
  datos.windows = "10.0.19045 64 bits";
  datos.procesador = "Procesador de prueba";
  datos.memoria_mb = 4096;
  datos.registro = "2026-11-30 14:05  Ventrik arranco.";
  return datos;
}

Secreto secreto_de_prueba() {
  Secreto secreto{};
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(i + 1);
  }
  return secreto;
}

FormularioDeReporte formulario_de(const std::string& que_paso) {
  FormularioDeReporte formulario;
  formulario.que_paso = que_paso;
  return formulario;
}

}  // namespace

TEST_CASE("TextoVacioNoSeArma") {
  const auto es = ventrik::elegir_idioma("es");
  const DatosTecnicos datos = datos_de_prueba();
  const Secreto secreto = secreto_de_prueba();
  CHECK_FALSE(armar_reporte(formulario_de(""), datos, es, secreto).has_value());
  CHECK_FALSE(armar_reporte(formulario_de("   \n  "), datos, es, secreto).has_value());
  CHECK_FALSE(armar_reporte(formulario_de("\xE2\x80\x8B\xEF\xB8\x8F"), datos, es, secreto).has_value());
  CHECK(texto_del_reporte(formulario_de("  "), es).empty());
  CHECK(armar_reporte(formulario_de("Se corta"), datos, es, secreto).has_value());
}

TEST_CASE("SinDatosNoLlevaRegistro") {
  const auto es = ventrik::elegir_idioma("es");
  FormularioDeReporte formulario = formulario_de("Se corta la voz");
  formulario.datos = false;
  const auto sin = armar_reporte(formulario, datos_de_prueba(), es, secreto_de_prueba());
  REQUIRE(sin.has_value());
  CHECK_FALSE(sin->datos.has_value());
  CHECK(sin->prueba_de_trabajo == 0);
  CHECK(sin->secreto == secreto_de_prueba());
  formulario.datos = true;
  const auto con = armar_reporte(formulario, datos_de_prueba(), es, secreto_de_prueba());
  REQUIRE(con.has_value());
  REQUIRE(con->datos.has_value());
  CHECK(con->datos->registro == datos_de_prueba().registro);
  CHECK(con->datos->memoria_mb == 4096);
}


TEST_CASE("PendienteValidaIdaYVuelta") {
  const auto es = ventrik::elegir_idioma("es");
  FormularioDeReporte formulario = formulario_de("Se corta la voz");
  formulario.contacto = "yo@example.com";
  const auto reporte = armar_reporte(formulario, datos_de_prueba(), es, secreto_de_prueba());
  REQUIRE(reporte.has_value());
  const auto guardado = guardar_como_pendiente(*reporte, 123456);
  REQUIRE(guardado.has_value());
  CHECK(guardado->estado == ventrik::cliente::EstadoLocalDeReporte::pendiente);
  CHECK(guardado->secreto == secreto_de_prueba());
  CHECK(guardado->tipo == TipoDeReporte::algo_anda_mal);
  CHECK(guardado->creado_ms == 123456);
  CHECK(guardado->intentos == 0);
  CHECK(guardado->numero == 0);
  CHECK(guardado->ultimo_estado == ventrik::protocolo::EstadoDeReporte::desconocido);
  const auto leido = ventrik::protocolo::leer_mensaje<DirectorioMandarReporte>(guardado->cuerpo);
  REQUIRE(leido.has_value());
  CHECK(leido->texto == reporte->texto);
  CHECK(leido->contacto == "yo@example.com");
  CHECK(leido->prueba_de_trabajo == 0);
  REQUIRE(leido->datos.has_value());
  CHECK(leido->datos->registro == datos_de_prueba().registro);

  DirectorioMandarReporte con_prueba = *reporte;
  con_prueba.prueba_de_trabajo = 99;
  const auto otro = guardar_como_pendiente(con_prueba, 1);
  REQUIRE(otro.has_value());
  const auto releido = ventrik::protocolo::leer_mensaje<DirectorioMandarReporte>(otro->cuerpo);
  REQUIRE(releido.has_value());
  CHECK(releido->prueba_de_trabajo == 0);

  DirectorioMandarReporte vacio = *reporte;
  vacio.texto.clear();
  CHECK_FALSE(guardar_como_pendiente(vacio, 1).has_value());
}

TEST_CASE("ContactoConInvisiblesSeLimpia") {
  const auto es = ventrik::elegir_idioma("es");
  FormularioDeReporte formulario = formulario_de("Se corta la voz");
  formulario.contacto = std::string("a\xE2\x80\x8B") + "@b.c" + "\xEF\xB8\x8F";
  const auto reporte = armar_reporte(formulario, datos_de_prueba(), es, secreto_de_prueba());
  REQUIRE(reporte.has_value());
  CHECK(reporte->contacto == "a@b.c");
  formulario.contacto = std::string(200, 'x');
  const auto larga = armar_reporte(formulario, datos_de_prueba(), es, secreto_de_prueba());
  REQUIRE(larga.has_value());
  CHECK(larga->contacto.size() == ventrik::protocolo::kMaximoBytesContacto);
  formulario.contacto.clear();
  const auto sin = armar_reporte(formulario, datos_de_prueba(), es, secreto_de_prueba());
  REQUIRE(sin.has_value());
  CHECK(sin->contacto.empty());
}
