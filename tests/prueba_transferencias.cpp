#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include "common/protocol/transferencias.h"

#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using Bytes = std::vector<std::uint8_t>;

namespace {
template <typename Mensaje>
Bytes en_bytes(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

template <typename Mensaje>
bool se_escribe(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  return escritor.ok();
}

template <typename Mensaje>
void ida_y_vuelta(const Mensaje& mensaje) {
  const Bytes bytes = en_bytes(mensaje);
  const auto leido = leer_mensaje<Mensaje>(bytes);
  REQUIRE(leido);
  CHECK(en_bytes(*leido) == bytes);
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    CHECK_FALSE(leer_mensaje<Mensaje>(gsl::span<const std::uint8_t>(bytes).first(largo)));
  }
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leer_mensaje<Mensaje>(de_mas));
}
}

TEST_CASE("Los mensajes de la conexión de archivos van y vuelven iguales") {
  AbrirConPase abrir;
  abrir.pase.fill(6);
  ida_y_vuelta(abrir);
  Subir subir;
  subir.nombre = "foto de \xC3\x91" "and\xC3\xBA.jpg";
  subir.tamano = 5000000;
  subir.huella.fill(2);
  ida_y_vuelta(subir);
  subir.retomar.emplace();
  subir.retomar->fill(1);
  ida_y_vuelta(subir);
  ida_y_vuelta(Pedazo{1, 3 * kBytesPedazo, Bytes(1, 0)});
  ida_y_vuelta(Pedazo{1, 3 * kBytesPedazo, Bytes(kBytesPedazo, 7)});
  BajadaAceptada bajada{2, 100, {}, 0};
  bajada.huella.fill(5);
  ida_y_vuelta(bajada);
  bajada.tamano = kBytesPedazo;
  bajada.desde = kBytesPedazo;
  ida_y_vuelta(bajada);
  ida_y_vuelta(Rechazada{3, MotivoNegado::demasiado_grande});
  for (const BaseDeVirus cual : {BaseDeVirus::principal, BaseDeVirus::diaria, BaseDeVirus::bytecode}) {
    ida_y_vuelta(PedirBaseDeVirus{4, cual, 27000});
  }
  ida_y_vuelta(ConexionDeArchivos{1});
  ida_y_vuelta(ConexionDeArchivos{8});
  SubidaAceptada aceptada{5, {}, 2 * kBytesPedazo};
  aceptada.numero.fill(3);
  ida_y_vuelta(aceptada);
  Bajar bajar{6, {}, 0};
  bajar.archivo.fill(4);
  ida_y_vuelta(bajar);
  ida_y_vuelta(RecibidoHasta{7, 123456});
  ida_y_vuelta(Cancelar{9});
  Terminada terminada{8, {}};
  terminada.archivo.fill(9);
  ida_y_vuelta(terminada);
}

TEST_CASE("Subir se escribe en el orden acordado") {
  Subir subir{1, 2, "a", 3, {}, false, std::nullopt};
  subir.huella.fill(7);
  Bytes esperado{1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 'a', 3, 0, 0, 0, 0, 0, 0, 0};
  esperado.insert(esperado.end(), 32, 7);
  esperado.push_back(0);
  esperado.push_back(0);
  CHECK(en_bytes(subir) == esperado);
  subir.retomar.emplace();
  subir.retomar->fill(9);
  esperado.back() = 1;
  esperado.insert(esperado.end(), 16, 9);
  CHECK(en_bytes(subir) == esperado);
}

