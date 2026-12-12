#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/guardados.h"
#include "common/protocol/bytes.h"
#include "guardados_de_prueba.h"

using ventrik::cifrado::Huella;
using ventrik::cliente::armar_guardados;
using ventrik::cliente::Guardados;
using ventrik::cliente::leer_guardados;
using ventrik::cliente::LecturaGuardados;
using ventrik::cliente::Leido;
using ventrik::cliente::ServidorGuardado;

namespace {
ServidorGuardado servidor(std::uint32_t ip, std::uint16_t puerto = 7700, std::string nombre = "Tano") {
  ServidorGuardado guardado;
  guardado.direccion = {ip, puerto};
  guardado.huella.fill(0xAB);
  guardado.nombre = std::move(nombre);
  guardado.texto = 3;
  guardado.nombre_canal = "General";
  guardado.ultima_vez_ms = 1761234567890;
  return guardado;
}

Guardados ejemplo() {
  Guardados guardados;
  guardados.tecla_hablar = 0xA4;
  guardados.por_voz = true;
  guardados.sensibilidad = 55;
  guardados.silencio = 1;
  guardados.volumen_microfono = 70;
  guardados.volumen_salida = 185;
  guardados.nombre = "Tano";
  guardados.servidores = {servidor(0xC0A80099), servidor(0x0A000001, 9000, "Ñandú")};
  guardados.servidores[1].nombre_canal.clear();
  guardados.servidores[0].leidos = {{1, 14}, {3, 0}, {9, 4000000000u}};
  return guardados;
}

std::vector<std::uint8_t> a_la_10(std::vector<std::uint8_t> bytes) {
  bytes = prueba::a_la_11(bytes);
  bytes[4] = 10;
  bytes.resize(bytes.size() - 2);
  return bytes;
}

std::vector<std::uint8_t> a_la_9(std::vector<std::uint8_t> bytes) {
  bytes = a_la_10(std::move(bytes));
  bytes[4] = 9;
  bytes.pop_back();
  bytes.erase(bytes.end() - 2 - 12, bytes.end() - 2);
  return bytes;
}

LecturaGuardados leer_sin_tocar(const std::vector<std::uint8_t>& bytes) {
  Guardados guardados;
  guardados.nombre = "sin tocar";
  const LecturaGuardados lectura = leer_guardados(bytes, guardados);
  CHECK(guardados.nombre == "sin tocar");
  return lectura;
}

}

