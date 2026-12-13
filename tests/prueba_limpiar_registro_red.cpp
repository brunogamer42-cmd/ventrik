#include <ostream>
#include <string>

#include <doctest/doctest.h>

#include "client/reportes.h"

using ventrik::cliente::tapar_enlaces_y_correos;
using ventrik::cliente::tapar_ipv4;

TEST_CASE("PartesEnlaceSeTapa") {
  CHECK(tapar_enlaces_y_correos("abrio ventrik://invitacion/abc123 despues") == "abrio *** despues");
  CHECK(tapar_enlaces_y_correos("ventrik://x") == "***");
  CHECK(tapar_enlaces_y_correos("dos ventrik://a y ventrik://b fin") == "dos *** y *** fin");
}

TEST_CASE("PartesCorreoSeTapa") {
  CHECK(tapar_enlaces_y_correos("contacto juan@example.com enviado") == "contacto *** enviado");
  CHECK(tapar_enlaces_y_correos("a@b.c") == "***");
  CHECK(tapar_enlaces_y_correos("usuario@host sigue") == "usuario@host sigue");
  CHECK(tapar_enlaces_y_correos("punto.sin.arroba") == "punto.sin.arroba");
}

TEST_CASE("PartesIpv4ConPuertoSeTapa") {
  CHECK(tapar_ipv4("203.0.113.5:7700") == "***:7700");
  CHECK(tapar_ipv4("ip=192.168.1.20, y 192.168.1.21:80.") == "ip=***, y ***:80.");
  CHECK(tapar_ipv4("ver 0.8.0 en 203.0.113.5.") == "ver 0.8.0 en ***.");
  CHECK(tapar_ipv4("numero 1.2.3.45678 sigue") == "numero 1.2.3.45678 sigue");
  CHECK(tapar_ipv4("(127.0.0.1)") == "(***)");
  const std::string salida = tapar_ipv4("A 203.0.113.5:7700 y B 203.0.113.6:7701");
  CHECK(salida == "A ***:7700 y B ***:7701");
}
