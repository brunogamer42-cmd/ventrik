#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "directory/opciones_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

static_assert(kMaximoRelaysPropios == 4, "relays propios");
static_assert(kMaximoCuerpoDirectorio == 8192, "cuerpo");
static_assert(std::is_same<Instante, relay::Instante>::value, "instante");
static_assert(std::is_same<Reloj, relay::Reloj>::value, "reloj");
static_assert(std::is_same<decltype(OpcionesDirectorio::fichas), std::size_t>::value, "fichas");
static_assert(std::is_same<decltype(OpcionesDirectorio::dificultad), std::uint8_t>::value, "dificultad");
static_assert(std::is_same<decltype(OpcionesDirectorio::renovar_listado), std::uint16_t>::value, "renovar");
static_assert(std::is_same<decltype(OpcionesDirectorio::relays_propios), std::vector<protocolo::EnlaceDeRelay>>::value,
              "relays");
static_assert(std::is_same<decltype(LineaDeComandos::opciones), OpcionesDirectorio>::value, "opciones");
static_assert(std::is_same<decltype(&leer_linea_de_comandos), LineaDeComandos (*)(int, wchar_t**)>::value, "leer");

TEST_CASE("DirectorioCabOpcionesValoresDeFabrica") {
  const OpcionesDirectorio o;
  CHECK(o.escuchar.ipv4 == 0);
  CHECK(o.escuchar.puerto == red::kPuertoDirectorio);
  CHECK(o.carpeta.empty());
  CHECK(o.direccion_publica.empty());
  CHECK(o.relays_propios.empty());
  CHECK_FALSE(o.sin_consola);
  CHECK(o.fichas == 2000);
  CHECK(o.bytes_de_fichas == 1048576);
  CHECK(o.fichas_por_ip == 4);
  CHECK(o.fichas_por_red == 8);
  CHECK(o.fichas_por_relay == 32);
  CHECK(o.pendientes_por_relay == 4);
  CHECK(o.pendientes_por_relay_por_ip == 1);
  CHECK(o.pendientes_en_total == 200);
  CHECK(o.bytes_de_pendientes == 131072);
  CHECK(o.castigo_por_pendiente == std::chrono::seconds(600));
  CHECK(o.casi_lleno_por_mil == 900);
  CHECK(o.muy_lleno_por_mil == 975);
  CHECK(o.dificultad == 18);
  CHECK(o.dificultad_alta == 20);
  CHECK(o.nuevas_por_ip_por_minuto == doctest::Approx(4));
  CHECK(o.nuevas_por_segundo == doctest::Approx(10));
  CHECK(o.sin_lista_al_arrancar == std::chrono::seconds(360));
  CHECK(o.listas_por_ip == 2);
  CHECK(o.ventana_de_listas == std::chrono::minutes(10));
  CHECK(o.bytes_de_lista_por_minuto == doctest::Approx(6291456));
  CHECK(o.listas_a_la_vez == 32);
  CHECK(o.sin_avance_en_lista == std::chrono::seconds(15));
  CHECK(o.entre_fotos == std::chrono::seconds(60));
  CHECK(o.renovar_listado == 300);
  CHECK(o.renovar_pendiente == 60);
  CHECK(o.margen_de_vencimiento == std::chrono::seconds(60));
  CHECK(o.comprobar_cada == std::chrono::minutes(10));
  CHECK(o.entre_comprobaciones == std::chrono::seconds(60));
  CHECK(o.fallas_para_sacar == 3);
  CHECK(o.plazo_de_comprobacion == std::chrono::seconds(10));
  CHECK(o.plazo_de_un_nombre == std::chrono::seconds(30));
  CHECK(o.comprobaciones_a_la_vez == 32);
  CHECK(o.comprobaciones_por_destino == 4);
  CHECK(o.entre_conexiones_por_destino == std::chrono::seconds(1));
  CHECK(o.cortes_por_clase_por_minuto == 1);
  CHECK(o.nombres_nuevos_por_ip_por_dia == 8);
  CHECK(o.nombres_por_guardar == 2000);
  CHECK(o.entre_redes == std::chrono::seconds(60));
  CHECK(o.tiempo_para_saludar == std::chrono::milliseconds(10000));
  CHECK(o.plazo_de_tarea == std::chrono::seconds(60));
  CHECK(o.consultas_por_ip == 4);
  CHECK(o.consultas_por_bloque == 16);
  CHECK(o.consultas_en_total == 256);
  CHECK(o.consultas_reservadas == 64);
}

TEST_CASE("DirectorioCabOpcionesLineaDeComandosCorreAlInicio") {
  const LineaDeComandos linea;
  CHECK(linea.pedido == Pedido::correr);
  CHECK(linea.opciones.escuchar.puerto == 7702);
}

TEST_CASE("DirectorioCabOpcionesNombresDeArchivo") {
  CHECK(std::wstring(kArchivoBaseDirectorio) == L"\\directorio.db");
  CHECK(std::wstring(kArchivoRegistroDirectorio) == L"\\registro.txt");
}
