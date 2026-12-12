#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/lista_del_directorio.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_lista.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "directorio_fichas_de_prueba.h"

namespace {

using ventrik::cliente::ListaBajada;
using ventrik::cliente::PasoDeLista;
using ventrik::cliente::ResultadoDeLista;
using ventrik::cliente::VueltaDeLista;
using ventrik::protocolo::Bienvenida;
using ventrik::protocolo::DirectorioNegado;
using ventrik::protocolo::DirectorioSinCambios;
using ventrik::protocolo::FichaPublica;
using ventrik::protocolo::Marco;
using ventrik::protocolo::MotivoDirectorio;
using ventrik::protocolo::MotivoRechazo;
using ventrik::protocolo::Rechazo;
using ventrik::protocolo::RelayDesafio;
using ventrik::protocolo::TipoMensaje;

template <typename Mensaje>
Marco marco_de(const Mensaje& mensaje) {
  std::vector<std::uint8_t> bytes;
  REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, bytes));
  ventrik::protocolo::Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos(bytes);
  auto marco = ensamblador.siguiente(datos);
  REQUIRE(marco.has_value());
  return *marco;
}

Marco marco_bienvenida(std::uint16_t protocolo) {
  Bienvenida bienvenida;
  bienvenida.protocolo = protocolo;
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir(escritor, bienvenida);
  REQUIRE(escritor.ok());
  Marco marco;
  marco.tipo = static_cast<std::uint16_t>(TipoMensaje::bienvenida);
  marco.cuerpo = escritor.datos();
  return marco;
}

Marco marco_bienvenida_buena() { return marco_bienvenida(ventrik::protocolo::kProtocoloMinimoDelDirectorio); }

Marco marco_rechazo() {
  Rechazo rechazo;
  rechazo.motivo = MotivoRechazo::servidor_viejo;
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir(escritor, rechazo);
  REQUIRE(escritor.ok());
  Marco marco;
  marco.tipo = static_cast<std::uint16_t>(TipoMensaje::rechazo);
  marco.cuerpo = escritor.datos();
  return marco;
}

Marco marco_desafio(std::uint8_t dificultad) {
  RelayDesafio desafio;
  desafio.desafio[0] = 7;
  desafio.dificultad = dificultad;
  return marco_de(desafio);
}

Marco marco_negado(MotivoDirectorio motivo, std::uint32_t segundos) {
  DirectorioNegado negado;
  negado.pedido = TipoMensaje::directorio_pedir_lista;
  negado.motivo = motivo;
  negado.segundos_de_espera = segundos;
  return marco_de(negado);
}

Marco marco_sin_cuerpo(TipoMensaje tipo) {
  Marco marco;
  marco.tipo = static_cast<std::uint16_t>(tipo);
  return marco;
}

std::vector<FichaPublica> fichas_distintas(std::size_t cuantas) {
  std::vector<FichaPublica> fichas;
  for (std::size_t i = 0; i < cuantas; ++i) {
    FichaPublica ficha = directorio_de_prueba::publica_directa();
    ficha.huella.fill(0);
    ficha.huella[0] = static_cast<std::uint8_t>(i & 0xFF);
    ficha.huella[1] = static_cast<std::uint8_t>((i >> 8) & 0xFF);
    ficha.huella[2] = 1;
    ficha.ficha.nombre = "Servidor " + std::to_string(i);
    ficha.directo = ventrik::red::Direccion{0x08080000u + static_cast<std::uint32_t>(i), 7700};
    fichas.push_back(std::move(ficha));
  }
  return fichas;
}

std::vector<Marco> marcos_de_lista(std::uint64_t version, const std::vector<FichaPublica>& fichas) {
  std::vector<Marco> marcos;
  for (const auto& parte : ventrik::protocolo::partir_lista(version, fichas)) {
    marcos.push_back(marco_de(parte));
  }
  return marcos;
}

VueltaDeLista vuelta_con_desafio(std::uint8_t dificultad = 0) {
  VueltaDeLista vuelta;
  REQUIRE(ventrik::cliente::atender_marco(vuelta, marco_bienvenida_buena()) == PasoDeLista::seguir);
  REQUIRE(ventrik::cliente::atender_marco(vuelta, marco_desafio(dificultad)) == PasoDeLista::pedir);
  return vuelta;
}

void cortada(const VueltaDeLista& vuelta) {
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDeLista::cortada);
}

}

