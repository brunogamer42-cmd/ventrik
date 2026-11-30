#include <windows.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "directorio_vuelta_de_prueba.h"
#include "directory/arranque_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::opciones_de_prueba;
using vuelta_de_prueba::sin_nombres;
using vuelta_de_prueba::sin_redes;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {
struct EventoDeCierre {
  EventoDeCierre() : manija(CreateEventW(nullptr, TRUE, FALSE, nullptr)) { REQUIRE(manija != nullptr); }
  ~EventoDeCierre() { CloseHandle(manija); }
  EventoDeCierre(const EventoDeCierre&) = delete;
  EventoDeCierre& operator=(const EventoDeCierre&) = delete;
  HANDLE manija;
};

bool hay_linea(const std::vector<std::string>& lineas, const std::string& texto) {
  for (const auto& linea : lineas) {
    if (linea.find(texto) != std::string::npos) {
      return true;
    }
  }
  return false;
}

std::string texto_de(Clave clave) { return std::string(texto(elegir_idioma("es"), clave)); }
}

TEST_CASE("ArrancarSeCierraConElEvento") {
  auto identidad = prueba::identidad_nueva();
  RegistroDelDirectorio registro(elegir_idioma("es"), [](const std::string&) {});
  Directorio directorio(identidad, opciones_de_prueba(), nullptr, registro, sin_nombres, sin_redes);
  EventoDeCierre evento;
  std::vector<std::string> lineas;
  std::thread cerrador([&] {
    std::this_thread::sleep_for(milliseconds(200));
    SetEvent(evento.manija);
  });
  const auto antes = std::chrono::steady_clock::now();
  const int salida = arrancar(directorio, opciones_de_prueba(), L"C:\\carpeta_de_prueba", evento.manija,
                              elegir_idioma("es"), [&lineas](const std::string& linea) { lineas.push_back(linea); });
  cerrador.join();
  CHECK(salida == 0);
  CHECK(std::chrono::steady_clock::now() - antes < seconds(3));
  CHECK(hay_linea(lineas, texto_de(Clave::directorio_titulo)));
  CHECK(hay_linea(lineas, texto_de(Clave::directorio_carpeta)));
  CHECK(hay_linea(lineas, "ventrik://directorio/"));
  CHECK(hay_linea(lineas, texto_de(Clave::directorio_enlace_solo_local)));
  CHECK(hay_linea(lineas, texto_de(Clave::directorio_huella)));
  CHECK(hay_linea(lineas, directorio.huella().a_texto()));
  CHECK(hay_linea(lineas, texto_de(Clave::directorio_salir)));
  CHECK(registro.veces(EventoDirectorio::cerrando) == 1);
}

TEST_CASE("ArrancarConElPuertoOcupadoSaleConUno") {
  Montaje ocupado;
  auto opciones = opciones_de_prueba();
  opciones.escuchar.puerto = ocupado.directorio.puerto();
  auto identidad = prueba::identidad_nueva();
  RegistroDelDirectorio registro(elegir_idioma("es"), [](const std::string&) {});
  Directorio repetido(identidad, opciones, nullptr, registro, sin_nombres, sin_redes);
  EventoDeCierre evento;
  std::vector<std::string> lineas;
  const int salida = arrancar(repetido, opciones, L"C:\\carpeta_de_prueba", evento.manija, elegir_idioma("es"),
                              [&lineas](const std::string& linea) { lineas.push_back(linea); });
  CHECK(salida == 1);
  CHECK(hay_linea(lineas, texto_de(Clave::directorio_error_puerto)));
  CHECK_FALSE(hay_linea(lineas, texto_de(Clave::directorio_salir)));
}
