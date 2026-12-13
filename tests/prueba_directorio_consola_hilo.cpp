#include <ostream>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>

#include "common/red/red.h"
#include "common/textos.h"
#include "directory/buzon.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

namespace {
bool despertado(const red::Despertador& despertador) {
  return red::esperar(despertador.socket(), true, false, std::chrono::milliseconds(0)) == red::Espera::lista;
}

class EntradaSinConsola {
 public:
  EntradaSinConsola() : antes_(GetStdHandle(STD_INPUT_HANDLE)) {
    nulo_ = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (nulo_ != INVALID_HANDLE_VALUE) {
      SetStdHandle(STD_INPUT_HANDLE, nulo_);
    }
  }
  ~EntradaSinConsola() {
    SetStdHandle(STD_INPUT_HANDLE, antes_);
    if (nulo_ != INVALID_HANDLE_VALUE) {
      CloseHandle(nulo_);
    }
  }
  EntradaSinConsola(const EntradaSinConsola&) = delete;
  EntradaSinConsola& operator=(const EntradaSinConsola&) = delete;
  bool ok() const { return nulo_ != INVALID_HANDLE_VALUE; }

 private:
  HANDLE antes_;
  HANDLE nulo_ = INVALID_HANDLE_VALUE;
};
}

TEST_CASE("ColaConTopeDeDieciseis") {
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  red::Despertador despertador;
  REQUIRE(despertador.ok());
  ColaDeConsola cola(despertador, elegir_idioma("es"));
  for (int i = 0; i < 16; ++i) {
    CHECK(cola.poner("linea " + std::to_string(i)));
  }
  CHECK_FALSE(cola.poner("la diecisiete"));
  const auto tomadas = cola.tomar();
  REQUIRE(tomadas.size() == 16);
  CHECK(tomadas.front() == "linea 0");
  CHECK(tomadas.back() == "linea 15");
  CHECK(cola.tomar().empty());
  CHECK(cola.poner("otra"));
  CHECK(cola.tomar() == std::vector<std::string>{"otra"});
}

TEST_CASE("PonerDespiertaAlDirectorio") {
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  red::Despertador despertador;
  REQUIRE(despertador.ok());
  ColaDeConsola cola(despertador, elegir_idioma("en"));
  CHECK(codigo_de(cola.idioma()) == "en");
  CHECK_FALSE(despertado(despertador));
  CHECK(cola.poner("lista"));
  CHECK(despertado(despertador));
  despertador.vaciar();
  CHECK_FALSE(despertado(despertador));
}

TEST_CASE("ColaCerradaNoDespierta") {
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  red::Despertador despertador;
  REQUIRE(despertador.ok());
  ColaDeConsola cola(despertador, elegir_idioma("es"));
  cola.cerrar();
  CHECK_FALSE(cola.poner("lista"));
  CHECK_FALSE(despertado(despertador));
  CHECK(cola.tomar().empty());
  cola.cerrar();
}

TEST_CASE("SinConsolaNoHayHilo") {
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  red::Despertador despertador;
  REQUIRE(despertador.ok());
  EntradaSinConsola entrada;
  REQUIRE(entrada.ok());
  CHECK(empezar_consola(despertador, elegir_idioma("es")).get() == nullptr);
  CHECK_FALSE(despertado(despertador));
}