TEST_CASE("Los mensajes de archivos con valores fuera de rango no se escriben ni se leen") {
  CHECK_FALSE(se_escribe(Subir{0, 0, "", 1, {}, false, std::nullopt}));
  CHECK_FALSE(se_escribe(Subir{0, 0, "a\tb", 1, {}, false, std::nullopt}));
  CHECK_FALSE(se_escribe(Subir{0, 0, std::string(kMaximoBytesNombreArchivo + 1, 'a'), 1, {}, false, std::nullopt}));
  CHECK_FALSE(se_escribe(Subir{0, 0, "a", 0, {}, false, std::nullopt}));
  CHECK_FALSE(se_escribe(Subir{0, 0, "a", kMaximoTamanoArchivo + 1, {}, false, std::nullopt}));
  CHECK_FALSE(se_escribe(Pedazo{0, 0, {}}));
  CHECK_FALSE(se_escribe(Pedazo{0, 0, Bytes(kBytesPedazo + 1, 0)}));
  CHECK_FALSE(se_escribe(Pedazo{0, 1, Bytes(10, 0)}));
  CHECK_FALSE(se_escribe(Pedazo{0, (kMaximoTamanoArchivo / kBytesPedazo) * kBytesPedazo, Bytes(kBytesPedazo, 0)}));
  CHECK_FALSE(se_escribe(ConexionDeArchivos{0}));
  CHECK_FALSE(se_escribe(ConexionDeArchivos{9}));
  CHECK_FALSE(se_escribe(Rechazada{0, static_cast<MotivoNegado>(0)}));
  CHECK_FALSE(se_escribe(Rechazada{0, static_cast<MotivoNegado>(22)}));
  CHECK_FALSE(se_escribe(PedirBaseDeVirus{0, static_cast<BaseDeVirus>(3), 0}));
  CHECK_FALSE(se_escribe(BajadaAceptada{0, 10, {}, kBytesPedazo}));
  CHECK_FALSE(se_escribe(BajadaAceptada{0, 0, {}, 0}));
  CHECK_FALSE(se_escribe(SubidaAceptada{0, {}, 5}));
  CHECK_FALSE(se_escribe(Bajar{0, {}, 5}));

  auto pedazo = en_bytes(Pedazo{0, 0, {1, 2, 3}});
  CHECK(leer_mensaje<Pedazo>(pedazo));
  pedazo[12] = 0;
  pedazo[13] = 0;
  CHECK_FALSE(leer_mensaje<Pedazo>(pedazo));
  auto rechazada = en_bytes(Rechazada{0, MotivoNegado::sin_permiso});
  rechazada.back() = 22;
  CHECK_FALSE(leer_mensaje<Rechazada>(rechazada));
  auto base = en_bytes(PedirBaseDeVirus{0, BaseDeVirus::principal, 0});
  base[4] = 3;
  CHECK_FALSE(leer_mensaje<PedirBaseDeVirus>(base));
  CHECK_FALSE(leer_mensaje<ConexionDeArchivos>(Bytes{9}));
  CHECK_FALSE(leer_mensaje<ConexionDeArchivos>(Bytes{0}));
}

TEST_CASE("Cada lado de la conexión de archivos acepta solo sus mensajes") {
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{82, 84, 85, 86, 88, 91}) {
    CHECK(es_de_archivos_del_programa(tipo));
  }
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{80, 81, 83, 87, 89, 90, 12, 62}) {
    CHECK_FALSE(es_de_archivos_del_programa(tipo));
  }
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{81, 83, 84, 85, 87, 89, 90}) {
    CHECK(es_de_archivos_del_servidor(tipo));
  }
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{80, 82, 86, 88, 91, 38, 70}) {
    CHECK_FALSE(es_de_archivos_del_servidor(tipo));
  }
}

TEST_CASE("El chat lleva un adjunto opcional y el texto puede faltar solo si hay adjunto") {
  Adjunto adjunto;
  adjunto.id.fill(1);
  adjunto.nombre = "informe.pdf";
  adjunto.tamano = 4096;
  adjunto.huella.fill(2);
  adjunto.tipo = TipoArchivo::documento;
  adjunto.marca = 3;
  CHECK(bytes_de(adjunto) == 60 + 11);
  ida_y_vuelta(MensajeChat{1, 2, 3, 4, "Ana", 5, "", adjunto});
  ida_y_vuelta(MensajeChat{1, 2, 3, 4, "Ana", 5, "mirá esto", adjunto});
  ida_y_vuelta(MensajeChat{1, 2, 3, 4, "Ana", 5, "hola", std::nullopt});
  CHECK_FALSE(se_escribe(MensajeChat{1, 2, 3, 4, "Ana", 5, "", std::nullopt}));
  Adjunto desconocida = adjunto;
  desconocida.marca = 200;
  ida_y_vuelta(MensajeChat{1, 2, 3, 4, "Ana", 5, "", desconocida});
  for (const std::string& nombre : {std::string(), std::string("a\nb"), std::string(1, '\x1F'), std::string(513, 'a')}) {
    Adjunto malo = adjunto;
    malo.nombre = nombre;
    CHECK_FALSE(se_escribe(MensajeChat{1, 2, 3, 4, "Ana", 5, "", malo}));
  }
  for (const std::uint64_t tamano : {std::uint64_t{0}, kMaximoTamanoArchivo + 1}) {
    Adjunto malo = adjunto;
    malo.tamano = tamano;
    CHECK_FALSE(se_escribe(MensajeChat{1, 2, 3, 4, "Ana", 5, "", malo}));
  }
  Adjunto tipo_malo = adjunto;
  tipo_malo.tipo = static_cast<TipoArchivo>(8);
  CHECK_FALSE(se_escribe(MensajeChat{1, 2, 3, 4, "Ana", 5, "", tipo_malo}));
  Bytes bytes = en_bytes(MensajeChat{1, 2, 3, 4, "Ana", 5, "", adjunto});
  bytes.back() = 200;
  CHECK(leer_mensaje<MensajeChat>(bytes));
  bytes[bytes.size() - 2] = 8;
  CHECK_FALSE(leer_mensaje<MensajeChat>(bytes));
  ida_y_vuelta(Historial{2, 0, Sentido::viejos, false,
                         {MensajeGuardado{9, 2, "Ana", 1, "", adjunto}, MensajeGuardado{8, 1, "Ana", 1, "hola", std::nullopt}}});
}

