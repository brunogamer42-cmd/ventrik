#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/protocol/bytes.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "directory/consultas_directorio.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik;
using namespace ventrik::directorio;

red::Direccion ip4(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d, std::uint16_t puerto = 40000) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv4;
  direccion.ipv4 = (a << 24) | (b << 16) | (c << 8) | d;
  direccion.puerto = puerto;
  return direccion;
}

OpcionesDirectorio opciones_de_prueba(bool probar_esta_pc, double por_hora_por_ip) {
  OpcionesDirectorio opciones;
  opciones.pruebas.probar_esta_pc = probar_esta_pc;
  opciones.pruebas.pruebas_por_hora_por_ip = por_hora_por_ip;
  return opciones;
}

DondeEstoy donde_de(const std::vector<red::Subred>& redes) {
  DondeEstoy donde;
  donde.redes = redes;
  return donde;
}

class Entorno {
 public:
  Entorno(bool probar_esta_pc, double por_hora_por_ip, std::vector<red::Subred> redes_propias)
      : opciones(opciones_de_prueba(probar_esta_pc, por_hora_por_ip)),
        libro(opciones, ahora),
        listas(opciones, ahora),
        consultas(opciones),
        pruebas(opciones.pruebas, ahora),
        proteccion(opciones.proteccion),
        redes(std::move(redes_propias)),
        contexto{opciones, huella, libro, listas, consultas, pruebas, nullptr, registro, proteccion,
                 donde_de(redes)} {}
  Entorno(const Entorno&) = delete;
  Entorno& operator=(const Entorno&) = delete;

  const Instante ahora = Reloj::now();
  OpcionesDirectorio opciones;
  Huella huella{};
  Libro libro;
  TopesDeLista listas;
  TopesDeConsultas consultas;
  relay::PruebasDePuerto pruebas;
  RegistroDelDirectorio registro{idioma_de_windows(), [](const std::string&) {}};
  servidor::Proteccion proteccion;
  std::vector<red::Subred> redes;
  ContextoDirectorio contexto;
};

template <typename Mensaje>
protocolo::Marco marco_de(const Mensaje& mensaje) {
  protocolo::Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(Mensaje::kTipo);
  marco.cuerpo = escritor.datos();
  return marco;
}

protocolo::RelayPedirPrueba pedido_de_prueba() {
  protocolo::RelayPedirPrueba pedido;
  pedido.puerto = 40000;
  pedido.tcp = true;
  pedido.udp = true;
  return pedido;
}

template <typename Mensaje>
std::vector<std::uint8_t> armado(const Mensaje& mensaje) {
  std::vector<std::uint8_t> bytes;
  REQUIRE(protocolo::armar_mensaje(mensaje, bytes));
  return bytes;
}

std::vector<std::uint8_t> salida_de(const ConsultaDirectorio& consulta) {
  const auto bytes = consulta.conexion.por_enviar();
  return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
}

protocolo::DirectorioNegado negado_de(protocolo::TipoMensaje pedido, protocolo::MotivoDirectorio motivo,
                                      std::uint32_t segundos) {
  protocolo::DirectorioNegado negado;
  negado.pedido = pedido;
  negado.motivo = motivo;
  negado.segundos_de_espera = segundos;
  return negado;
}

std::uint16_t tipo_de_marco(const std::vector<std::uint8_t>& bytes) {
  REQUIRE(bytes.size() >= 6);
  return static_cast<std::uint16_t>(bytes[4] | (bytes[5] << 8));
}
}

TEST_CASE("PruebaDesdeLaCasaNoPermitida") {
  const auto esperado = armado(negado_de(protocolo::TipoMensaje::relay_pedir_prueba,
                                         protocolo::MotivoDirectorio::no_permitido, 600));

  Entorno de_la_red(false, 6, {red::Subred{ip4(192, 168, 1, 0, 0), 24}});
  ConsultaDirectorio propia(1, ip4(192, 168, 1, 50));
  pedir_prueba(propia, marco_de(pedido_de_prueba()), de_la_red.contexto, de_la_red.ahora);
  CHECK(salida_de(propia) == esperado);
  CHECK(propia.conexion.despedida());
  CHECK_FALSE(propia.conexion.cortada());
  CHECK(de_la_red.pruebas.cuantas() == 0);

  Entorno sin_redes(false, 6, {});
  ConsultaDirectorio privada(2, ip4(192, 168, 7, 5));
  pedir_prueba(privada, marco_de(pedido_de_prueba()), sin_redes.contexto, sin_redes.ahora);
  CHECK(salida_de(privada) == esperado);
  CHECK(sin_redes.pruebas.cuantas() == 0);

  ConsultaDirectorio esta_pc(3, ip4(127, 0, 0, 1));
  pedir_prueba(esta_pc, marco_de(pedido_de_prueba()), sin_redes.contexto, sin_redes.ahora);
  CHECK(salida_de(esta_pc) == esperado);
  CHECK(sin_redes.pruebas.cuantas() == 0);

  Entorno para_pruebas(true, 6, {});
  ConsultaDirectorio local(4, ip4(127, 0, 0, 1));
  pedir_prueba(local, marco_de(pedido_de_prueba()), para_pruebas.contexto, para_pruebas.ahora);
  CHECK(tipo_de_marco(salida_de(local)) == static_cast<std::uint16_t>(protocolo::TipoMensaje::relay_numero_de_prueba));
  CHECK(para_pruebas.pruebas.cuantas() == 1);
}