TEST_CASE("los servidores guardados van y vuelven iguales") {
  const auto bytes = armar_guardados(ejemplo());
  REQUIRE(!bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(armar_guardados(leidos) == bytes);
  CHECK(leidos.tecla_hablar == 0xA4);
  CHECK(leidos.por_voz);
  CHECK(leidos.sensibilidad == 55);
  CHECK(leidos.silencio == 1);
  CHECK(leidos.volumen_microfono == 70);
  CHECK(leidos.volumen_salida == 185);
  CHECK(leidos.nombre == "Tano");
  REQUIRE(leidos.servidores.size() == 2);
  CHECK(leidos.servidores[0].direccion.ipv4 == 0xC0A80099);
  CHECK(leidos.servidores[0].huella[31] == 0xAB);
  CHECK(leidos.servidores[0].nombre_canal == "General");
  CHECK(leidos.servidores[0].ultima_vez_ms == 1761234567890);
  CHECK(leidos.servidores[1].direccion.puerto == 9000);
  CHECK(leidos.servidores[1].nombre == "Ñandú");
  CHECK(leidos.servidores[1].nombre_canal.empty());

  Guardados vacio;
  Guardados leido_vacio;
  CHECK(leer_guardados(armar_guardados(vacio), leido_vacio) == LecturaGuardados::leidos);
}

TEST_CASE("el archivo de servidores rechaza lo que no armó Ventrik") {
  const auto bien = armar_guardados(ejemplo());
  CHECK(leer_sin_tocar({}) == LecturaGuardados::danados);
  for (std::size_t largo = 0; largo < bien.size(); ++largo) {
    CHECK(leer_sin_tocar(std::vector<std::uint8_t>(bien.begin(), bien.begin() + largo)) ==
          LecturaGuardados::danados);
  }
  auto de_mas = bien;
  de_mas.push_back(0);
  CHECK(leer_sin_tocar(de_mas) == LecturaGuardados::danados);
  auto marca = bien;
  marca[0] ^= 1;
  CHECK(leer_sin_tocar(marca) == LecturaGuardados::danados);
  auto version = bien;
  version[4] = 16;
  CHECK(leer_sin_tocar(version) == LecturaGuardados::version_nueva);
  version[4] = 0;
  CHECK(leer_sin_tocar(version) == LecturaGuardados::danados);
  auto puerto = bien;
  puerto[24] = puerto[25] = 0;
  CHECK(leer_sin_tocar(puerto) == LecturaGuardados::danados);
  auto cantidad = bien;
  cantidad[18] = 3;
  CHECK(leer_sin_tocar(cantidad) == LecturaGuardados::danados);
  auto nombre = bien;
  nombre[14] = ' ';
  CHECK(leer_sin_tocar(nombre) == LecturaGuardados::danados);
  for (const std::uint8_t tecla : std::initializer_list<std::uint8_t>{0x01, 0x02, 0x03, 0x10, 0x11, 0x12, 0x1B, 0xFF}) {
    auto con_tecla = bien;
    con_tecla[6] = tecla;
    CHECK(leer_sin_tocar(con_tecla) == LecturaGuardados::danados);
  }
  auto modo = bien;
  modo[7] = 2;
  CHECK(leer_sin_tocar(modo) == LecturaGuardados::danados);
  auto sensibilidad = bien;
  sensibilidad[8] = 101;
  CHECK(leer_sin_tocar(sensibilidad) == LecturaGuardados::danados);
  sensibilidad[8] = 100;
  Guardados al_tope;
  CHECK(leer_guardados(sensibilidad, al_tope) == LecturaGuardados::leidos);
  for (const std::uint8_t silencio : std::initializer_list<std::uint8_t>{2, 4, 255}) {
    auto con_silencio = bien;
    con_silencio[9] = silencio;
    CHECK(leer_sin_tocar(con_silencio) == LecturaGuardados::danados);
  }
  for (const std::size_t cual : std::initializer_list<std::size_t>{10, 11}) {
    auto volumen = bien;
    volumen[cual] = 201;
    CHECK(leer_sin_tocar(volumen) == LecturaGuardados::danados);
    volumen[cual] = 200;
    Guardados al_maximo;
    CHECK(leer_guardados(volumen, al_maximo) == LecturaGuardados::leidos);
  }
}

TEST_CASE("una lista de la versión 3 se lee sin silencio y con los volúmenes al 100 %") {
  ventrik::protocolo::Escritor escritor;
  escritor.escribir_u32(0x52504B56);
  escritor.escribir_u16(3);
  escritor.escribir_u8(0xA4);
  escritor.escribir_u8(1);
  escritor.escribir_u8(40);
  escritor.escribir_texto("Tano", 64);
  escritor.escribir_u8(0);
  Guardados leidos;
  REQUIRE(leer_guardados(escritor.datos(), leidos) == LecturaGuardados::leidos);
  CHECK(leidos.por_voz);
  CHECK(leidos.sensibilidad == 40);
  CHECK(leidos.silencio == 0);
  CHECK(leidos.volumen_microfono == ventrik::cliente::kVolumenPorDefecto);
  CHECK(leidos.volumen_salida == ventrik::cliente::kVolumenPorDefecto);
  const auto nuevo = armar_guardados(leidos);
  REQUIRE(nuevo.size() == escritor.datos().size() + 10);
  CHECK(nuevo[4] == 15);
  CHECK(nuevo[9] == 0);
  CHECK(nuevo[10] == 100);
  CHECK(nuevo[11] == 100);
}

TEST_CASE("una lista de la versión 2 se lee con la tecla para hablar y la sensibilidad por defecto") {
  ventrik::protocolo::Escritor escritor;
  escritor.escribir_u32(0x52504B56);
  escritor.escribir_u16(2);
  escritor.escribir_u8(0xA5);
  escritor.escribir_texto("Tano", 64);
  escritor.escribir_u8(0);
  Guardados leidos;
  REQUIRE(leer_guardados(escritor.datos(), leidos) == LecturaGuardados::leidos);
  CHECK(leidos.tecla_hablar == 0xA5);
  CHECK_FALSE(leidos.por_voz);
  CHECK(leidos.sensibilidad == ventrik::cliente::kSensibilidadPorDefecto);
  const auto nuevo = armar_guardados(leidos);
  REQUIRE(nuevo.size() == escritor.datos().size() + 12);
  CHECK(nuevo[4] == 15);
  CHECK(nuevo[7] == 0);
  CHECK(nuevo[8] == ventrik::cliente::kSensibilidadPorDefecto);
}

TEST_CASE("la tecla para hablar es Alt izquierdo si no se eligió otra, y no puede ser un clic ni Esc") {
  for (const std::uint8_t tecla : std::initializer_list<std::uint8_t>{0x00, 0x04, 0x05, 0x06, 0x41, 0xA0, 0xA4, 0xA5, 0xFE}) {
    CHECK(ventrik::cliente::es_tecla_valida(tecla));
  }
  for (const std::uint8_t tecla : std::initializer_list<std::uint8_t>{0x01, 0x02, 0x03, 0x10, 0x11, 0x12, 0x1B, 0xFF}) {
    CHECK_FALSE(ventrik::cliente::es_tecla_valida(tecla));
  }
  CHECK(ventrik::cliente::tecla_para_hablar(0) == 0xA4);
  CHECK(ventrik::cliente::tecla_para_hablar(0x05) == 0x05);
}

TEST_CASE("no se arma un archivo de servidores con datos inválidos") {
  const auto sin_armar = [](auto cambiar) {
    Guardados guardados = ejemplo();
    cambiar(guardados);
    CHECK(armar_guardados(guardados).empty());
  };
  sin_armar([](Guardados& g) { g.nombre = " Tano"; });
  sin_armar([](Guardados& g) { g.servidores[0].leidos = {{3, 1}, {1, 1}}; });
  sin_armar([](Guardados& g) { g.servidores[0].leidos = {{1, 1}, {1, 2}}; });
  sin_armar([](Guardados& g) { g.servidores[0].leidos = {{0, 1}}; });
  sin_armar([](Guardados& g) {
    g.servidores[0].leidos.clear();
    for (std::uint32_t canal = 1; canal <= 65; ++canal) {
      g.servidores[0].leidos.push_back({canal, 0});
    }
  });
  sin_armar([](Guardados& g) { g.tecla_hablar = 0x1B; });
  sin_armar([](Guardados& g) { g.sensibilidad = 101; });
  sin_armar([](Guardados& g) { g.silencio = 2; });
  sin_armar([](Guardados& g) { g.volumen_microfono = 201; });
  sin_armar([](Guardados& g) { g.volumen_salida = 201; });
  sin_armar([](Guardados& g) { g.servidores[0].direccion.puerto = 0; });
  sin_armar([](Guardados& g) { g.servidores[0].direccion.ipv4 = 0; });
  sin_armar([](Guardados& g) { g.servidores[0].nombre.clear(); });
  sin_armar([](Guardados& g) { g.servidores[0].nombre_canal = "a\nb"; });
  sin_armar([](Guardados& g) { g.servidores[1].direccion = g.servidores[0].direccion; });
  sin_armar([](Guardados& g) { g.servidores[0].personas = {{"Sofi", 201, false}}; });
  sin_armar([](Guardados& g) { g.servidores[0].personas = {{" Sofi", 50, false}}; });
  sin_armar([](Guardados& g) { g.servidores[0].personas = {{"Sofi", 50, false}, {"Sofi", 0, true}}; });
  sin_armar([](Guardados& g) {
    for (int i = 0; i < 17; ++i) {
      g.servidores[0].personas.push_back({"P" + std::to_string(i), 50, false});
    }
  });
  sin_armar([](Guardados& g) {
    for (std::uint32_t ip = 3; ip <= 33; ++ip) {
      g.servidores.push_back(servidor(ip));
    }
  });
}

TEST_CASE("el archivo de servidores no se lee con más de 32") {
  Guardados guardados;
  guardados.nombre = "Tano";
  for (std::uint32_t ip = 1; ip <= 33; ++ip) {
    guardados.servidores.push_back(servidor(ip));
  }
  Guardados solo;
  solo.servidores = {guardados.servidores.back()};
  const auto ultimo = armar_guardados(solo);
  guardados.servidores.pop_back();
  auto bytes = armar_guardados(guardados);
  REQUIRE(bytes.size() > 18);
  bytes[18] = 33;
  bytes.insert(bytes.end(), ultimo.begin() + 15, ultimo.end());
  CHECK(leer_sin_tocar(bytes) == LecturaGuardados::danados);
  bytes[18] = 32;
  bytes.resize(bytes.size() - (ultimo.size() - 15));
  Guardados leidos;
  CHECK(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
}

TEST_CASE("una lista de la versión 1 se lee con sus servidores y sin lo leído") {
  ventrik::protocolo::Escritor escritor;
  escritor.escribir_u32(0x52504B56);
  escritor.escribir_u16(1);
  escritor.escribir_u8(0xA4);
  escritor.escribir_texto("Tano", 64);
  escritor.escribir_u8(1);
  const ServidorGuardado viejo = servidor(0xC0A80099);
  escritor.escribir_u32(viejo.direccion.ipv4);
  escritor.escribir_u16(viejo.direccion.puerto);
  escritor.escribir_bytes(viejo.huella);
  escritor.escribir_texto(viejo.nombre, 64);
  escritor.escribir_u32(viejo.texto);
  escritor.escribir_texto(viejo.nombre_canal, 64);
  escritor.escribir_u64(viejo.ultima_vez_ms);
  Guardados leidos;
  REQUIRE(leer_guardados(escritor.datos(), leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores.size() == 1);
  CHECK(leidos.servidores[0].nombre == "Tano");
  CHECK(leidos.servidores[0].leidos.empty());
  const auto nuevo = armar_guardados(leidos);
  REQUIRE(nuevo.size() == escritor.datos().size() + 45 + 8 + Huella::kBytes);
  CHECK(leidos.servidores[0].original == viejo.huella);
  CHECK(nuevo[4] == 15);
  auto con_leidos = escritor.datos();
  con_leidos.push_back(0);
  CHECK(leer_sin_tocar(con_leidos) == LecturaGuardados::danados);
}

TEST_CASE("lo leído se guarda por servidor, con canal distinto de 0, en orden y hasta 64") {
  const auto bien = armar_guardados(ejemplo());
  Guardados leidos;
  REQUIRE(leer_guardados(bien, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores[0].leidos.size() == 3);
  CHECK(leidos.servidores[0].leidos[2].numero == 4000000000u);
  CHECK(leidos.servidores[1].leidos.empty());
  const std::vector<std::uint8_t> patron = {3, 1, 0, 0, 0};
  const auto primero = std::search(bien.begin(), bien.end(), patron.begin(), patron.end());
  REQUIRE(primero != bien.end());
  auto en_cero = bien;
  en_cero[static_cast<std::size_t>(primero - bien.begin()) + 1] = 0;
  CHECK(leer_sin_tocar(en_cero) == LecturaGuardados::danados);
}

TEST_CASE("se aceptan 64 leídos por servidor y la lista más grande entra en el archivo") {
  std::string largo;
  for (int i = 0; i < 32; ++i) {
    largo += "ñ";
  }
  Guardados grande;
  grande.nombre = largo;
  for (std::uint32_t ip = 1; ip <= 32; ++ip) {
    auto uno = servidor(ip, 7700, largo);
    uno.nombre_canal = largo;
    for (std::uint32_t canal = 1; canal <= ventrik::cliente::kMaximoLeidosPorServidor; ++canal) {
      uno.leidos.push_back({canal, canal * 1000});
    }
    for (std::size_t i = 0; i < ventrik::cliente::kMaximoPersonasPorServidor; ++i) {
      uno.personas.push_back({largo.substr(0, 60) + std::to_string(10 + i), 200, true});
    }
    for (std::uint32_t canal = 1; canal <= ventrik::protocolo::kMaximoCanales; ++canal) {
      ventrik::cliente::cambiar_canal(uno.avisos, canal, {ventrik::cliente::kHastaQueLoActive, false,
                                                          ventrik::cliente::Avisar::nada});
    }
    grande.servidores.push_back(uno);
  }
  const auto bytes = armar_guardados(grande);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes.size() <= ventrik::cliente::kMaximoArchivoGuardados);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(armar_guardados(leidos) == bytes);
}

TEST_CASE("el volumen de cada persona se guarda por servidor y por nombre, hasta 16") {
  using ventrik::cliente::PersonaGuardada;
  Guardados guardados = ejemplo();
  guardados.servidores[1].personas = {{"Sofi", 0, true}, {"Ñandú", 150, false}};
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores[1].personas.size() == 2);
  CHECK(leidos.servidores[1].personas[0].silenciada);
  CHECK(leidos.servidores[1].personas[1].nombre == "Ñandú");
  CHECK(leidos.servidores[1].personas[1].volumen == 150);
  CHECK(armar_guardados(leidos) == bytes);
  auto silenciada_mal = bytes;
  silenciada_mal[silenciada_mal.size() - 5 - 17 - Huella::kBytes - 3 - 8] = 2;
  CHECK(leer_sin_tocar(silenciada_mal) == LecturaGuardados::danados);

  std::vector<PersonaGuardada> personas;
  ventrik::cliente::ajustar_persona(personas, {"Sofi", 50, false});
  ventrik::cliente::ajustar_persona(personas, {"Beto", 100, true});
  ventrik::cliente::ajustar_persona(personas, {" mal", 50, false});
  ventrik::cliente::ajustar_persona(personas, {"Ana", 201, false});
  REQUIRE(personas.size() == 2);
  CHECK(personas[0].nombre == "Beto");
  ventrik::cliente::ajustar_persona(personas, {"Sofi", 70, false});
  CHECK(personas[0].nombre == "Sofi");
  CHECK(personas[0].volumen == 70);
  ventrik::cliente::ajustar_persona(personas, {"Beto", 100, false});
  REQUIRE(personas.size() == 1);
  for (int i = 0; i < 20; ++i) {
    ventrik::cliente::ajustar_persona(personas, {"P" + std::to_string(i), 10, false});
  }
  CHECK(personas.size() == ventrik::cliente::kMaximoPersonasPorServidor);
  CHECK(personas[0].nombre == "P19");

  const std::map<std::uint32_t, ventrik::protocolo::UsuarioInfo> usuarios = {
      {3, {3, "Sofi", 1, 0}}, {7, {7, "Beto", 1, 0}}, {9, {9, "Ana", 0, 0}}};
  const auto ajustes = ventrik::cliente::ajustes_de_voz({{"Ana", 0, true}, {"Sofi", 30, false}, {"Nadie", 0, true}},
                                                        usuarios);
  CHECK(ajustes.volumenes == std::vector<std::pair<std::uint32_t, std::uint8_t>>{{3, 30}, {9, 0}});
  CHECK(ajustes.silenciados == std::vector<std::uint32_t>{9});
}

TEST_CASE("los avisos de cada servidor se guardan con sus canales, y lo fuera de rango no se lee") {
  using ventrik::cliente::Avisar;
  Guardados guardados = ejemplo();
  auto& avisos = guardados.servidores[1].avisos;
  avisos.servidor = {1761234567890, false, Avisar::todos};
  avisos.contar_todos = true;
  avisos.sonidos_de_voz = false;
  ventrik::cliente::cambiar_canal(avisos, 9, {0, true, Avisar::nada});
  ventrik::cliente::cambiar_canal(avisos, 3, {ventrik::cliente::kHastaQueLoActive, true, Avisar::como_el_servidor});
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  const auto& vuelta = leidos.servidores[1].avisos;
  CHECK(vuelta.servidor.silenciado_hasta == 1761234567890);
  CHECK_FALSE(vuelta.servidor.aun_con_mencion);
  CHECK(vuelta.servidor.avisar == Avisar::todos);
  CHECK(vuelta.contar_todos);
  CHECK_FALSE(vuelta.sonidos_de_voz);
  REQUIRE(vuelta.canales.size() == 2);
  CHECK(vuelta.canales[0].canal == 3);
  CHECK(vuelta.canales[1].ajuste.avisar == Avisar::nada);
  CHECK(leidos.servidores[0].avisos.servidor.avisar == Avisar::menciones);
  CHECK(armar_guardados(leidos) == bytes);

  const auto sin_armar = [](auto cambiar) {
    Guardados malos = ejemplo();
    cambiar(malos.servidores[0].avisos);
    CHECK(armar_guardados(malos).empty());
  };
  sin_armar([](auto& a) { a.servidor.avisar = Avisar::como_el_servidor; });
  sin_armar([](auto& a) { a.servidor.avisar = static_cast<Avisar>(4); });
  sin_armar([](auto& a) { a.canales = {{5, {}}, {4, {}}}; });
  sin_armar([](auto& a) { a.canales = {{0, {}}}; });
  sin_armar([](auto& a) { a.canales.assign(ventrik::protocolo::kMaximoCanales + 1, {}); });

  const std::size_t fin = bytes.size() - 5 - Huella::kBytes - 12 - 1 - 8;
  auto avisar_mal = bytes;
  avisar_mal[fin - 16 - 2 * 14 + 9] = 4;
  CHECK(leer_sin_tocar(avisar_mal) == LecturaGuardados::danados);
  auto aun_mal = bytes;
  aun_mal[fin - 16 - 2 * 14 + 8] = 2;
  CHECK(leer_sin_tocar(aun_mal) == LecturaGuardados::danados);
}

TEST_CASE("recordar conserva lo leído del mismo servidor, salvo que cambie la huella") {
  Guardados guardados = ejemplo();
  ventrik::cliente::recordar(guardados, servidor(0xC0A80099, 7700, "Otro"));
  REQUIRE(guardados.servidores.front().nombre == "Otro");
  CHECK(guardados.servidores.front().leidos.size() == 3);
  auto con_leidos = servidor(0xC0A80099);
  con_leidos.leidos = {{2, 5}};
  ventrik::cliente::recordar(guardados, con_leidos);
  REQUIRE(guardados.servidores.front().leidos.size() == 1);
  CHECK(guardados.servidores.front().leidos[0].canal == 2);
  auto reinstalado = servidor(0xC0A80099);
  reinstalado.huella.fill(0xCD);
  ventrik::cliente::recordar(guardados, reinstalado);
  CHECK(guardados.servidores.front().leidos.empty());
}

TEST_CASE("las huellas que quedaron atrás se guardan por servidor, hasta 16, y un archivo de la versión 7 se lee sin ellas") {
  using ventrik::cifrado::Huella;
  const auto huella = [](std::uint8_t valor) {
    Huella::Bytes bytes{};
    bytes.fill(valor);
    return Huella(bytes);
  };
  Guardados guardados = ejemplo();
  auto& primero = guardados.servidores[0];
  ventrik::cliente::cambiar_huella(primero, {huella(2), {huella(0xAB), huella(1)}});
  CHECK(primero.huella == huella(2).bytes());
  REQUIRE(primero.atras.size() == 2);
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(ventrik::cliente::huellas_atras(leidos.servidores[0]) ==
        std::vector<Huella>{huella(0xAB), huella(1)});
  CHECK(leidos.servidores[1].atras.empty());
  CHECK(armar_guardados(leidos) == bytes);
  CHECK(ventrik::cliente::conoce_huella(primero, huella(2).bytes()));
  CHECK(ventrik::cliente::conoce_huella(primero, huella(1).bytes()));
  CHECK_FALSE(ventrik::cliente::conoce_huella(primero, huella(3).bytes()));

  for (std::uint8_t i = 3; i < 30; ++i) {
    ventrik::cliente::cambiar_huella(primero, {huella(i), {huella(static_cast<std::uint8_t>(i - 1))}});
  }
  REQUIRE(primero.atras.size() == ventrik::cliente::kMaximoHuellasAtras);
  CHECK(primero.atras.back() == huella(28).bytes());
  CHECK(primero.atras.front() == huella(13).bytes());
  CHECK_FALSE(armar_guardados(guardados).empty());
  primero.atras.push_back(huella(99).bytes());
  CHECK(armar_guardados(guardados).empty());

  Guardados uno;
  uno.servidores = {servidor(0xC0A80099)};
  uno.servidores[0].original = uno.servidores[0].huella;
  const auto version_9 = a_la_9(armar_guardados(uno));
  REQUIRE(version_9.size() > 3 + Huella::kBytes);
  auto version_8 = version_9;
  version_8[4] = 8;
  version_8.erase(version_8.end() - 2 - static_cast<std::ptrdiff_t>(Huella::kBytes), version_8.end() - 2);
  REQUIRE(version_8[version_8.size() - 3] == 0);
  auto version_7 = version_8;
  version_7[4] = 7;
  version_7.erase(version_7.end() - 3);
  Guardados de_la_7;
  REQUIRE(leer_guardados(version_7, de_la_7) == LecturaGuardados::leidos);
  REQUIRE(de_la_7.servidores.size() == 1);
  CHECK(de_la_7.servidores[0].atras.empty());
  CHECK(a_la_9(armar_guardados(de_la_7)) == version_9);
  auto con_17 = version_8;
  con_17[con_17.size() - 3] = 17;
  con_17.insert(con_17.end() - 2, 17 * Huella::kBytes, std::uint8_t{5});
  CHECK(leer_sin_tocar(con_17) == LecturaGuardados::danados);
  con_17[con_17.size() - 3 - 17 * Huella::kBytes] = 16;
  con_17.erase(con_17.end() - 2 - static_cast<std::ptrdiff_t>(Huella::kBytes), con_17.end() - 2);
  Guardados con_16;
  CHECK(leer_guardados(con_17, con_16) == LecturaGuardados::leidos);
  CHECK(con_16.servidores[0].atras.size() == 16);
}

TEST_CASE("la huella original va aparte, sin tope; un archivo de la versión 8 la toma de la primera de atrás o de la actual") {
  const auto huella = [](std::uint8_t valor) {
    Huella::Bytes bytes{};
    bytes.fill(valor);
    return Huella(bytes);
  };
  Guardados guardados;
  guardados.servidores = {servidor(0xC0A80099)};
  auto& primero = guardados.servidores[0];
  primero.original = huella(9).bytes();
  for (std::uint8_t i = 1; i < 30; ++i) {
    ventrik::cliente::cambiar_huella(primero, {huella(i), {huella(static_cast<std::uint8_t>(i == 1 ? 0xAB : i - 1))}});
  }
  REQUIRE(primero.atras.size() == ventrik::cliente::kMaximoHuellasAtras);
  const auto version_9 = a_la_9(armar_guardados(guardados));
  Guardados leidos;
  REQUIRE(leer_guardados(version_9, leidos) == LecturaGuardados::leidos);
  CHECK(leidos.servidores[0].original == huella(9).bytes());
  auto version_8 = version_9;
  version_8[4] = 8;
  version_8.erase(version_8.end() - 2 - static_cast<std::ptrdiff_t>(Huella::kBytes), version_8.end() - 2);
  Guardados de_la_8;
  REQUIRE(leer_guardados(version_8, de_la_8) == LecturaGuardados::leidos);
  CHECK(de_la_8.servidores[0].original == primero.atras.front());
  primero.atras.clear();
  auto sin_atras = a_la_9(armar_guardados(guardados));
  sin_atras[4] = 8;
  sin_atras.erase(sin_atras.end() - 2 - static_cast<std::ptrdiff_t>(Huella::kBytes), sin_atras.end() - 2);
  Guardados de_la_8_sin_atras;
  REQUIRE(leer_guardados(sin_atras, de_la_8_sin_atras) == LecturaGuardados::leidos);
  CHECK(de_la_8_sin_atras.servidores[0].original == primero.huella);
}

TEST_CASE("recordar pone el servidor adelante, lo actualiza y guarda hasta 32") {
  Guardados guardados;
  CHECK(!ventrik::cliente::recordar(guardados, servidor(0)));
  CHECK(!ventrik::cliente::recordar(guardados, servidor(1, 7700, " mal")));
  CHECK(guardados.servidores.empty());
  for (std::uint32_t ip = 1; ip <= 40; ++ip) {
    ventrik::cliente::recordar(guardados, servidor(ip));
  }
  REQUIRE(guardados.servidores.size() == 32);
  CHECK(guardados.servidores.front().direccion.ipv4 == 40);
  CHECK(guardados.servidores.back().direccion.ipv4 == 9);
  ventrik::cliente::recordar(guardados, servidor(20, 7700, "Nuevo"));
  CHECK(guardados.servidores.size() == 32);
  CHECK(guardados.servidores.front().nombre == "Nuevo");
  CHECK(std::count_if(guardados.servidores.begin(), guardados.servidores.end(),
                      [](const ServidorGuardado& s) { return s.direccion.ipv4 == 20; }) == 1);
  CHECK(!armar_guardados(guardados).empty());
}

TEST_CASE("los ajustes van por clave: se guardan en orden, se conservan los que no se conocen y se validan los conocidos") {
  Guardados guardados = ejemplo();
  ventrik::cliente::poner_ajuste(guardados, ventrik::cliente::Ajuste::eco, 2);
  ventrik::cliente::poner_ajuste(guardados, ventrik::cliente::Ajuste::ruido, 2);
  guardados.ajustes[900] = {1, 2, 3};
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes[4] == 15);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(leidos.ajustes == guardados.ajustes);
  CHECK(armar_guardados(leidos) == bytes);
  CHECK(ventrik::cliente::ajuste_u8(leidos, ventrik::cliente::Ajuste::ruido) == 2);
  CHECK_FALSE(ventrik::cliente::ajuste_u8(leidos, ventrik::cliente::Ajuste::bajar_otros));

  Guardados fuera = guardados;
  fuera.ajustes[static_cast<std::uint16_t>(ventrik::cliente::Ajuste::eco)] = {3};
  CHECK(armar_guardados(fuera).empty());
  fuera = guardados;
  fuera.ajustes[static_cast<std::uint16_t>(ventrik::cliente::Ajuste::volumen_automatico)] = {1, 0};
  CHECK(armar_guardados(fuera).empty());
  fuera = guardados;
  fuera.ajustes[901] = std::vector<std::uint8_t>(ventrik::cliente::kMaximoLargoDeAjuste + 1);
  CHECK(armar_guardados(fuera).empty());
  fuera = guardados;
  fuera.ajustes[901] = std::vector<std::uint8_t>(ventrik::cliente::kMaximoLargoDeAjuste);
  CHECK_FALSE(armar_guardados(fuera).empty());
  for (std::uint16_t clave = 902; clave < 910; ++clave) {
    fuera.ajustes[clave] = std::vector<std::uint8_t>(ventrik::cliente::kMaximoLargoDeAjuste);
  }
  CHECK(armar_guardados(fuera).empty());

  auto desordenado = bytes;
  const std::size_t bloque = bytes.size() - (2 + 3 * 4 + 1 + 1 + 3 + 1 + 2 + 1 + 1);
  REQUIRE(desordenado[bloque] == 3);
  std::swap(desordenado[bloque + 2], desordenado[bloque + 2 + 5]);
  CHECK(leer_sin_tocar(desordenado) == LecturaGuardados::danados);
  auto demasiados = bytes;
  demasiados[bloque] = static_cast<std::uint8_t>(ventrik::cliente::kMaximoAjustes + 1);
  CHECK(leer_sin_tocar(demasiados) == LecturaGuardados::danados);
  auto cortado = bytes;
  cortado.pop_back();
  CHECK(leer_sin_tocar(cortado) == LecturaGuardados::danados);
}

TEST_CASE("la limpieza de la voz viene prendida en las PCs comunes y apagada en las de un núcleo, hasta que se cambia") {
  using ventrik::cliente::Bajar;
  using ventrik::cliente::Eco;
  using ventrik::cliente::Ruido;
  Guardados guardados;
  const auto comun = ventrik::cliente::limpieza_de(guardados, false);
  CHECK(comun.ruido == Ruido::media);
  CHECK(comun.eco == Eco::automatico);
  CHECK(comun.volumen);
  CHECK(comun.bajar == Bajar::nada);
  const auto debil = ventrik::cliente::limpieza_de(guardados, true);
  CHECK(debil.ruido == Ruido::apagado);
  CHECK(debil.eco == Eco::apagado);
  ventrik::cliente::poner_ajuste(guardados, ventrik::cliente::Ajuste::ruido, static_cast<std::uint8_t>(Ruido::alta));
  CHECK(ventrik::cliente::limpieza_de(guardados, true).ruido == Ruido::alta);
}

TEST_CASE("los susurros se guardan por nombre con su tecla, se validan y se traducen a los ids del servidor") {
  using ventrik::cliente::Susurro;
  using ventrik::cliente::poner_susurro;
  using ventrik::cliente::susurro_de;
  Guardados guardados = ejemplo();
  CHECK_FALSE(susurro_de(guardados, 0));
  poner_susurro(guardados, 1, Susurro{0x05, "", {"Sofi", "Meli"}});
  poner_susurro(guardados, 3, Susurro{0, "Partida 2", {}});
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  REQUIRE(susurro_de(leidos, 1));
  CHECK(susurro_de(leidos, 1)->tecla == 0x05);
  CHECK(susurro_de(leidos, 1)->personas == std::vector<std::string>{"Sofi", "Meli"});
  CHECK(susurro_de(leidos, 3)->canal == "Partida 2");
  CHECK_FALSE(susurro_de(leidos, 0));
  CHECK_FALSE(susurro_de(leidos, 4));
  poner_susurro(leidos, 1, std::nullopt);
  CHECK_FALSE(susurro_de(leidos, 1));

  poner_susurro(guardados, 0, Susurro{0x1B, "", {}});
  CHECK_FALSE(susurro_de(guardados, 0));
  poner_susurro(guardados, 0, Susurro{0, "", {"a", "b", "c", "d", "e", "f", "g", "h", "i"}});
  CHECK_FALSE(susurro_de(guardados, 0));
  poner_susurro(guardados, 0, Susurro{0, "", {""}});
  CHECK_FALSE(susurro_de(guardados, 0));
  Guardados mal = guardados;
  mal.ajustes[20] = {0, 0, 0, 9};
  CHECK(armar_guardados(mal).empty());
  mal = guardados;
  mal.ajustes[23] = {0, 0, 0, 0, 1};
  CHECK(armar_guardados(mal).empty());

  const std::vector<ventrik::protocolo::CanalInfo> canales = {
      {4, "Partida 2", ventrik::protocolo::TipoCanal::voz}, {5, "Charla", ventrik::protocolo::TipoCanal::texto}};
  const std::map<std::uint32_t, ventrik::protocolo::UsuarioInfo> usuarios = {
      {3, {3, "Meli", 1}}, {7, {7, "Sofi", 4}}, {9, {9, "Yo", 1}}};
  const auto a_personas = ventrik::cliente::destinos_de(Susurro{0, "", {"Sofi", "Meli", "Nadie"}}, 1, 9, canales, usuarios);
  CHECK(a_personas.lugar == 2);
  CHECK(a_personas.canal == 0);
  CHECK(a_personas.personas == std::vector<std::uint32_t>{3, 7});
  CHECK(ventrik::cliente::destinos_de(Susurro{0, "Charla", {}}, 0, 9, canales, usuarios).canal == 0);
  const auto al_canal = ventrik::cliente::destinos_de(Susurro{0, "Partida 2", {"Yo"}}, 3, 9, canales, usuarios);
  CHECK(al_canal.lugar == 4);
  CHECK(al_canal.canal == 4);
  CHECK(al_canal.personas.empty());
}

TEST_CASE("los ajustes de texto (idioma y dispositivos) se guardan como UTF-8 válido y con tope") {
  using ventrik::cliente::Ajuste;
  Guardados guardados = ejemplo();
  ventrik::cliente::poner_texto(guardados, Ajuste::idioma, "es");
  ventrik::cliente::poner_texto(guardados, Ajuste::microfono, "Micr\xC3\xB3" "fono USB");
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(ventrik::cliente::ajuste_texto(leidos, Ajuste::idioma) == "es");
  CHECK(ventrik::cliente::ajuste_texto(leidos, Ajuste::microfono) == "Micr\xC3\xB3" "fono USB");
  CHECK(ventrik::cliente::ajuste_texto(leidos, Ajuste::salida).empty());
  ventrik::cliente::poner_texto(leidos, Ajuste::microfono, "");
  CHECK(leidos.ajustes.count(static_cast<std::uint16_t>(Ajuste::microfono)) == 0);

  Guardados mal = guardados;
  mal.ajustes[static_cast<std::uint16_t>(Ajuste::idioma)] = {'e', 's', 'p', 'a', 'n', 'o', 'l', '!', '!'};
  CHECK(armar_guardados(mal).empty());
  mal = guardados;
  mal.ajustes[static_cast<std::uint16_t>(Ajuste::salida)] = {0xC3};
  CHECK(armar_guardados(mal).empty());
  mal = guardados;
  mal.ajustes[static_cast<std::uint16_t>(Ajuste::salida)] = {};
  CHECK(armar_guardados(mal).empty());
  mal = guardados;
  mal.ajustes[static_cast<std::uint16_t>(Ajuste::seguir_al_soltar)] = {4};
  CHECK(armar_guardados(mal).empty());
}

TEST_CASE("programa.dat versión 10 guarda las transferencias a medias, hasta 8 subidas y 32 bajadas, y uno de la 9 se lee sin ellas") {
  using ventrik::cliente::TransferenciaGuardada;
  const auto transferencia = [](bool subida, std::uint8_t cual) {
    TransferenciaGuardada t;
    t.servidor = {0xC0A80099, 7700};
    t.subida = subida;
    t.canal = 3;
    t.archivo.fill(cual);
    t.numero.fill(cual);
    t.nombre = "archivo " + std::to_string(cual) + ".bin";
    t.tamano = 1000u + cual;
    t.ruta = "C:\\Descargas\\Ventrik\\archivo.bin";
    t.huella_servidor.fill(0x5A);
    return t;
  };
  Guardados guardados = ejemplo();
  guardados.servidores[0].dia_de_bajadas = 20261101;
  guardados.servidores[0].bajado_solo_hoy = 1234;
  const std::vector<TransferenciaGuardada> originales = {transferencia(true, 1), transferencia(true, 2),
                                                         transferencia(false, 3), transferencia(false, 4)};
  guardados.a_medias = originales;
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes[4] == 15);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(armar_guardados(leidos) == bytes);
  REQUIRE(leidos.a_medias.size() == originales.size());
  for (std::size_t i = 0; i < originales.size(); ++i) {
    CHECK(leidos.a_medias[i].nombre == originales[i].nombre);
    CHECK(leidos.a_medias[i].tamano == originales[i].tamano);
    CHECK(leidos.a_medias[i].archivo == originales[i].archivo);
    CHECK(leidos.a_medias[i].numero == originales[i].numero);
    CHECK(leidos.a_medias[i].ruta == originales[i].ruta);
    CHECK(leidos.a_medias[i].subida == originales[i].subida);
  }
  CHECK(leidos.servidores[0].bajado_solo_hoy == 1234);
  CHECK(leidos.servidores[0].dia_de_bajadas == 20261101);

  for (const auto& [subida, maximo] : {std::make_pair(true, ventrik::cliente::kMaximoSubidasAMedias),
                                       std::make_pair(false, ventrik::cliente::kMaximoBajadasAMedias)}) {
    Guardados topes = ejemplo();
    for (std::size_t i = 1; i <= maximo; ++i) {
      topes.a_medias.push_back(transferencia(subida, static_cast<std::uint8_t>(i)));
    }
    CHECK_FALSE(armar_guardados(topes).empty());
    topes.a_medias.push_back(transferencia(subida, 99));
    CHECK(armar_guardados(topes).empty());
  }
  const auto rechaza = [&](const std::function<void(TransferenciaGuardada&)>& cambiar) {
    Guardados copia = ejemplo();
    auto t = transferencia(true, 1);
    cambiar(t);
    copia.a_medias.push_back(t);
    return armar_guardados(copia).empty();
  };
  CHECK(rechaza([](TransferenciaGuardada& t) { t.nombre = "CON.txt"; }));
  CHECK(rechaza([](TransferenciaGuardada& t) { t.tamano = 0; }));
  CHECK(rechaza([](TransferenciaGuardada& t) { t.ruta.clear(); }));
  CHECK(rechaza([](TransferenciaGuardada& t) { t.canal = 0; }));
  CHECK(rechaza([](TransferenciaGuardada& t) { t.servidor = {0, 7700}; }));
  Guardados demasiado = ejemplo();
  demasiado.servidores[0].bajado_solo_hoy = ventrik::cliente::kTopeBajadaSolaPorDia + 1;
  CHECK(armar_guardados(demasiado).empty());

  Guardados uno;
  uno.servidores = {servidor(0xC0A80099)};
  const auto version_9 = a_la_9(armar_guardados(uno));
  Guardados de_la_9;
  REQUIRE(leer_guardados(version_9, de_la_9) == LecturaGuardados::leidos);
  CHECK(de_la_9.a_medias.empty());
  CHECK(de_la_9.servidores[0].bajado_solo_hoy == 0);
  CHECK(armar_guardados(de_la_9) == armar_guardados(uno));
}