TEST_CASE("Los mensajes de control de archivos van y vuelven y rechazan lo fuera de rango") {
  ida_y_vuelta(PedirPase{});
  Pase pase;
  pase.pase.fill(3);
  ida_y_vuelta(pase);
  ida_y_vuelta(PedirConfigDeArchivos{});
  const PoliticaDeArchivos politica{500 * kMiB, true, SiNoSePuedeAnalizar::publicar_sin_analizar, true, true, 3};
  ida_y_vuelta(politica);
  ida_y_vuelta(CambiarConfigDeArchivos{ConfigDeArchivos{4, 2, SiNoSePuedeAnalizar::publicar_sin_analizar, 5}});
  ida_y_vuelta(
      ConfigDeArchivosDelServidor{ConfigDeArchivos{}, "D:\\Ventrik", EstadoAntivirus::listo, "1.4.6", 1761868800000ull, true});
  EstadoDeArchivo estado;
  estado.archivo.fill(4);
  estado.canal = 7;
  estado.estado = 250;
  ida_y_vuelta(estado);

  CHECK_FALSE(se_escribe(PoliticaDeArchivos{kMaximoTamanoArchivo + 1, false, SiNoSePuedeAnalizar::no_publicar, false, false, 0}));
  CHECK_FALSE(se_escribe(PoliticaDeArchivos{0, false, static_cast<SiNoSePuedeAnalizar>(2), false, false, 0}));
  CHECK_FALSE(se_escribe(PoliticaDeArchivos{0, false, SiNoSePuedeAnalizar::no_publicar, false, false, 4}));
  CHECK_FALSE(se_escribe(CambiarConfigDeArchivos{ConfigDeArchivos{5, 0, SiNoSePuedeAnalizar::no_publicar, 0}}));
  CHECK_FALSE(se_escribe(CambiarConfigDeArchivos{ConfigDeArchivos{0, 3, SiNoSePuedeAnalizar::no_publicar, 0}}));
  CHECK_FALSE(se_escribe(CambiarConfigDeArchivos{ConfigDeArchivos{0, 0, static_cast<SiNoSePuedeAnalizar>(2), 0}}));
  CHECK_FALSE(se_escribe(CambiarConfigDeArchivos{ConfigDeArchivos{0, 0, SiNoSePuedeAnalizar::no_publicar, 6}}));
  CHECK_FALSE(se_escribe(ConfigDeArchivosDelServidor{ConfigDeArchivos{}, "", EstadoAntivirus::apagado, "1.4 beta", 0, false}));
  CHECK_FALSE(
      se_escribe(ConfigDeArchivosDelServidor{ConfigDeArchivos{}, "", EstadoAntivirus::apagado, std::string(33, '1'), 0, false}));
  CHECK_FALSE(se_escribe(ConfigDeArchivosDelServidor{ConfigDeArchivos{}, "", static_cast<EstadoAntivirus>(10), "", 0, false}));

  auto si_no_se_puede = en_bytes(politica);
  si_no_se_puede[9] = 2;
  CHECK_FALSE(leer_mensaje<PoliticaDeArchivos>(si_no_se_puede));
  auto retencion = en_bytes(politica);
  retencion.back() = 4;
  CHECK_FALSE(leer_mensaje<PoliticaDeArchivos>(retencion));
  CHECK_FALSE(leer_mensaje<CambiarConfigDeArchivos>(Bytes{5, 0, 0, 0}));

  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{62, 63, 64}) {
    CHECK(es_pedido(tipo));
  }
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{65, 69, 70, 73, 80, 91}) {
    CHECK_FALSE(es_pedido(tipo));
  }
  CHECK(leer_mensaje<Negado>(Bytes{14, 0, 21}));
  CHECK_FALSE(leer_mensaje<Negado>(Bytes{14, 0, 22}));
  CHECK(leer_mensaje<Negado>(Bytes{62, 0, 4}));
  CHECK_FALSE(leer_mensaje<Negado>(Bytes{70, 0, 1}));
}