TEST_CASE("PruebaDesdeAfueraDaNumero") {
  Entorno entorno(false, 1, {red::Subred{ip4(192, 168, 1, 0, 0), 24}});
  ConsultaDirectorio de_afuera(1, ip4(203, 0, 113, 7));
  pedir_prueba(de_afuera, marco_de(pedido_de_prueba()), entorno.contexto, entorno.ahora);
  const auto salida = salida_de(de_afuera);
  CHECK(tipo_de_marco(salida) == static_cast<std::uint16_t>(protocolo::TipoMensaje::relay_numero_de_prueba));
  CHECK(salida.size() == armado(protocolo::RelayNumeroDePrueba{}).size());
  CHECK_FALSE(de_afuera.conexion.cortada());
  CHECK_FALSE(de_afuera.conexion.despedida());
  CHECK(entorno.pruebas.cuantas() == 1);
  CHECK(entorno.registro.veces(EventoDirectorio::prueba_de_puerto) == 1);

  ConsultaDirectorio otra_vez(2, ip4(203, 0, 113, 7));
  pedir_prueba(otra_vez, marco_de(pedido_de_prueba()), entorno.contexto, entorno.ahora);
  protocolo::RelayResultadoDePrueba demasiadas;
  demasiadas.tcp = protocolo::ResultadoDePrueba::demasiadas;
  demasiadas.udp = protocolo::ResultadoDePrueba::demasiadas;
  CHECK(salida_de(otra_vez) == armado(demasiadas));
  CHECK(entorno.pruebas.cuantas() == 1);

  ConsultaDirectorio otra_ip(3, ip4(203, 0, 113, 8));
  pedir_prueba(otra_ip, marco_de(pedido_de_prueba()), entorno.contexto, entorno.ahora);
  CHECK(tipo_de_marco(salida_de(otra_ip)) == static_cast<std::uint16_t>(protocolo::TipoMensaje::relay_numero_de_prueba));
  CHECK(entorno.pruebas.cuantas() == 2);
}

TEST_CASE("PruebaConCuerpoMaloCorta") {
  Entorno entorno(false, 6, {});
  ConsultaDirectorio de_afuera(1, ip4(203, 0, 113, 7));
  protocolo::Marco roto;
  roto.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::relay_pedir_prueba);
  roto.cuerpo = {1, 2, 3};
  pedir_prueba(de_afuera, roto, entorno.contexto, entorno.ahora);
  CHECK(de_afuera.conexion.cortada());
  CHECK(salida_de(de_afuera).empty());
  CHECK(entorno.pruebas.cuantas() == 0);
}

TEST_CASE("ProbarSinPedirNoEsta") {
  Entorno entorno(false, 6, {});
  ConsultaDirectorio de_afuera(1, ip4(203, 0, 113, 7));
  probar(de_afuera, marco_de(protocolo::RelayProbar{}), entorno.contexto, entorno.ahora);
  CHECK(salida_de(de_afuera) == armado(negado_de(protocolo::TipoMensaje::relay_probar,
                                                protocolo::MotivoDirectorio::no_esta, 0)));
  CHECK(de_afuera.conexion.despedida());
  CHECK(entorno.pruebas.cuantas() == 0);

  ConsultaDirectorio con_cuerpo(2, ip4(203, 0, 113, 7));
  protocolo::Marco roto;
  roto.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::relay_probar);
  roto.cuerpo = {1};
  probar(con_cuerpo, roto, entorno.contexto, entorno.ahora);
  CHECK(con_cuerpo.conexion.cortada());
  CHECK(salida_de(con_cuerpo).empty());
}