TEST_CASE("Los ajustes de Descargas tienen su valor de fábrica y no aceptan valores fuera de rango") {
  using ventrik::cliente::Ajuste;
  using ventrik::cliente::kTopesBajadaSola;
  using ventrik::protocolo::kVelocidades;
  Guardados guardados;
  CHECK(ventrik::cliente::tope_de_bajada_sola(guardados) == kTopesBajadaSola[ventrik::cliente::kTopeBajadaSolaDeFabrica]);
  CHECK(ventrik::cliente::velocidad_de(guardados, Ajuste::descargas_velocidad) == 0u);
  CHECK(ventrik::cliente::velocidad_de(guardados, Ajuste::subidas_velocidad) == 0u);
  ventrik::cliente::poner_ajuste(guardados, Ajuste::descargas_tope, 4);
  CHECK(ventrik::cliente::tope_de_bajada_sola(guardados) == kTopesBajadaSola[4]);
  ventrik::cliente::poner_ajuste(guardados, Ajuste::descargas_velocidad, 3);
  CHECK(ventrik::cliente::velocidad_de(guardados, Ajuste::descargas_velocidad) == kVelocidades[3]);
  ventrik::cliente::poner_ajuste(guardados, Ajuste::subidas_velocidad, 5);
  CHECK(ventrik::cliente::velocidad_de(guardados, Ajuste::subidas_velocidad) == kVelocidades[5]);
  CHECK_FALSE(armar_guardados(guardados).empty());
  for (const auto& [ajuste, valor] : {std::make_pair(Ajuste::descargas_tope, 5), std::make_pair(Ajuste::descargas_velocidad, 6),
                                      std::make_pair(Ajuste::subidas_velocidad, 6)}) {
    Guardados copia = guardados;
    ventrik::cliente::poner_ajuste(copia, ajuste, static_cast<std::uint8_t>(valor));
    CHECK(armar_guardados(copia).empty());
  }
  ventrik::cliente::poner_texto(guardados, Ajuste::descargas_carpeta, "D:\\Bajadas");
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(ventrik::cliente::ajuste_texto(leidos, Ajuste::descargas_carpeta) == "D:\\Bajadas");
  Guardados copia = guardados;
  ventrik::cliente::poner_texto(copia, Ajuste::descargas_carpeta, std::string(1025, 'c'));
  CHECK(armar_guardados(copia).empty());
  ventrik::cliente::poner_texto(copia, Ajuste::descargas_carpeta, std::string(1024, 'c'));
  CHECK_FALSE(armar_guardados(copia).empty());
}

