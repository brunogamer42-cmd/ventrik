#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "common/protocol/directorio_lista.h"
#include "common/protocol/marcos.h"
#include "common/textos.h"
#include "directorio_fichas_de_prueba.h"
#include "directorio_mensajes_de_prueba.h"
#include "directory/base_directorio.h"
#include "directory/consultas_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using directorio_de_prueba::anotada_directa;
using directorio_de_prueba::cuerpo_de;
using directorio_de_prueba::ficha_maxima;
using directorio_de_prueba::huella_de;
using directorio_de_prueba::ip;
using std::chrono::seconds;

namespace {
constexpr std::uint64_t kMs = 1700000000000ULL;

OpcionesDirectorio opciones_amplias() {
  OpcionesDirectorio opciones;
  opciones.nuevas_por_segundo = 1000000;
  opciones.nuevas_por_ip_por_minuto = 1000000;
  opciones.bytes_de_pendientes = 16777216;
  opciones.pendientes_en_total = 1000;
  return opciones;
}

struct Montaje {
  explicit Montaje(const OpcionesDirectorio& dadas, std::size_t fichas) : opciones(dadas) {
    const auto elegida = [&](std::size_t n) { return std::string("203.0.113.") + std::to_string(n + 1) + ":50000"; };
    for (std::size_t i = 0; i < fichas; ++i) {
      protocolo::DirectorioAnotar pedido;
      pedido.ficha = anotada_directa();
      pedido.ficha.ficha = ficha_maxima();
      const auto origen = ip(elegida(i).c_str());
      const auto eleccion = elegir_camino(pedido.ficha, origen, donde);
      REQUIRE_FALSE(eleccion.negativa.has_value());
      const auto respuesta = libro.anotar(pedido, huella_de(static_cast<std::uint8_t>(i + 10)), origen, 12, eleccion, ahora);
      REQUIRE(std::holds_alternative<protocolo::DirectorioAnotado>(respuesta));
    }
    for (const auto& pendiente : libro.por_comprobar(ahora, fichas + 1)) {
      libro.comprobada(pendiente.huella, true, ahora);
    }
    REQUIRE(libro.listadas() == fichas);
  }

  OpcionesDirectorio opciones;
  Instante arranque = Reloj::now();
  Instante ahora = arranque + seconds(400);
  Huella huella = huella_de(1);
  DondeEstoy donde;
  Libro libro{opciones, arranque};
  TopesDeLista listas{opciones, arranque};
  TopesDeConsultas consultas{opciones};
  relay::PruebasDePuerto pruebas{opciones.pruebas, arranque};
  std::unique_ptr<BaseDirectorio> base = BaseDirectorio::abrir(L"");
  RegistroDelDirectorio registro{elegir_idioma("es"), [](const std::string&) {}};
  servidor::Proteccion proteccion{opciones.proteccion};
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base.get(), registro, proteccion, donde, kMs, false};
};

std::vector<protocolo::Marco> marcos_de(const ConsultaDirectorio& consulta) {
  protocolo::Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos = consulta.conexion.por_enviar();
  std::vector<protocolo::Marco> marcos;
  while (!datos.empty()) {
    auto marco = ensamblador.siguiente(datos);
    if (!marco) {
      break;
    }
    marcos.push_back(*marco);
  }
  return marcos;
}

std::optional<protocolo::DirectorioNegado> negado_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_negado)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioNegado>(marcos[0].cuerpo);
}

void consulta_desde(ConsultaDirectorio& consulta, std::uint8_t dificultad = 0) {
  consulta.saludada = true;
  consulta.version = 12;
  consulta.tarea = Tarea::lista;
  consulta.dificultad = dificultad;
}

protocolo::Marco pedido_de_lista(std::uint64_t version, std::uint64_t prueba = 0) {
  protocolo::DirectorioPedirLista mensaje;
  mensaje.version = version;
  mensaje.prueba_de_trabajo = prueba;
  protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_pedir_lista);
  marco.cuerpo = cuerpo_de(mensaje);
  return marco;
}
}

TEST_CASE("RecienArrancadoNoMandaLista") {
  Montaje montaje(opciones_amplias(), 3);
  ConsultaDirectorio consulta(1, ip("203.0.113.200:50000"));
  consulta_desde(consulta);
  pedir_lista(consulta, pedido_de_lista(0), montaje.contexto, montaje.arranque + seconds(10));
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->pedido == protocolo::TipoMensaje::directorio_pedir_lista);
  CHECK(negado->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(negado->segundos_de_espera >= 349);
  CHECK(negado->segundos_de_espera <= 351);
  CHECK(consulta.foto.get() == nullptr);
  CHECK(consulta.conexion.despedida());
}

TEST_CASE("ListaMismaVersionSinCambios") {
  Montaje montaje(opciones_amplias(), 3);
  const auto foto = montaje.libro.foto(montaje.ahora, kMs);
  REQUIRE(foto.get() != nullptr);
  ConsultaDirectorio consulta(1, ip("203.0.113.200:50000"));
  consulta_desde(consulta);
  pedir_lista(consulta, pedido_de_lista(foto->version), montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(consulta);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_sin_cambios));
  const auto sin_cambios = protocolo::leer_mensaje<protocolo::DirectorioSinCambios>(marcos[0].cuerpo);
  REQUIRE(sin_cambios.has_value());
  CHECK(sin_cambios->version == foto->version);
  CHECK(consulta.conexion.despedida());
  CHECK(consulta.foto.get() == nullptr);
}

