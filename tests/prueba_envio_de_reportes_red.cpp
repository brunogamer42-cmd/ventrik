#include <ostream>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "client/envio_de_reportes.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_reportes.h"
#include "directory/base_directorio.h"
#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

namespace {

namespace cliente = ventrik::cliente;
namespace dir = ventrik::directorio;
namespace protocolo = ventrik::protocolo;
using cliente::PedidoAlBuzon;
using cliente::ResultadoDelBuzon;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;

dir::OpcionesDirectorio sin_trabajo() {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.dificultad = 0;
  opciones.dificultad_alta = 0;
  return opciones;
}

struct MontajeConBase {
  explicit MontajeConBase(dir::OpcionesDirectorio opciones = sin_trabajo())
      : identidad(prueba::identidad_nueva()),
        base(dir::BaseDirectorio::abrir(L"")),
        directorio(identidad, std::move(opciones), base.get(), registro, vuelta_de_prueba::sin_nombres,
                   vuelta_de_prueba::sin_redes) {
    REQUIRE(base != nullptr);
    REQUIRE(directorio.escuchar());
  }
  MontajeConBase(const MontajeConBase&) = delete;
  MontajeConBase& operator=(const MontajeConBase&) = delete;
  ventrik::cifrado::IdentidadServidor identidad;
  std::unique_ptr<dir::BaseDirectorio> base;
  dir::RegistroDelDirectorio registro{ventrik::elegir_idioma("es"), [](const std::string&) {}};
  dir::Directorio directorio;
};

protocolo::RelayConocido buzon_de(const dir::Directorio& directorio) {
  protocolo::RelayConocido buzon;
  buzon.nombre = "Oficial";
  buzon.camino = caminos_de_prueba::camino_ip("127.0.0.1");
  buzon.camino.direccion.puerto = directorio.puerto();
  buzon.huella = directorio.huella().bytes();
  return buzon;
}

protocolo::DirectorioMandarReporte reporte_de(std::uint8_t semilla, std::string texto) {
  protocolo::DirectorioMandarReporte reporte;
  reporte.secreto.fill(semilla);
  reporte.texto = std::move(texto);
  return reporte;
}

PedidoAlBuzon pedido_de_reporte(const protocolo::DirectorioMandarReporte& reporte) {
  PedidoAlBuzon pedido;
  pedido.reporte = reporte;
  return pedido;
}

PedidoAlBuzon pedido_de_consulta(std::vector<std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte>> secretos) {
  PedidoAlBuzon pedido;
  pedido.consulta = protocolo::DirectorioConsultarReportes{};
  pedido.consulta->secretos = std::move(secretos);
  return pedido;
}

cliente::FinDelBuzon hablar(const protocolo::RelayConocido& buzon, PedidoAlBuzon pedido) {
  const ventrik::red::Despertador cancelar;
  const std::atomic<bool> cortar{false};
  return cliente::hablar_con_el_buzon(buzon, std::move(pedido), &cancelar.socket(), cortar);
}

}

TEST_CASE("EnviarYConsultarEstado") {
  MontajeConBase montaje;
  Bombeo<false> bombeo(montaje.directorio);
  const auto buzon = buzon_de(montaje.directorio);
  const auto reporte = reporte_de(7, "no anda el micrófono");

  const auto enviado = hablar(buzon, pedido_de_reporte(reporte));
  REQUIRE(enviado.resultado == ResultadoDelBuzon::listo);
  CHECK(enviado.numero > 0);
  const auto guardado = montaje.base->buscar_reporte(reporte.secreto);
  REQUIRE(guardado.has_value());
  CHECK(*guardado == enviado.numero);

  const auto otro = reporte_de(9, "").secreto;
  const auto consultado = hablar(buzon, pedido_de_consulta({reporte.secreto, otro}));
  REQUIRE(consultado.resultado == ResultadoDelBuzon::listo);
  REQUIRE(consultado.estados.size() == 1);
  CHECK(consultado.estados[0].numero == enviado.numero);
  CHECK(consultado.estados[0].estado == protocolo::EstadoDeReporte::nuevo);

  CHECK(montaje.base->marcar_reportes(enviado.numero, enviado.numero, protocolo::EstadoDeReporte::resuelto, 0) == 1);
  const auto resuelto = hablar(buzon, pedido_de_consulta({reporte.secreto}));
  REQUIRE(resuelto.resultado == ResultadoDelBuzon::listo);
  REQUIRE(resuelto.estados.size() == 1);
  CHECK(resuelto.estados[0].estado == protocolo::EstadoDeReporte::resuelto);
  bombeo.parar();
}