TEST_CASE("Las transferencias a medias se retoman solo con el mismo servidor, no con otro en la misma dirección") {
  using ventrik::cliente::a_medias_de;
  using ventrik::cliente::poner_a_medias;
  using ventrik::cliente::TransferenciaGuardada;
  const auto transferencia = [](bool subida, std::uint8_t cual) {
    TransferenciaGuardada t;
    t.servidor = {0xC0A80099, 7700};
    t.subida = subida;
    t.canal = 3;
    t.archivo.fill(cual);
    t.numero.fill(cual);
    t.nombre = "archivo " + std::to_string(cual) + ".bin";
    t.tamano = 1000u + cual;
    t.ruta = "C:\\Descargas\\Ventrik\\archivo.bin";
    t.huella_servidor.fill(0x5A);
    return t;
  };

  Guardados guardados;
  guardados.a_medias = {transferencia(true, 1), transferencia(false, 2)};
  const auto datos = armar_guardados(guardados);
  REQUIRE(!datos.empty());

  Guardados leidos;
  REQUIRE(leer_guardados(datos, leidos) == LecturaGuardados::leidos);
  Huella::Bytes huella_5a;
  huella_5a.fill(0x5A);
  REQUIRE(leidos.a_medias.size() == 2u);
  REQUIRE(leidos.a_medias[0].huella_servidor == huella_5a);
  REQUIRE(leidos.a_medias[1].huella_servidor == huella_5a);

  Guardados vacia_huella;
  vacia_huella.a_medias = {transferencia(true, 1), transferencia(false, 2)};
  vacia_huella.a_medias[0].huella_servidor.fill(0);
  vacia_huella.a_medias[1].huella_servidor.fill(0);
  REQUIRE(armar_guardados(vacia_huella).empty());

  ServidorGuardado mismo;
  mismo.direccion = {0xC0A80099, 7700};
  mismo.huella.fill(0x5A);
  REQUIRE(a_medias_de(guardados, mismo).size() == 2u);

  ServidorGuardado otro = mismo;
  otro.huella.fill(0x77);
  REQUIRE(a_medias_de(guardados, otro).empty());

  otro.atras = {mismo.huella};
  REQUIRE(a_medias_de(guardados, otro).size() == 2u);

  ServidorGuardado otro_puerto;
  otro_puerto.direccion = {0xC0A80099, 7701};
  otro_puerto.huella = mismo.huella;
  REQUIRE(a_medias_de(guardados, otro_puerto).empty());

  Guardados vacio;
  ServidorGuardado otro_sin_atras;
  otro_sin_atras.direccion = {0xC0A80099, 7700};
  otro_sin_atras.huella.fill(0x77);
  poner_a_medias(vacio, otro_sin_atras, {transferencia(true, 3)});
  REQUIRE(vacio.a_medias.size() == 1u);
  REQUIRE(vacio.a_medias[0].huella_servidor == otro_sin_atras.huella);
  REQUIRE(a_medias_de(vacio, mismo).empty());
}