TEST_CASE("BienvenidaNoCorta") {
  const auto fichas = fichas_distintas(5);
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_bienvenida_buena()) == PasoDeLista::seguir);
  CHECK(vuelta.bienvenida);
  CHECK_FALSE(vuelta.fin.has_value());
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_desafio(0)) == PasoDeLista::pedir);
  CHECK(vuelta.desafio.has_value());
  const auto marcos = marcos_de_lista(3, fichas);
  REQUIRE_FALSE(marcos.empty());
  PasoDeLista paso = PasoDeLista::seguir;
  for (const auto& marco : marcos) {
    paso = ventrik::cliente::atender_marco(vuelta, marco);
  }
  CHECK(paso == PasoDeLista::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDeLista::nueva);
  CHECK(vuelta.fin->fichas.size() == fichas.size());
}

TEST_CASE("RelayDesafioAntesDeLaBienvenidaCorta") {
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_desafio(4)) == PasoDeLista::terminar);
  cortada(vuelta);
  CHECK_FALSE(vuelta.desafio.has_value());
}

TEST_CASE("BienvenidaRepetidaCorta") {
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_bienvenida_buena()) == PasoDeLista::seguir);
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_bienvenida_buena()) == PasoDeLista::terminar);
  cortada(vuelta);
}

TEST_CASE("BienvenidaDeOtraVersionCorta") {
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_bienvenida(ventrik::protocolo::kProtocoloMinimoDelDirectorio + 1)) ==
        PasoDeLista::terminar);
  cortada(vuelta);
  VueltaDeLista rota;
  Marco corto = marco_bienvenida_buena();
  corto.cuerpo.resize(1);
  CHECK(ventrik::cliente::atender_marco(rota, corto) == PasoDeLista::terminar);
  cortada(rota);
}

TEST_CASE("RechazoDaOtraVersion") {
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_rechazo()) == PasoDeLista::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDeLista::otra_version);
}

TEST_CASE("SinCambiosTermina") {
  DirectorioSinCambios sin_cambios;
  sin_cambios.version = 9;
  VueltaDeLista vuelta = vuelta_con_desafio();
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_de(sin_cambios)) == PasoDeLista::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDeLista::sin_cambios);
  CHECK(vuelta.fin->version == 9);
  CHECK(vuelta.fin->fichas.empty());

  VueltaDeLista sin_desafio;
  CHECK(ventrik::cliente::atender_marco(sin_desafio, marco_de(sin_cambios)) == PasoDeLista::terminar);
  cortada(sin_desafio);
}

TEST_CASE("PartesArmanLaLista") {
  const auto fichas = fichas_distintas(600);
  const auto marcos = marcos_de_lista(5, fichas);
  REQUIRE(marcos.size() > 1);
  VueltaDeLista vuelta = vuelta_con_desafio();
  for (std::size_t i = 0; i + 1 < marcos.size(); ++i) {
    CHECK(ventrik::cliente::atender_marco(vuelta, marcos[i]) == PasoDeLista::seguir);
    CHECK_FALSE(vuelta.fin.has_value());
  }
  CHECK(ventrik::cliente::atender_marco(vuelta, marcos.back()) == PasoDeLista::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDeLista::nueva);
  REQUIRE(vuelta.fin->fichas.size() == fichas.size());
  CHECK(vuelta.fin->fichas.front().huella == fichas.front().huella);
  CHECK(vuelta.fin->fichas.back().huella == fichas.back().huella);
}

TEST_CASE("ListaGuardadaConservaLaVersion") {
  const auto marcos = marcos_de_lista(0x0102030405ull, fichas_distintas(3));
  VueltaDeLista vuelta = vuelta_con_desafio();
  PasoDeLista paso = PasoDeLista::seguir;
  for (const auto& marco : marcos) {
    paso = ventrik::cliente::atender_marco(vuelta, marco);
  }
  CHECK(paso == PasoDeLista::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->version == 0x0102030405ull);
}

TEST_CASE("ParteAntesDelDesafioCorta") {
  const auto marcos = marcos_de_lista(1, fichas_distintas(2));
  REQUIRE_FALSE(marcos.empty());
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_bienvenida_buena()) == PasoDeLista::seguir);
  CHECK(ventrik::cliente::atender_marco(vuelta, marcos.front()) == PasoDeLista::terminar);
  cortada(vuelta);
}

TEST_CASE("ParteRotaCorta") {
  const auto marcos = marcos_de_lista(1, fichas_distintas(2));
  REQUIRE_FALSE(marcos.empty());
  Marco rota = marcos.front();
  rota.cuerpo.resize(5);
  VueltaDeLista vuelta = vuelta_con_desafio();
  CHECK(ventrik::cliente::atender_marco(vuelta, rota) == PasoDeLista::terminar);
  cortada(vuelta);
}