TEST_CASE("SinCambiosNoPidePruebaDeTrabajo") {
  Montaje montaje(opciones_amplias(), 3);
  const auto foto = montaje.libro.foto(montaje.ahora, kMs);
  REQUIRE(foto.get() != nullptr);
  ConsultaDirectorio con_version(1, ip("203.0.113.200:50000"));
  consulta_desde(con_version, 20);
  pedir_lista(con_version, pedido_de_lista(foto->version, 0), montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(con_version);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_sin_cambios));
  ConsultaDirectorio sin_version(1, ip("203.0.113.201:50000"));
  consulta_desde(sin_version, 20);
  pedir_lista(sin_version, pedido_de_lista(0, 0), montaje.contexto, montaje.ahora);
  const auto negado = negado_de(sin_version);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::prueba_de_trabajo);
  CHECK(sin_version.foto.get() == nullptr);
}

TEST_CASE("ListaSePartePorPartes") {
  Montaje montaje(opciones_amplias(), 100);
  ConsultaDirectorio consulta(1, ip("203.0.113.200:50000"));
  consulta_desde(consulta);
  pedir_lista(consulta, pedido_de_lista(0), montaje.contexto, montaje.ahora);
  REQUIRE(consulta.foto.get() != nullptr);
  const std::size_t total = consulta.foto->marcos.size();
  REQUIRE(total >= 3);
  const auto marcos = marcos_de(consulta);
  REQUIRE_FALSE(marcos.empty());
  CHECK(marcos.size() < total);
  CHECK(consulta.siguiente_parte == marcos.size());
  CHECK_FALSE(consulta.conexion.despedida());
  CHECK_FALSE(consulta.conexion.cortada());
  protocolo::ArmadoDeLista armado{protocolo::ReglasDeEnlace{}};
  for (const auto& marco : marcos) {
    CHECK(marco.tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_parte_de_lista));
    CHECK(armado.agregar(marco.cuerpo));
  }
  CHECK_FALSE(armado.completa());
  CHECK(armado.version() == consulta.foto->version);
  const std::size_t antes = consulta.conexion.por_enviar().size();
  const std::size_t parte_antes = consulta.siguiente_parte;
  seguir_lista(consulta);
  CHECK(consulta.conexion.por_enviar().size() == antes);
  CHECK(consulta.siguiente_parte == parte_antes);
}

TEST_CASE("ListaChicaSeMandaEntera") {
  Montaje montaje(opciones_amplias(), 3);
  ConsultaDirectorio consulta(1, ip("203.0.113.200:50000"));
  consulta_desde(consulta);
  pedir_lista(consulta, pedido_de_lista(0), montaje.contexto, montaje.ahora);
  REQUIRE(consulta.foto.get() != nullptr);
  const auto marcos = marcos_de(consulta);
  CHECK(marcos.size() == consulta.foto->marcos.size());
  CHECK(consulta.siguiente_parte == consulta.foto->marcos.size());
  CHECK(consulta.conexion.despedida());
  protocolo::ArmadoDeLista armado{protocolo::ReglasDeEnlace{}};
  for (const auto& marco : marcos) {
    CHECK(armado.agregar(marco.cuerpo));
  }
  CHECK(armado.completa());
  CHECK(armado.soltar().size() == 3);
}

TEST_CASE("ListaTerceraVezEsDemasiadoRapido") {
  Montaje montaje(opciones_amplias(), 3);
  for (int vez = 0; vez < 2; ++vez) {
    ConsultaDirectorio consulta(1, ip("203.0.113.200:50000"));
    consulta_desde(consulta);
    pedir_lista(consulta, pedido_de_lista(0), montaje.contexto, montaje.ahora + seconds(vez));
    CHECK(consulta.foto.get() != nullptr);
    CHECK_FALSE(negado_de(consulta).has_value());
  }
  ConsultaDirectorio tercera(1, ip("203.0.113.200:50000"));
  consulta_desde(tercera);
  pedir_lista(tercera, pedido_de_lista(0), montaje.contexto, montaje.ahora + seconds(2));
  const auto negado = negado_de(tercera);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(negado->segundos_de_espera > 0);
  CHECK(tercera.foto.get() == nullptr);
  ConsultaDirectorio otra_ip(1, ip("203.0.113.201:50000"));
  consulta_desde(otra_ip);
  pedir_lista(otra_ip, pedido_de_lista(0), montaje.contexto, montaje.ahora + seconds(2));
  CHECK(otra_ip.foto.get() != nullptr);
}

TEST_CASE("ListaSinLugarEsperaDiez") {
  auto opciones = opciones_amplias();
  opciones.listas_a_la_vez = 1;
  Montaje montaje(opciones, 3);
  ConsultaDirectorio primera(1, ip("203.0.113.200:50000"));
  consulta_desde(primera);
  pedir_lista(primera, pedido_de_lista(0), montaje.contexto, montaje.ahora);
  REQUIRE(primera.foto.get() != nullptr);
  ConsultaDirectorio segunda(1, ip("203.0.113.201:50000"));
  consulta_desde(segunda);
  pedir_lista(segunda, pedido_de_lista(0), montaje.contexto, montaje.ahora);
  const auto negado = negado_de(segunda);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(negado->segundos_de_espera == 10);
  CHECK(segunda.foto.get() == nullptr);
  montaje.consultas.terminar_lista();
  ConsultaDirectorio tercera(1, ip("203.0.113.202:50000"));
  consulta_desde(tercera);
  pedir_lista(tercera, pedido_de_lista(0), montaje.contexto, montaje.ahora);
  CHECK(tercera.foto.get() != nullptr);
}