namespace {
using ventrik::protocolo::Camino;
using ventrik::protocolo::RelayConocido;
using ventrik::protocolo::TipoDeCamino;

ventrik::cifrado::Huella::Bytes huella_llena(std::uint8_t valor) {
  ventrik::cifrado::Huella::Bytes bytes{};
  bytes.fill(valor);
  return bytes;
}

RelayConocido relay(std::string nombre, std::uint32_t ip, std::uint8_t huella) {
  RelayConocido conocido;
  conocido.nombre = std::move(nombre);
  conocido.camino.tipo = TipoDeCamino::ipv4;
  conocido.camino.direccion = {ip, 7703};
  conocido.huella = huella_llena(huella);
  return conocido;
}

ventrik::red::Direccion direccion_v6(std::uint8_t ultimo, std::uint16_t puerto) {
  ventrik::red::Direccion direccion;
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6 = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ultimo};
  direccion.puerto = puerto;
  return direccion;
}

Guardados con_red() {
  Guardados guardados = ejemplo();
  auto& caminos = guardados.servidores[0].caminos;
  Camino directo;
  directo.tipo = TipoDeCamino::ipv4;
  directo.direccion = {0x0A000002, 7701};
  Camino por_nombre;
  por_nombre.tipo = TipoDeCamino::nombre;
  por_nombre.direccion.puerto = 7700;
  por_nombre.nombre = "casa.ejemplo.com";
  Camino v6;
  v6.tipo = TipoDeCamino::ipv6;
  v6.direccion = direccion_v6(9, 7702);
  caminos.directos = {directo, por_nombre, v6};
  caminos.relay = relay("Relay de Tano", 0xC0A80001, 0x11);
  guardados.servidores[1].direccion = direccion_v6(1, 7700);
  guardados.relays = {relay("Relay de Tano", 0xC0A80001, 0x11), relay("", 0x08080808, 0x22)};
  return guardados;
}