TEST_CASE("NegadoDaMotivoYEspera") {
  VueltaDeLista vuelta;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_negado(MotivoDirectorio::demasiado_rapido, 350)) ==
        PasoDeLista::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDeLista::negado);
  CHECK(vuelta.fin->motivo == MotivoDirectorio::demasiado_rapido);
  CHECK(vuelta.fin->segundos_de_espera == 350);

  VueltaDeLista roto;
  Marco corto = marco_negado(MotivoDirectorio::demasiado_rapido, 350);
  corto.cuerpo.resize(2);
  CHECK(ventrik::cliente::atender_marco(roto, corto) == PasoDeLista::terminar);
  cortada(roto);
}

TEST_CASE("DificultadMayorQueVeinteNoPide") {
  VueltaDeLista alta;
  REQUIRE(ventrik::cliente::atender_marco(alta, marco_bienvenida_buena()) == PasoDeLista::seguir);
  CHECK(ventrik::cliente::atender_marco(alta, marco_desafio(21)) == PasoDeLista::terminar);
  REQUIRE(alta.fin.has_value());
  CHECK(alta.fin->resultado == ResultadoDeLista::dificil);
  CHECK_FALSE(alta.desafio.has_value());

  VueltaDeLista tope;
  REQUIRE(ventrik::cliente::atender_marco(tope, marco_bienvenida_buena()) == PasoDeLista::seguir);
  CHECK(ventrik::cliente::atender_marco(tope, marco_desafio(20)) == PasoDeLista::pedir);
  CHECK(tope.desafio.has_value());
  CHECK_FALSE(tope.fin.has_value());
}

TEST_CASE("DesafioRepetidoCorta") {
  VueltaDeLista vuelta = vuelta_con_desafio(4);
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_desafio(4)) == PasoDeLista::terminar);
  cortada(vuelta);

  VueltaDeLista roto;
  REQUIRE(ventrik::cliente::atender_marco(roto, marco_bienvenida_buena()) == PasoDeLista::seguir);
  Marco corto = marco_desafio(4);
  corto.cuerpo.resize(5);
  CHECK(ventrik::cliente::atender_marco(roto, corto) == PasoDeLista::terminar);
  cortada(roto);
}

TEST_CASE("MensajeRaroCorta") {
  VueltaDeLista vuelta = vuelta_con_desafio();
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_sin_cuerpo(TipoMensaje::directorio_anotar)) == PasoDeLista::terminar);
  cortada(vuelta);

  VueltaDeLista otro;
  CHECK(ventrik::cliente::atender_marco(otro, marco_sin_cuerpo(static_cast<TipoMensaje>(60000))) == PasoDeLista::terminar);
  cortada(otro);
}

TEST_CASE("PingNoCorta") {
  VueltaDeLista vuelta = vuelta_con_desafio();
  ventrik::protocolo::Ping ping;
  ping.marca = 5;
  ventrik::protocolo::Pong pong;
  pong.marca = 5;
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_de(ping)) == PasoDeLista::seguir);
  CHECK(ventrik::cliente::atender_marco(vuelta, marco_de(pong)) == PasoDeLista::seguir);
  CHECK_FALSE(vuelta.fin.has_value());
}

TEST_CASE("PruebaCalculadaEsValida") {
  RelayDesafio desafio;
  desafio.desafio[0] = 7;
  desafio.dificultad = 8;
  const auto huella = directorio_de_prueba::huella_de(40);
  const std::atomic<bool> cortar{false};
  const auto prueba = ventrik::cliente::calcular_prueba(desafio, huella, cortar);
  REQUIRE(prueba.has_value());
  CHECK(ventrik::protocolo::prueba_de_trabajo_valida(desafio.desafio, huella, *prueba, desafio.dificultad));

  desafio.dificultad = 0;
  const auto cero = ventrik::cliente::calcular_prueba(desafio, huella, cortar);
  REQUIRE(cero.has_value());
  CHECK(*cero == 0);
}

TEST_CASE("PruebaSeCortaConCortar") {
  RelayDesafio desafio;
  desafio.desafio[0] = 7;
  desafio.dificultad = 32;
  const std::atomic<bool> cortar{true};
  CHECK_FALSE(ventrik::cliente::calcular_prueba(desafio, directorio_de_prueba::huella_de(40), cortar).has_value());
}

TEST_CASE("FichaConIpPrivadaNoEntra") {
  std::vector<FichaPublica> fichas = fichas_distintas(2);
  fichas[1].directo = directorio_de_prueba::ip("192.168.1.5:7700");
  const auto marcos = marcos_de_lista(1, fichas);
  REQUIRE_FALSE(marcos.empty());
  VueltaDeLista vuelta = vuelta_con_desafio();
  PasoDeLista paso = PasoDeLista::seguir;
  for (const auto& marco : marcos) {
    paso = ventrik::cliente::atender_marco(vuelta, marco);
    if (paso == PasoDeLista::terminar) {
      break;
    }
  }
  CHECK(paso == PasoDeLista::terminar);
  cortada(vuelta);
}
