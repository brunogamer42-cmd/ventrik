#include <winsock2.h>
#include <windows.h>

#include <string>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/protocol/caminos.h"
#include "directory/opciones_directorio.h"
#include <doctest/doctest.h>

namespace {

using ventrik::directorio::LineaDeComandos;
using ventrik::directorio::Pedido;

LineaDeComandos leer(std::vector<std::wstring> argumentos) {
  argumentos.insert(argumentos.begin(), L"ventrik_directorio.exe");
  std::vector<wchar_t*> punteros;
  for (std::wstring& argumento : argumentos) punteros.push_back(argumento.data());
  return ventrik::directorio::leer_linea_de_comandos(static_cast<int>(punteros.size()), punteros.data());
}

std::wstring ancha(const std::string& texto) { return std::wstring(texto.begin(), texto.end()); }

std::wstring enlace_de_relay(int semilla) {
  ventrik::protocolo::EnlaceDeRelay enlace;
  enlace.camino = caminos_de_prueba::camino_ip("203.0.113.5:7703");
  enlace.huella = caminos_de_prueba::huella_de(static_cast<std::uint8_t>(semilla));
  return ancha(ventrik::protocolo::armar_enlace(enlace));
}

}

TEST_CASE("OpcionesSinNadaCorre") {
  const LineaDeComandos linea = leer({});
  REQUIRE(linea.pedido == Pedido::correr);
  const auto& o = linea.opciones;
  CHECK(o.escuchar.puerto == ventrik::red::kPuertoDirectorio);
  CHECK(o.carpeta.empty());
  CHECK(o.direccion_publica.empty());
  CHECK(o.relays_propios.empty());
  CHECK_FALSE(o.sin_consola);
  CHECK(o.fichas == 2000);
}

TEST_CASE("OpcionesPuertoYCarpeta") {
  const LineaDeComandos linea =
      leer({L"--puerto", L"7800", L"--carpeta", L"C:\\datos_del_directorio", L"--sin-consola", L"--sin-administrador"});
  REQUIRE(linea.pedido == Pedido::correr);
  CHECK(linea.opciones.escuchar.puerto == 7800);
  CHECK(linea.opciones.carpeta == L"C:\\datos_del_directorio");
  CHECK(linea.opciones.sin_consola);
  CHECK(leer({L"--puerto", L"1024"}).pedido == Pedido::correr);
  CHECK(leer({L"--puerto", L"65535"}).pedido == Pedido::correr);
  CHECK(leer({L"--puerto", L"1023"}).pedido == Pedido::uso);
  CHECK(leer({L"--puerto", L"80"}).pedido == Pedido::uso);
  CHECK(leer({L"--puerto", L"65536"}).pedido == Pedido::uso);
  CHECK(leer({L"--puerto", L"abc"}).pedido == Pedido::uso);
  CHECK(leer({L"--puerto", L""}).pedido == Pedido::uso);
  CHECK(leer({L"--carpeta", L""}).pedido == Pedido::uso);
}

TEST_CASE("OpcionesRelayPropioDeMas") {
  const LineaDeComandos uno = leer({L"--relay", enlace_de_relay(1)});
  REQUIRE(uno.pedido == Pedido::correr);
  REQUIRE(uno.opciones.relays_propios.size() == 1);
  CHECK(uno.opciones.relays_propios[0].huella == caminos_de_prueba::huella_de(1));
  CHECK(uno.opciones.relays_propios[0].camino.direccion.puerto == 7703);

  std::vector<std::wstring> cuatro;
  for (int i = 1; i <= 4; ++i) {
    cuatro.push_back(L"--relay");
    cuatro.push_back(enlace_de_relay(i));
  }
  const LineaDeComandos cuatro_relays = leer(cuatro);
  REQUIRE(cuatro_relays.pedido == Pedido::correr);
  REQUIRE(cuatro_relays.opciones.relays_propios.size() == 4);
  CHECK(cuatro_relays.opciones.relays_propios[3].huella == caminos_de_prueba::huella_de(4));

  cuatro.push_back(L"--relay");
  cuatro.push_back(enlace_de_relay(5));
  CHECK(leer(cuatro).pedido == Pedido::uso);
  CHECK(leer({L"--relay"}).pedido == Pedido::uso);
}

TEST_CASE("OpcionesRelayNoEsEnlaceDeRelay") {
  CHECK(leer({L"--relay", L"esto no es un enlace"}).pedido == Pedido::uso);
  CHECK(leer({L"--relay", L""}).pedido == Pedido::uso);
  ventrik::protocolo::EnlaceDeDirectorio directorio;
  directorio.camino = caminos_de_prueba::camino_ip("203.0.113.6:7702");
  directorio.huella = caminos_de_prueba::huella_de(7);
  CHECK(leer({L"--relay", ancha(ventrik::protocolo::armar_enlace(directorio))}).pedido == Pedido::uso);
  ventrik::protocolo::EnlaceDeRelay privado;
  privado.camino = caminos_de_prueba::camino_ip("192.168.1.5:7703");
  privado.huella = caminos_de_prueba::huella_de(8);
  CHECK(leer({L"--relay", ancha(ventrik::protocolo::armar_enlace(privado))}).pedido == Pedido::uso);
}

TEST_CASE("OpcionesRepetidaEsUso") {
  CHECK(leer({L"--puerto", L"7800", L"--puerto", L"7801"}).pedido == Pedido::uso);
  CHECK(leer({L"--sin-consola", L"--sin-consola"}).pedido == Pedido::uso);
  CHECK(leer({L"--carpeta", L"C:\\a", L"--carpeta", L"C:\\b"}).pedido == Pedido::uso);
  CHECK(leer({L"--nada", L"x"}).pedido == Pedido::uso);
  CHECK(leer({L"--puerto"}).pedido == Pedido::uso);
  CHECK(leer({L"--direccion"}).pedido == Pedido::uso);
  CHECK(leer({L"--servidores", L"4"}).pedido == Pedido::uso);
}

TEST_CASE("OpcionesDireccionConNombre") {
  const LineaDeComandos nombre = leer({L"--direccion", L"directorio.casa.example"});
  REQUIRE(nombre.pedido == Pedido::correr);
  CHECK(nombre.opciones.direccion_publica == "directorio.casa.example");
  const LineaDeComandos ip = leer({L"--direccion", L"203.0.113.9"});
  REQUIRE(ip.pedido == Pedido::correr);
  CHECK(ip.opciones.direccion_publica == "203.0.113.9");
  CHECK(leer({L"--direccion", L""}).pedido == Pedido::uso);
  CHECK(leer({L"--direccion", L"con espacio"}).pedido == Pedido::uso);
  CHECK(leer({L"--direccion", std::wstring(254, L'a')}).pedido == Pedido::uso);
  CHECK(leer({L"--direccion", std::wstring(253, L'a')}).pedido == Pedido::correr);
}