ventrik::cliente::BajadaRecordada bajada_de_prueba(const ServidorGuardado& servidor) {
  ventrik::cliente::BajadaRecordada bajada;
  bajada.servidor = servidor.direccion;
  bajada.huella_servidor = servidor.huella;
  bajada.archivo.fill(7);
  bajada.tamano = 1000;
  bajada.huella.fill(8);
  bajada.ruta = "C:\\Descargas\\Ventrik\\foto.jpg";
  return bajada;
}

ventrik::cliente::TransferenciaGuardada a_medias_de_prueba(const ServidorGuardado& servidor) {
  ventrik::cliente::TransferenciaGuardada transferencia;
  transferencia.servidor = servidor.direccion;
  transferencia.subida = true;
  transferencia.canal = 3;
  transferencia.archivo.fill(4);
  transferencia.numero.fill(5);
  transferencia.nombre = "archivo.bin";
  transferencia.tamano = 2000;
  transferencia.ruta = "C:\\Descargas\\Ventrik\\archivo.bin";
  transferencia.huella_servidor = servidor.huella;
  return transferencia;
}
}

TEST_CASE("programa.dat 12 guarda los caminos de cada servidor, las direcciones IPv6 y los relays conocidos") {
  Guardados guardados = con_red();
  guardados.a_medias = {a_medias_de_prueba(guardados.servidores[1])};
  guardados.bajadas = {bajada_de_prueba(guardados.servidores[1])};
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes[4] == 15);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(armar_guardados(leidos) == bytes);
  REQUIRE(leidos.servidores.size() == 2);
  const auto& caminos = leidos.servidores[0].caminos;
  REQUIRE(caminos.directos.size() == 3);
  CHECK(caminos.directos[0].tipo == TipoDeCamino::ipv4);
  CHECK(caminos.directos[0].direccion == guardados.servidores[0].caminos.directos[0].direccion);
  CHECK(caminos.directos[1].tipo == TipoDeCamino::nombre);
  CHECK(caminos.directos[1].nombre == "casa.ejemplo.com");
  CHECK(caminos.directos[1].direccion.puerto == 7700);
  CHECK(caminos.directos[2].direccion == direccion_v6(9, 7702));
  REQUIRE(caminos.relay);
  CHECK(caminos.relay->nombre == "Relay de Tano");
  CHECK(caminos.relay->huella == huella_llena(0x11));
  CHECK(leidos.servidores[1].direccion == direccion_v6(1, 7700));
  CHECK(leidos.servidores[1].caminos.directos.empty());
  CHECK_FALSE(leidos.servidores[1].caminos.relay);
  REQUIRE(leidos.a_medias.size() == 1);
  CHECK(leidos.a_medias[0].servidor == direccion_v6(1, 7700));
  REQUIRE(leidos.bajadas.size() == 1);
  CHECK(leidos.bajadas[0].servidor == direccion_v6(1, 7700));
  REQUIRE(leidos.relays.size() == 2);
  CHECK(leidos.relays[0].nombre == "Relay de Tano");
  CHECK(leidos.relays[0].camino.direccion == ventrik::red::Direccion{0xC0A80001, 7703});
  CHECK(leidos.relays[1].nombre.empty());
  CHECK(leidos.relays[1].huella == huella_llena(0x22));
}

TEST_CASE("Un programa.dat 11 se lee igual, sin caminos ni relays, y al guardar se escribe el 13") {
  Guardados guardados = ejemplo();
  guardados.a_medias = {a_medias_de_prueba(guardados.servidores[0])};
  guardados.bajadas = {bajada_de_prueba(guardados.servidores[0])};
  const auto actual = armar_guardados(guardados);
  REQUIRE_FALSE(actual.empty());
  const auto de_la_11 = prueba::a_la_11(actual);
  CHECK(de_la_11.size() == actual.size() - (2 * 3 + 1 + 1 + 1 + 1) - 10 * guardados.servidores.size());
  Guardados leidos;
  REQUIRE(leer_guardados(de_la_11, leidos) == LecturaGuardados::leidos);
  CHECK(leidos.relays.empty());
  for (const auto& servidor : leidos.servidores) {
    CHECK(servidor.caminos.directos.empty());
    CHECK_FALSE(servidor.caminos.relay);
  }
  REQUIRE(leidos.a_medias.size() == 1);
  CHECK(leidos.a_medias[0].servidor == guardados.servidores[0].direccion);
  REQUIRE(leidos.bajadas.size() == 1);
  CHECK(leidos.bajadas[0].servidor == guardados.servidores[0].direccion);
  CHECK(armar_guardados(leidos) == actual);
  auto con_cola = de_la_11;
  con_cola.push_back(0);
  CHECK(leer_sin_tocar(con_cola) == LecturaGuardados::danados);
}

TEST_CASE("Los relays guardados son hasta 8, con nombre válido y sin huellas repetidas, y la red de cada servidor se valida") {
  const auto armado = [](auto cambiar) {
    Guardados guardados = con_red();
    cambiar(guardados);
    return !armar_guardados(guardados).empty();
  };
  CHECK(armado([](Guardados&) {}));
  CHECK(armado([](Guardados& g) {
    g.relays.clear();
    for (std::uint8_t i = 1; i <= ventrik::protocolo::kMaximoRelays; ++i) {
      g.relays.push_back(relay("R" + std::to_string(i), 0x08080800u + i, i));
    }
  }));
  CHECK_FALSE(armado([](Guardados& g) {
    g.relays.clear();
    for (std::uint8_t i = 1; i <= ventrik::protocolo::kMaximoRelays + 1; ++i) {
      g.relays.push_back(relay("R" + std::to_string(i), 0x08080800u + i, i));
    }
  }));
  CHECK_FALSE(armado([](Guardados& g) { g.relays[1].huella = g.relays[0].huella; }));
  CHECK_FALSE(armado([](Guardados& g) { g.relays[0].nombre = " Relay"; }));
  CHECK_FALSE(armado([](Guardados& g) { g.relays[0].nombre = "a\nb"; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[1].direccion.zona = 3; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[1].direccion.ipv6 = {}; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[1].direccion.puerto = 0; }));
  CHECK_FALSE(armado([](Guardados& g) {
    g.servidores[0].caminos.directos.resize(ventrik::protocolo::kMaximoCaminosDirectos + 1,
                                            g.servidores[0].caminos.directos[0]);
  }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[1].nombre = "localhost"; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.relay->nombre = " Relay"; }));
  CHECK_FALSE(armado([](Guardados& g) { g.a_medias = {a_medias_de_prueba(g.servidores[1])}; g.a_medias[0].servidor.zona = 2; }));

  Guardados sin_relays = con_red();
  sin_relays.relays.clear();
  auto bytes = armar_guardados(sin_relays);
  REQUIRE_FALSE(bytes.empty());
  REQUIRE(bytes.back() == 0);
  REQUIRE(bytes[bytes.size() - 2] == 0);
  const auto con = [&](const std::vector<std::uint8_t>& huellas) {
    auto copia = bytes;
    copia[copia.size() - 2] = static_cast<std::uint8_t>(huellas.size());
    std::uint32_t ip = 0x08080800u;
    for (const std::uint8_t huella : huellas) {
      ventrik::protocolo::Escritor escritor;
      ventrik::protocolo::escribir_relay(escritor, relay("Relay", ++ip, huella));
      REQUIRE(escritor.ok());
      copia.insert(copia.end() - 1, escritor.datos().begin(), escritor.datos().end());
    }
    return copia;
  };
  Guardados ocho;
  CHECK(leer_guardados(con({1, 2, 3, 4, 5, 6, 7, 8}), ocho) == LecturaGuardados::leidos);
  CHECK(ocho.relays.size() == ventrik::protocolo::kMaximoRelays);
  CHECK(leer_sin_tocar(con({1, 2, 3, 4, 5, 6, 7, 8, 9})) == LecturaGuardados::danados);
  CHECK(leer_sin_tocar(con({1, 1})) == LecturaGuardados::danados);
}