TEST_CASE("HuellaDistintaEsSinBuzon") {
  MontajeConBase montaje;
  Bombeo<false> bombeo(montaje.directorio);
  auto buzon = buzon_de(montaje.directorio);
  buzon.huella[0] = static_cast<std::uint8_t>(buzon.huella[0] ^ 0xFF);
  const auto reporte = reporte_de(3, "hola");

  const auto fin = hablar(buzon, pedido_de_reporte(reporte));
  bombeo.parar();
  CHECK(fin.resultado == ResultadoDelBuzon::sin_buzon);
  CHECK_FALSE(montaje.base->buscar_reporte(reporte.secreto).has_value());
}

TEST_CASE("BuzonApagadoEsSinBuzon") {
  Montaje montaje;
  Bombeo<false> bombeo(montaje.directorio);
  const auto buzon = buzon_de(montaje.directorio);

  const auto enviado = hablar(buzon, pedido_de_reporte(reporte_de(4, "hola")));
  CHECK(enviado.resultado == ResultadoDelBuzon::sin_buzon);
  const auto consultado = hablar(buzon, pedido_de_consulta({reporte_de(4, "").secreto}));
  CHECK(consultado.resultado == ResultadoDelBuzon::sin_buzon);
  bombeo.parar();

  PedidoAlBuzon vacio;
  CHECK(hablar(buzon, vacio).resultado == ResultadoDelBuzon::cortado);
  PedidoAlBuzon doble = pedido_de_reporte(reporte_de(4, "hola"));
  doble.consulta = protocolo::DirectorioConsultarReportes{};
  CHECK(hablar(buzon, doble).resultado == ResultadoDelBuzon::cortado);
}

TEST_CASE("PararCortaLaPruebaDeTrabajo") {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.dificultad = 20;
  opciones.dificultad_alta = 20;
  MontajeConBase montaje(std::move(opciones));
  Bombeo<false> bombeo(montaje.directorio);
  const auto buzon = buzon_de(montaje.directorio);

  const ventrik::red::Despertador cancelar;
  std::atomic<bool> cortar{false};
  cliente::FinDelBuzon fin;
  std::thread hilo([&] {
    fin = cliente::hablar_con_el_buzon(buzon, pedido_de_reporte(reporte_de(5, "hola")), &cancelar.socket(), cortar);
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  const auto antes = std::chrono::steady_clock::now();
  cortar = true;
  cancelar.despertar();
  hilo.join();
  const auto tardo = std::chrono::steady_clock::now() - antes;
  bombeo.parar();

  CHECK(tardo < std::chrono::seconds(5));
  CHECK((fin.resultado == ResultadoDelBuzon::cortado || fin.resultado == ResultadoDelBuzon::listo));
}

TEST_CASE("ReporteGrandeLlegaEntero") {
  MontajeConBase montaje;
  Bombeo<false> bombeo(montaje.directorio);
  const auto buzon = buzon_de(montaje.directorio);

  auto reporte = reporte_de(6, std::string(protocolo::kMaximoBytesTextoDeReporte, 'a'));
  protocolo::DatosTecnicos datos;
  datos.windows = "Windows 10";
  datos.procesador = "Procesador de prueba";
  datos.memoria_mb = 2048;
  for (std::size_t linea = 0; linea + 1 < protocolo::kMaximoLineasRegistro; ++linea) {
    datos.registro += std::string(150, 'b');
    datos.registro += '\n';
  }
  REQUIRE(datos.registro.size() <= protocolo::kMaximoBytesRegistro);
  reporte.datos = datos;
  reporte.contacto = "alguien@ejemplo.test";

  const auto enviado = hablar(buzon, pedido_de_reporte(reporte));
  bombeo.parar();
  REQUIRE(enviado.resultado == ResultadoDelBuzon::listo);
  const auto fila = montaje.base->reporte(enviado.numero);
  REQUIRE(fila.has_value());
  CHECK(fila->reporte.texto.size() == protocolo::kMaximoBytesTextoDeReporte);
  CHECK(fila->reporte.contacto == "alguien@ejemplo.test");
  CHECK(fila->reporte.tecnicos.find(std::string(150, 'b')) != std::string::npos);
}
