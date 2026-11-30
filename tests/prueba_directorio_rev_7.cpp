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

OpcionesDirectorio opciones_de_lista() {
  OpcionesDirectorio opciones;
  opciones.nuevas_por_segundo = 1000000;
  opciones.nuevas_por_ip_por_minuto = 1000000;
  opciones.bytes_de_pendientes = 16777216;
  opciones.pendientes_en_total = 1000;
  opciones.listas_a_la_vez = 1;
  opciones.listas_por_ip = 2;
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

void consulta_desde(ConsultaDirectorio& consulta) {
  consulta.saludada = true;
  consulta.version = 12;
  consulta.tarea = Tarea::lista;
  consulta.dificultad = 0;
}

protocolo::Marco pedido_de_lista() {
  protocolo::DirectorioPedirLista mensaje;
  mensaje.version = 0;
  mensaje.prueba_de_trabajo = 0;
  protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_pedir_lista);
  marco.cuerpo = cuerpo_de(mensaje);
  return marco;
}
}

TEST_CASE("ListaSinLugarNoGastaElCupoDeLaIp") {
  Montaje montaje(opciones_de_lista(), 3);
  ConsultaDirectorio ocupa(1, ip("203.0.113.200:50000"));
  consulta_desde(ocupa);
  pedir_lista(ocupa, pedido_de_lista(), montaje.contexto, montaje.ahora);
  REQUIRE(ocupa.foto.get() != nullptr);

  for (int vez = 1; vez <= 3; ++vez) {
    ConsultaDirectorio sin_lugar(1, ip("203.0.113.201:50000"));
    consulta_desde(sin_lugar);
    pedir_lista(sin_lugar, pedido_de_lista(), montaje.contexto, montaje.ahora + seconds(vez));
    const auto negado = negado_de(sin_lugar);
    REQUIRE(negado.has_value());
    CHECK(negado->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
    CHECK(negado->segundos_de_espera == 10);
    CHECK(sin_lugar.foto.get() == nullptr);
  }

  montaje.consultas.terminar_lista();
  ConsultaDirectorio con_lugar(1, ip("203.0.113.201:50000"));
  consulta_desde(con_lugar);
  pedir_lista(con_lugar, pedido_de_lista(), montaje.contexto, montaje.ahora + seconds(5));
  CHECK_FALSE(negado_de(con_lugar).has_value());
  CHECK(con_lugar.foto.get() != nullptr);
}

TEST_CASE("ListaRechazadaPorCupoNoOcupaLugar") {
  Montaje montaje(opciones_de_lista(), 3);
  for (int vez = 0; vez < 2; ++vez) {
    ConsultaDirectorio buena(1, ip("203.0.113.200:50000"));
    consulta_desde(buena);
    pedir_lista(buena, pedido_de_lista(), montaje.contexto, montaje.ahora + seconds(vez));
    REQUIRE(buena.foto.get() != nullptr);
    montaje.consultas.terminar_lista();
  }
  ConsultaDirectorio tercera(1, ip("203.0.113.200:50000"));
  consulta_desde(tercera);
  pedir_lista(tercera, pedido_de_lista(), montaje.contexto, montaje.ahora + seconds(2));
  REQUIRE(negado_de(tercera).has_value());
  CHECK(negado_de(tercera)->segundos_de_espera > 10);

  ConsultaDirectorio otra(1, ip("203.0.113.202:50000"));
  consulta_desde(otra);
  pedir_lista(otra, pedido_de_lista(), montaje.contexto, montaje.ahora + seconds(3));
  CHECK(otra.foto.get() != nullptr);
}