TEST_CASE("Los ajustes de red: usar el relay viene prendido y buscar en la red local al abrir, apagado; solo valen 0 o 1") {
  using ventrik::cliente::Ajuste;
  CHECK(static_cast<int>(Ajuste::usar_relay) == 94);
  CHECK(static_cast<int>(Ajuste::buscar_red_local_al_abrir) == 95);
  CHECK(ventrik::cliente::kUsarRelayDeFabrica == 1);
  CHECK(ventrik::cliente::kBuscarRedLocalDeFabrica == 0);
  Guardados guardados = ejemplo();
  CHECK(ventrik::cliente::ajuste_o(guardados, Ajuste::usar_relay, ventrik::cliente::kUsarRelayDeFabrica) == 1);
  CHECK(ventrik::cliente::ajuste_o(guardados, Ajuste::buscar_red_local_al_abrir,
                                   ventrik::cliente::kBuscarRedLocalDeFabrica) == 0);
  for (const Ajuste ajuste : {Ajuste::usar_relay, Ajuste::buscar_red_local_al_abrir}) {
    Guardados copia = guardados;
    ventrik::cliente::poner_ajuste(copia, ajuste, 1);
    const auto bytes = armar_guardados(copia);
    REQUIRE_FALSE(bytes.empty());
    Guardados leidos;
    REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
    CHECK(ventrik::cliente::ajuste_u8(leidos, ajuste) == std::optional<std::uint8_t>(1));
    ventrik::cliente::poner_ajuste(copia, ajuste, 2);
    CHECK(armar_guardados(copia).empty());
  }
}

TEST_CASE("Una IPv4 metida en IPv6 no se guarda así: recordar y buscar_guardado la pasan a IPv4") {
  ventrik::red::Direccion mapeada;
  mapeada.familia = ventrik::red::Familia::ipv6;
  mapeada.ipv6 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xC0, 0xA8, 0x00, 0x99};
  mapeada.puerto = 7700;
  Guardados mal = ejemplo();
  mal.servidores[1].direccion = mapeada;
  mal.servidores[1].direccion.ipv6[15] = 0x98;
  CHECK(armar_guardados(mal).empty());

  Guardados guardados = ejemplo();
  ServidorGuardado nuevo = servidor(0, 7700, "Nuevo");
  nuevo.direccion = mapeada;
  REQUIRE(ventrik::cliente::recordar(guardados, nuevo));
  REQUIRE(guardados.servidores.size() == 2);
  CHECK(guardados.servidores[0].direccion == ventrik::red::Direccion{0xC0A80099, 7700});
  CHECK(guardados.servidores[0].nombre == "Nuevo");
  CHECK(guardados.servidores[0].leidos.size() == 3);
  CHECK(guardados.servidores[1].direccion == ventrik::red::Direccion{0x0A000001, 9000});
  CHECK_FALSE(armar_guardados(guardados).empty());

  const ServidorGuardado* encontrado = ventrik::cliente::buscar_guardado(guardados, mapeada);
  REQUIRE(encontrado != nullptr);
  CHECK(encontrado == &guardados.servidores[0]);
  mapeada.ipv6[15] = 0x98;
  CHECK(ventrik::cliente::buscar_guardado(guardados, mapeada) == nullptr);
}

TEST_CASE("Los caminos y los relays se revisan como al escribir, y al recordar se sacan los que no se pueden guardar") {
  const auto armado = [](auto cambiar) {
    Guardados guardados = con_red();
    cambiar(guardados);
    return !armar_guardados(guardados).empty();
  };
  CHECK(armado([](Guardados&) {}));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[0].direccion.ipv4 = 0; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[0].direccion.ipv4 = 0xFFFFFFFF; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[0].direccion.ipv4 = 0xE0000001; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[0].direccion.puerto = 0; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[1].direccion.puerto = 0; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[2].direccion.ipv6 = {}; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[2].direccion.ipv6[0] = 0xFF; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[2].tipo = TipoDeCamino::ipv4; }));
  CHECK_FALSE(armado([](Guardados& g) {
    g.servidores[0].caminos.directos[2].direccion.ipv6 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 8, 8, 8, 8};
  }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.directos[1] = g.servidores[0].caminos.directos[0]; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.relay->huella = {}; }));
  CHECK_FALSE(armado([](Guardados& g) { g.servidores[0].caminos.relay->camino.direccion.ipv4 = 0; }));
  CHECK_FALSE(armado([](Guardados& g) { g.relays[1].huella = {}; }));
  CHECK_FALSE(armado([](Guardados& g) { g.relays[1].camino.direccion.ipv4 = 0xE0000001; }));

  Guardados sin_relays = con_red();
  sin_relays.relays.clear();
  const auto bytes = armar_guardados(sin_relays);
  REQUIRE_FALSE(bytes.empty());
  REQUIRE(bytes.back() == 0);
  REQUIRE(bytes[bytes.size() - 2] == 0);
  const auto con_relay = [&](const RelayConocido& uno) {
    auto copia = bytes;
    copia[copia.size() - 2] = 1;
    ventrik::protocolo::Escritor escritor;
    ventrik::protocolo::escribir_relay(escritor, uno);
    REQUIRE(escritor.ok());
    copia.insert(copia.end() - 1, escritor.datos().begin(), escritor.datos().end());
    return copia;
  };
  Guardados bueno;
  CHECK(leer_guardados(con_relay(relay("Relay", 0x08080808, 1)), bueno) == LecturaGuardados::leidos);
  CHECK(leer_sin_tocar(con_relay(relay("Relay", 0x08080808, 0))) == LecturaGuardados::danados);
  CHECK(leer_sin_tocar(con_relay(relay("Relay", 0, 1))) == LecturaGuardados::danados);
  CHECK(leer_sin_tocar(con_relay(relay("Relay", 0xFFFFFFFF, 1))) == LecturaGuardados::danados);
  CHECK(leer_sin_tocar(con_relay(relay("Relay", 0xE0000001, 1))) == LecturaGuardados::danados);

  Guardados guardados = con_red();
  ServidorGuardado servidor = guardados.servidores[0];
  const auto buenos = servidor.caminos.directos;
  Camino malo;
  malo.tipo = TipoDeCamino::ipv4;
  malo.direccion = {0, 7700};
  servidor.caminos.directos = {malo, buenos[0], buenos[0], buenos[1], buenos[2]};
  servidor.caminos.relay->huella = {};
  REQUIRE(ventrik::cliente::recordar(guardados, servidor));
  const auto& recordado = guardados.servidores[0];
  REQUIRE(recordado.caminos.directos.size() == 3);
  CHECK(recordado.caminos.directos[0].direccion == buenos[0].direccion);
  CHECK(recordado.caminos.directos[1].nombre == "casa.ejemplo.com");
  CHECK(recordado.caminos.directos[2].direccion == direccion_v6(9, 7702));
  CHECK_FALSE(recordado.caminos.relay);
  CHECK_FALSE(armar_guardados(guardados).empty());
}

TEST_CASE("programa.dat 13: la cabecera guarda el nombre del servidor aparte del apodo") {
  static_assert(std::is_same_v<decltype(ServidorGuardado::nombre_servidor), std::string>);
  const ServidorGuardado vacio;
  CHECK(vacio.nombre_servidor.empty());
  const ServidorGuardado llaves = {ventrik::red::Direccion{0xC0A80001, 7700}, {}, "Bruno", 0, {}, 0};
  CHECK(llaves.nombre == "Bruno");
  CHECK(llaves.nombre_servidor.empty());
}

TEST_CASE("programa.dat 13 guarda el nombre que dijo el servidor, aparte del apodo con que se entra") {
  Guardados guardados = ejemplo();
  guardados.servidores[0].nombre_servidor = "Sala de Bruno";
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes[4] == 15);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores.size() == 2);
  CHECK(leidos.servidores[0].nombre_servidor == "Sala de Bruno");
  CHECK(leidos.servidores[0].nombre == guardados.servidores[0].nombre);
  CHECK(leidos.servidores[1].nombre_servidor.empty());
  CHECK(armar_guardados(leidos) == bytes);
}

