#include <ostream>
#include <cstddef>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "client/reportes.h"

using ventrik::cliente::limpiar_linea;

namespace {
using Privadas = std::vector<std::string>;

std::size_t veces(const std::string& texto, const std::string& buscado) {
  std::size_t cuantas = 0;
  for (std::size_t pos = texto.find(buscado); pos != std::string::npos; pos = texto.find(buscado, pos + buscado.size())) {
    ++cuantas;
  }
  return cuantas;
}
}

TEST_CASE("LineaConIpNombreYContrasenaSaleLimpia") {
  const Privadas privadas = {"los pibes", "hunter2xyz"};
  const std::string salida = limpiar_linea("Conectando a 203.0.113.7 sala Los Pibes clave hunter2xyz fin", privadas);
  CHECK(veces(salida, "***") == 3);
  CHECK(salida.find("203.0.113.7") == std::string::npos);
  CHECK(salida.find("ibes") == std::string::npos);
  CHECK(salida.find("hunter2xyz") == std::string::npos);
  CHECK(salida == "Conectando a *** sala *** clave *** fin");
  CHECK(limpiar_linea("2026-11-30 14:05  Ventrik arranco.", privadas) == "2026-11-30 14:05  Ventrik arranco.");
  CHECK(limpiar_linea("", privadas).empty());
  CHECK(limpiar_linea("sin nada que tapar", Privadas()) == "sin nada que tapar");
}

TEST_CASE("Ipv6SeTapaPeroLaHoraNo") {
  CHECK(limpiar_linea("a las 14:05:33 en 2001:db8::1 ok", Privadas()) == "a las 14:05:33 en *** ok");
  CHECK(limpiar_linea("fe80::1", Privadas()) == "***");
  CHECK(limpiar_linea("hora 14:05:33", Privadas()) == "hora 14:05:33");
  CHECK(limpiar_linea("hora 9:05", Privadas()) == "hora 9:05");
  CHECK(limpiar_linea("1:2:3:4:5:6:7:8", Privadas()) == "***");
  CHECK(limpiar_linea("abc:def:123", Privadas()) == "***");
  CHECK(limpiar_linea("pasa 1::1 y ::1 y 2001:db8:85a3::8a2e:370:7334", Privadas()) == "pasa *** y *** y ***");
}

TEST_CASE("EnlaceVentrikSeTapa") {
  CHECK(limpiar_linea("abrio ventrik://invitacion/abc123 despues", Privadas()) == "abrio *** despues");
  CHECK(limpiar_linea("ventrik://x", Privadas()) == "***");
  CHECK(limpiar_linea("dos ventrik://a y ventrik://b fin", Privadas()) == "dos *** y *** fin");
}

TEST_CASE("CorreoSeTapa") {
  CHECK(limpiar_linea("contacto juan@example.com enviado", Privadas()) == "contacto *** enviado");
  CHECK(limpiar_linea("a@b.c", Privadas()) == "***");
  CHECK(limpiar_linea("usuario@host sigue", Privadas()) == "usuario@host sigue");
  CHECK(limpiar_linea("punto.sin.arroba", Privadas()) == "punto.sin.arroba");
}

TEST_CASE("MayusculasYTildesSeTapan") {
  const Privadas privadas = {std::string("sala \xC3\xB1") + "and" + "\xC3\xBA"};
  const std::string mayusculas = std::string("El servidor SALA \xC3\x91") + "AND" + "\xC3\x9A" + " cayo";
  CHECK(limpiar_linea(mayusculas, privadas) == "El servidor *** cayo");
  const std::string minusculas = std::string("El servidor sala \xC3\xB1") + "and" + "\xC3\xBA" + " cayo";
  CHECK(limpiar_linea(minusculas, privadas) == "El servidor *** cayo");
  CHECK(limpiar_linea("El servidor SaLa", privadas) == "El servidor SaLa");
  const Privadas nombre = {"juancho"};
  CHECK(limpiar_linea("JUANCHO entro y Juancho salio y juancho volvio", nombre) == "*** entro y *** salio y *** volvio");
}

TEST_CASE("PalabraCortaNoSeTapa") {
  CHECK(limpiar_linea("ab cd ab", Privadas{"ab"}) == "ab cd ab");
  CHECK(limpiar_linea("ab cd ab", Privadas{""}) == "ab cd ab");
  CHECK(limpiar_linea("ab cd ab", Privadas{"", "a", "ab"}) == "ab cd ab");
  CHECK(limpiar_linea("xabcx abc", Privadas{"abc"}) == "x***x ***");
}

TEST_CASE("Ipv6ConCorchetesYZonaSeTapa") {
  CHECK(limpiar_linea("destino [2001:db8::1]:7700 fin", Privadas()) == "destino ***:7700 fin");
  CHECK(limpiar_linea("local fe80::1%12 fin", Privadas()) == "local *** fin");
  CHECK(limpiar_linea("mayusculas 2001:DB8::1 fin", Privadas()) == "mayusculas *** fin");
  CHECK(limpiar_linea("[fe80::1%12]:7700", Privadas()) == "***:7700");
  CHECK(limpiar_linea("FE80::ABCD%eth0", Privadas()) == "***");
  const std::string salida = limpiar_linea("a [2001:db8::1]:7700 b 2001:DB8::2 c fe80::1%12", Privadas());
  CHECK(salida.find("2001") == std::string::npos);
  CHECK(salida.find("fe80") == std::string::npos);
  CHECK(salida.find("%12") == std::string::npos);
  CHECK(salida.find("[") == std::string::npos);
  CHECK(salida.find(":7700") != std::string::npos);
}

TEST_CASE("IpConPuertoSeTapa") {
  CHECK(limpiar_linea("203.0.113.5:7700", Privadas()) == "***:7700");
  CHECK(limpiar_linea("ip=192.168.1.20, y 192.168.1.21:80.", Privadas()) == "ip=***, y ***:80.");
  CHECK(limpiar_linea("ver 0.8.0 en 203.0.113.5.", Privadas()) == "ver 0.8.0 en ***.");
  CHECK(limpiar_linea("numero 1.2.3.45678 sigue", Privadas()) == "numero 1.2.3.45678 sigue");
  CHECK(limpiar_linea("(127.0.0.1)", Privadas()) == "(***)");
  const std::string salida = limpiar_linea("A 203.0.113.5:7700 y B 203.0.113.6:7701", Privadas());
  CHECK(salida == "A ***:7700 y B ***:7701");
}
