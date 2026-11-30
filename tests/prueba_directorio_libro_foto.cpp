#include <winsock2.h>
#include <windows.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "libro_de_prueba.h"
#include "common/protocol/directorio_lista.h"
#include "common/protocol/pedidos.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

const char* kOrigen = "203.0.113.20:40000";

std::string publica_de(int n) { return std::string("203.0.113.20:") + std::to_string(10000 + n); }

void listar(Libro& libro, int n, Instante anotada, Instante comprobada) {
  const std::string publica = publica_de(n);
  REQUIRE(anotado(anotar_directa(libro, n, kOrigen, publica.c_str(), anotada)) != nullptr);
  REQUIRE(libro.comprobada(huella(n), true, comprobada).estado == TrasComprobar::Estado::listada);
}

std::vector<std::vector<std::uint8_t>> esperados(const Libro& libro, const std::vector<int>& numeros,
                                                std::uint64_t version) {
  std::map<Huella, protocolo::FichaPublica> ordenadas;
  for (const int n : numeros) {
    const Anotada* anotada = libro.buscar(huella(n));
    REQUIRE(anotada != nullptr);
    ordenadas[huella(n)] = anotada->publica;
  }
  std::vector<protocolo::FichaPublica> fichas;
  for (const auto& par : ordenadas) {
    fichas.push_back(par.second);
  }
  std::vector<std::vector<std::uint8_t>> marcos;
  for (const auto& parte : protocolo::partir_lista(version, fichas)) {
    std::vector<std::uint8_t> marco;
    REQUIRE(protocolo::armar_mensaje(parte, marco));
    marcos.push_back(marco);
  }
  return marcos;
}

}

TEST_CASE("FotoSoloListadas") {
  Banco banco;
  Libro& libro = banco.libro;
  listar(libro, 1, en(0), en(1));
  listar(libro, 2, en(0), en(1));
  listar(libro, 3, en(0), en(1));
  const std::string pendiente = publica_de(4);
  REQUIRE(anotado(anotar_directa(libro, 4, kOrigen, pendiente.c_str(), en(0))) != nullptr);
  REQUIRE(libro.listadas() == 3);

  const auto foto = libro.foto(en(2), 5000);
  REQUIRE(foto.get() != nullptr);
  CHECK(foto->version == 5000);
  const auto marcos = esperados(libro, {1, 2, 3}, 5000);
  REQUIRE(!marcos.empty());
  CHECK(foto->marcos == marcos);
  std::size_t total = 0;
  for (const auto& marco : marcos) {
    total += marco.size();
  }
  CHECK(foto->bytes == total);
}

TEST_CASE("FotoNoSeRehaceAntesDeSesenta") {
  Banco banco;
  Libro& libro = banco.libro;
  listar(libro, 1, en(0), en(1));
  listar(libro, 2, en(0), en(1));
  const auto primera = libro.foto(en(1), 5000);
  REQUIRE(primera.get() != nullptr);
  CHECK(libro.foto(en(1), 5001).get() == primera.get());

  listar(libro, 3, en(2), en(3));
  CHECK(libro.foto(en(59), 6000).get() == primera.get());
  CHECK(libro.foto(en(60), 6000).get() == primera.get());

  const auto segunda = libro.foto(en(61), 7000);
  REQUIRE(segunda.get() != nullptr);
  CHECK(segunda.get() != primera.get());
  CHECK(segunda->marcos != primera->marcos);
  CHECK(segunda->version == 7000);
  CHECK(primera->version == 5000);

  CHECK(libro.foto(en(200), 9000).get() == segunda.get());
  CHECK(libro.foto(en(100000), 9000).get() == segunda.get());
}

TEST_CASE("VersionSiempreCrece") {
  Banco banco;
  Libro& libro = banco.libro;
  listar(libro, 1, en(0), en(1));
  const auto uno = libro.foto(en(1), 5000);
  REQUIRE(uno.get() != nullptr);
  CHECK(uno->version == 5000);

  listar(libro, 2, en(2), en(3));
  const auto dos = libro.foto(en(61), 4000);
  REQUIRE(dos.get() != nullptr);
  CHECK(dos->version == 5001);

  listar(libro, 3, en(62), en(63));
  const auto tres = libro.foto(en(121), 9000);
  REQUIRE(tres.get() != nullptr);
  CHECK(tres->version == 9000);

  listar(libro, 4, en(122), en(123));
  const auto cuatro = libro.foto(en(181), 9000);
  REQUIRE(cuatro.get() != nullptr);
  CHECK(cuatro->version == 9001);
}

TEST_CASE("FotoCabeEnVeintePartes") {
  Banco banco;
  Libro& libro = banco.libro;
  for (int n = 1; n <= 200; ++n) {
    const std::string publica = publica_de(n);
    auto pedido = pedido_directo("Servidor", caminos_de_prueba::ip(publica.c_str()).puerto);
    pedido.ficha.ficha = directorio_de_prueba::ficha_maxima();
    const Respuesta respuesta = libro.anotar(pedido, huella(n), caminos_de_prueba::ip(kOrigen), 12,
                                             eleccion_directa(publica.c_str()), en(0));
    REQUIRE(anotado(respuesta) != nullptr);
    REQUIRE(libro.comprobada(huella(n), true, en(1)).estado == TrasComprobar::Estado::listada);
  }
  REQUIRE(libro.listadas() == 200);

  const auto foto = libro.foto(en(2), 5000);
  REQUIRE(foto.get() != nullptr);
  CHECK(foto->marcos.size() >= 2);
  CHECK(foto->marcos.size() <= protocolo::kMaximoPartes);
  CHECK(foto->bytes <= protocolo::kMaximoBytesDeLista + foto->marcos.size() * 64);
  std::size_t total = 0;
  for (const auto& marco : foto->marcos) {
    CHECK(!marco.empty());
    total += marco.size();
  }
  CHECK(foto->bytes == total);
}
