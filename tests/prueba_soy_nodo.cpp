#include "common/protocol/caminos.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/mensajes.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

namespace {

ConfigDeLista publica() {
  ConfigDeLista lista;
  lista.aparecer = true;
  return lista;
}

}

TEST_CASE("SoyNodoNumerosDeMensajes") {
  CHECK(static_cast<int>(TipoMensaje::nodo_hola) == 126);
  CHECK(static_cast<int>(TipoMensaje::nodo_cajones) == 127);
  CHECK(static_cast<int>(TipoMensaje::nodo_indice) == 128);
  CHECK(static_cast<int>(TipoMensaje::nodo_pedir_fichas) == 129);
  CHECK(static_cast<int>(TipoMensaje::nodo_fichas) == 130);
  CHECK(static_cast<int>(TipoMensaje::nodo_listo) == 131);
}

TEST_CASE("SoyNodoClasicaNoEsNodo") {
  CHECK_FALSE(puede_ser_nodo(true, ConfigDeRed{}, publica()));
}

TEST_CASE("SoyNodoServidorPorRelayNoEsNodo") {
  ConfigDeRed red;
  red.usar_relay = true;
  red.relays.push_back(RelayConocido{});
  CHECK_FALSE(puede_ser_nodo(false, red, publica()));
}

TEST_CASE("SoyNodoRelayMarcadoSinRelaysEsNodoComoApagado") {
  ConfigDeRed red;
  red.usar_relay = true;
  CHECK(puede_ser_nodo(false, red, publica()));
  CHECK(puede_ser_nodo(false, ConfigDeRed{}, publica()));
}

TEST_CASE("SoyNodoSinAparecerNoEsNodo") {
  CHECK_FALSE(puede_ser_nodo(false, ConfigDeRed{}, ConfigDeLista{}));
}