TEST_CASE("Un programa.dat 12 se lee con el nombre del servidor vacío, y al guardar se escribe el 13") {
  Guardados guardados = ejemplo();
  guardados.a_medias = {a_medias_de_prueba(guardados.servidores[0])};
  guardados.bajadas = {bajada_de_prueba(guardados.servidores[0])};
  const auto actual = armar_guardados(guardados);
  REQUIRE_FALSE(actual.empty());
  const auto de_la_12 = prueba::a_la_12(actual);
  CHECK(de_la_12[4] == 12);
  CHECK(de_la_12.size() == actual.size() - 1 - 10 * guardados.servidores.size());
  Guardados leidos;
  REQUIRE(leer_guardados(de_la_12, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores.size() == 2);
  for (const auto& servidor : leidos.servidores) {
    CHECK(servidor.nombre_servidor.empty());
  }
  CHECK(armar_guardados(leidos) == actual);
  auto con_cola = de_la_12;
  con_cola.push_back(0);
  CHECK(leer_sin_tocar(con_cola) == LecturaGuardados::danados);
}

TEST_CASE("El nombre del servidor se valida como un nombre: no se arma uno inválido y recordar lo descarta") {
  for (const std::string malo : {std::string(65, 'a'), std::string("\xC3"), std::string("a\nb")}) {
    Guardados guardados = ejemplo();
    guardados.servidores[0].nombre_servidor = malo;
    CHECK(armar_guardados(guardados).empty());
    auto servidor = guardados.servidores[0];
    Guardados vacios;
    CHECK(ventrik::cliente::recordar(vacios, servidor));
    REQUIRE(vacios.servidores.size() == 1);
    CHECK(vacios.servidores[0].nombre_servidor.empty());
  }
  Guardados guardados = ejemplo();
  guardados.servidores[0].nombre_servidor = std::string(33, 'a');
  CHECK(armar_guardados(guardados).empty());
  guardados.servidores[0].nombre_servidor = std::string(32, 'a');
  CHECK_FALSE(armar_guardados(guardados).empty());
}

TEST_CASE("Filtro6688 dos servidores con el mismo relay y otra huella quedan como dos guardados") {
  using ventrik::cliente::buscar_guardado;
  using ventrik::cliente::recordar;
  const ventrik::red::Direccion por_relay{0x08080801u, 7703};
  Guardados guardados;
  ServidorGuardado a = servidor(0x08080801u, 7703, "Uno");
  a.caminos.relay = relay("R", 0x08080801u, 1);
  ServidorGuardado b = a;
  b.nombre = "Dos";
  b.huella = huella_llena(0xCD);
  REQUIRE(recordar(guardados, a));
  REQUIRE(recordar(guardados, b));
  REQUIRE(guardados.servidores.size() == 2);
  CHECK_FALSE(armar_guardados(guardados).empty());
  const ServidorGuardado* hallado_a = buscar_guardado(guardados, por_relay, a.huella);
  const ServidorGuardado* hallado_b = buscar_guardado(guardados, por_relay, b.huella);
  REQUIRE(hallado_a != nullptr);
  REQUIRE(hallado_b != nullptr);
  CHECK(hallado_a->nombre == "Uno");
  CHECK(hallado_b->nombre == "Dos");
  CHECK(buscar_guardado(guardados, por_relay, huella_llena(0xEE)) == nullptr);

  Guardados repetidos = guardados;
  repetidos.servidores[1].huella = repetidos.servidores[0].huella;
  CHECK(armar_guardados(repetidos).empty());

  ServidorGuardado a_otra_vez = a;
  a_otra_vez.nombre = "Uno bis";
  REQUIRE(recordar(guardados, a_otra_vez));
  REQUIRE(guardados.servidores.size() == 2);
  CHECK(guardados.servidores[0].nombre == "Uno bis");
  CHECK(guardados.servidores[1].nombre == "Dos");

  ServidorGuardado rotado = a;
  rotado.nombre = "Uno rotado";
  rotado.huella = huella_llena(0x99);
  rotado.atras = {a.huella};
  REQUIRE(recordar(guardados, rotado));
  REQUIRE(guardados.servidores.size() == 2);
  CHECK(guardados.servidores[0].nombre == "Uno rotado");
  CHECK(buscar_guardado(guardados, por_relay, a.huella) == &guardados.servidores[0]);

  ServidorGuardado directo = servidor(0x08080801u, 7703, "Directo");
  directo.huella = huella_llena(0x77);
  REQUIRE(recordar(guardados, directo));
  REQUIRE(guardados.servidores.size() == 1);
  CHECK(guardados.servidores[0].nombre == "Directo");
  CHECK(buscar_guardado(guardados, por_relay, huella_llena(0xEE)) == &guardados.servidores[0]);
  CHECK(buscar_guardado(guardados, por_relay) == &guardados.servidores[0]);
}

TEST_CASE("Filtro6692 una conexion solo por relay sin relay guardable no se guarda ni borra las otras") {
  using ventrik::cliente::buscar_guardado;
  using ventrik::cliente::recordar;
  const ventrik::red::Direccion por_relay{0x08080801u, 7703};
  Guardados guardados;
  ServidorGuardado a = servidor(0x08080801u, 7703, "Uno");
  a.caminos.relay = relay("R", 0x08080801u, 1);
  ServidorGuardado b = a;
  b.nombre = "Dos";
  b.huella = huella_llena(0xCD);
  REQUIRE(recordar(guardados, a, true));
  REQUIRE(recordar(guardados, b, true));
  REQUIRE(guardados.servidores.size() == 2);

  ServidorGuardado malo = a;
  malo.nombre = "Malo";
  malo.huella = huella_llena(0x55);
  malo.caminos.relay = relay("R", 0x08080801u, 0);
  CHECK_FALSE(recordar(guardados, malo, true));
  malo.caminos.relay.reset();
  CHECK_FALSE(recordar(guardados, malo, true));
  REQUIRE(guardados.servidores.size() == 2);
  CHECK(buscar_guardado(guardados, por_relay, huella_llena(0x55)) == nullptr);
  CHECK(buscar_guardado(guardados, por_relay, a.huella)->nombre == "Uno");
  CHECK(buscar_guardado(guardados, por_relay, b.huella)->nombre == "Dos");

  ServidorGuardado tres = a;
  tres.nombre = "Tres";
  tres.huella = huella_llena(0x66);
  CHECK(recordar(guardados, tres, true));
  CHECK(guardados.servidores.size() == 3);

  const ventrik::red::Direccion propia{0xC0A80001u, 7700};
  ServidorGuardado directo = servidor(0xC0A80001u, 7700, "Directo");
  directo.caminos.relay = relay("R", 0x08080801u, 0);
  CHECK(recordar(guardados, directo, false));
  REQUIRE(buscar_guardado(guardados, propia) != nullptr);
  CHECK_FALSE(buscar_guardado(guardados, propia)->caminos.relay);
  ServidorGuardado otro_directo = servidor(0xC0A80002u, 7700, "Otro");
  otro_directo.caminos.relay = relay("R", 0x08080801u, 0);
  CHECK(recordar(guardados, otro_directo));
  CHECK(guardados.servidores.size() == 5);
}

TEST_CASE("Invitar gente: las opciones elegidas quedan en programa.dat y vuelven al abrir Ventrik") {
  using ventrik::cliente::opciones_de_invitar;
  using ventrik::cliente::recordar_opciones_de_invitar;
  const ventrik::protocolo::OpcionesDeInvitacion de_siempre;
  Guardados guardados;
  auto opciones = opciones_de_invitar(guardados);
  CHECK(opciones.vence == de_siempre.vence);
  CHECK(opciones.usos == de_siempre.usos);
  CHECK_FALSE(opciones.sin_contrasena);
  CHECK_FALSE(opciones.temporal);
  CHECK_FALSE(recordar_opciones_de_invitar(guardados, opciones));
  opciones.vence = 2;
  opciones.usos = 3;
  opciones.sin_contrasena = true;
  opciones.temporal = true;
  CHECK(recordar_opciones_de_invitar(guardados, opciones));
  CHECK_FALSE(recordar_opciones_de_invitar(guardados, opciones));
  Guardados leidos;
  REQUIRE(leer_guardados(armar_guardados(guardados), leidos) == LecturaGuardados::leidos);
  const auto vueltas = opciones_de_invitar(leidos);
  CHECK(vueltas.vence == 2);
  CHECK(vueltas.usos == 3);
  CHECK(vueltas.sin_contrasena);
  CHECK(vueltas.temporal);
  CHECK_FALSE(vueltas.un_solo_uso);
  opciones.temporal = false;
  CHECK(recordar_opciones_de_invitar(leidos, opciones));
  CHECK_FALSE(opciones_de_invitar(leidos).temporal);
  opciones.vence = 200;
  CHECK_FALSE(recordar_opciones_de_invitar(leidos, opciones));
  CHECK(opciones_de_invitar(leidos).vence == 2);
}

TEST_CASE("Invitar gente: un valor guardado fuera de rango vuelve al de siempre sin dañar programa.dat") {
  using ventrik::cliente::Ajuste;
  using ventrik::cliente::opciones_de_invitar;
  using ventrik::cliente::poner_ajuste;
  const ventrik::protocolo::OpcionesDeInvitacion de_siempre;
  Guardados guardados;
  poner_ajuste(guardados, Ajuste::invitar_vence, 200);
  poner_ajuste(guardados, Ajuste::invitar_usos, 77);
  poner_ajuste(guardados, Ajuste::invitar_sin_contrasena, 5);
  poner_ajuste(guardados, Ajuste::invitar_temporal, 2);
  Guardados leidos;
  REQUIRE(leer_guardados(armar_guardados(guardados), leidos) == LecturaGuardados::leidos);
  auto opciones = opciones_de_invitar(leidos);
  CHECK(ventrik::protocolo::es_opciones_de_invitacion_validas(opciones));
  CHECK(opciones.vence == de_siempre.vence);
  CHECK(opciones.usos == de_siempre.usos);
  CHECK_FALSE(opciones.sin_contrasena);
  CHECK_FALSE(opciones.temporal);
  poner_ajuste(leidos, Ajuste::invitar_vence, 1);
  opciones = opciones_de_invitar(leidos);
  CHECK(opciones.vence == 1);
  CHECK(opciones.usos == de_siempre.usos);
  leidos.ajustes[static_cast<std::uint16_t>(Ajuste::invitar_vence)] = {1, 2};
  CHECK(opciones_de_invitar(leidos).vence == de_siempre.vence);
}
