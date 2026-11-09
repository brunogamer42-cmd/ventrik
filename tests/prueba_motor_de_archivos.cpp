#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include <windows.h>

#include "client/descargas.h"
#include "client/motor_de_archivos.h"
#include "common/archivos.h"
#include "common/protocol/marcos.h"
#include "common/protocol/transferencias.h"
#include "common/utf.h"
#include "conexion_de_archivos.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik::protocolo;
namespace cliente = ventrik::cliente;

struct Carpeta {
  Carpeta() : ruta(prueba::carpeta_temporal_nueva()) { ventrik::crear_carpetas(ruta); }
  ~Carpeta() {
    WIN32_FIND_DATAW datos{};
    const HANDLE busqueda = FindFirstFileW((ruta + L"\\*").c_str(), &datos);
    if (busqueda != INVALID_HANDLE_VALUE) {
      do {
        if ((datos.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
          DeleteFileW((ruta + L"\\" + datos.cFileName).c_str());
        }
      } while (FindNextFileW(busqueda, &datos) != 0);
      FindClose(busqueda);
    }
    RemoveDirectoryW(ruta.c_str());
  }
  Carpeta(const Carpeta&) = delete;
  Carpeta& operator=(const Carpeta&) = delete;

  std::wstring ruta;
};

cliente::OpcionesMotor opciones(const std::wstring& carpeta) {
  cliente::OpcionesMotor o;
  o.carpeta = carpeta;
  o.tamano_maximo = 2147483647ull;
  o.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 100ull << 30; };
  o.marcar = [](const std::wstring&) { return true; };
  return o;
}

HuellaArchivo huella_de(const std::vector<std::uint8_t>& datos) {
  ventrik::SumaSha256 suma;
  suma.sumar(datos);
  return suma.terminar();
}

Adjunto adjunto_de(const std::vector<std::uint8_t>& datos, std::string nombre) {
  Adjunto a{};
  a.id.fill(7);
  a.nombre = std::move(nombre);
  a.tamano = datos.size();
  a.huella = huella_de(datos);
  a.marca = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  return a;
}

std::vector<std::uint8_t> leer_todo(const std::wstring& ruta) {
  const HANDLE archivo =
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (archivo == INVALID_HANDLE_VALUE) {
    return {};
  }
  LARGE_INTEGER tamano{};
  if (GetFileSizeEx(archivo, &tamano) == 0 || tamano.QuadPart < 0) {
    CloseHandle(archivo);
    return {};
  }
  std::vector<std::uint8_t> datos(static_cast<std::size_t>(tamano.QuadPart));
  std::size_t leido = 0;
  while (leido < datos.size()) {
    DWORD leidos = 0;
    const auto pedir = static_cast<DWORD>(std::min<std::size_t>(datos.size() - leido, 1 << 20));
    if (ReadFile(archivo, datos.data() + leido, pedir, &leidos, nullptr) == 0 || leidos == 0) {
      datos.clear();
      break;
    }
    leido += leidos;
  }
  CloseHandle(archivo);
  return datos;
}

template <typename M>
Marco marco_de(const M& mensaje) {
  std::vector<std::uint8_t> salida;
  REQUIRE(armar_mensaje(mensaje, salida));
  Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos(salida);
  auto marco = ensamblador.siguiente(datos);
  REQUIRE(marco);
  return std::move(*marco);
}

Marco pedazo_crudo(std::uint32_t transferencia, std::uint64_t desde, const std::vector<std::uint8_t>& datos) {
  Escritor escritor;
  escritor.escribir_u32(transferencia);
  escritor.escribir_u64(desde);
  escritor.escribir_u16(static_cast<std::uint16_t>(datos.size()));
  escritor.escribir_bytes(datos);
  return Marco{static_cast<std::uint16_t>(TipoMensaje::pedazo), escritor.datos()};
}

Marco aceptada_cruda(std::uint32_t transferencia, const NumeroDeSubida& numero, std::uint64_t desde) {
  Escritor escritor;
  escritor.escribir_u32(transferencia);
  escritor.escribir_bytes(numero);
  escritor.escribir_u64(desde);
  return Marco{static_cast<std::uint16_t>(TipoMensaje::subida_aceptada), escritor.datos()};
}

std::vector<Marco> marcos_de(const std::vector<std::uint8_t>& salida) {
  std::vector<Marco> marcos;
  Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos(salida);
  while (auto marco = ensamblador.siguiente(datos)) {
    marcos.push_back(std::move(*marco));
  }
  return marcos;
}

template <typename M>
std::optional<M> buscar(const std::vector<Marco>& marcos) {
  for (const Marco& marco : marcos) {
    if (marco.tipo == static_cast<std::uint16_t>(M::kTipo)) {
      return leer_mensaje<M>(marco.cuerpo);
    }
  }
  return std::nullopt;
}

std::vector<std::uint8_t> producir(cliente::MotorDeArchivos& motor) {
  ventrik::velocidad::Cubo bajada;
  ventrik::velocidad::Cubo subida;
  std::vector<std::uint8_t> salida;
  motor.producir(salida, bajada, subida);
  return salida;
}

void mandar_pedazos(cliente::MotorDeArchivos& motor, std::uint32_t pedido, const std::vector<std::uint8_t>& datos,
                    std::uint64_t desde, std::uint64_t hasta) {
  for (std::uint64_t d = desde; d < hasta; d += kBytesPedazo) {
    const std::uint64_t fin = std::min<std::uint64_t>(d + kBytesPedazo, hasta);
    Pedazo p;
    p.transferencia = pedido;
    p.desde = d;
    p.datos.assign(datos.begin() + static_cast<std::ptrdiff_t>(d), datos.begin() + static_cast<std::ptrdiff_t>(fin));
    CHECK(motor.recibir(marco_de(p)));
    producir(motor);
  }
}

void escribir(const std::wstring& ruta, const std::vector<std::uint8_t>& datos) {
  const HANDLE h = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(h != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  const bool bien = WriteFile(h, datos.data(), static_cast<DWORD>(datos.size()), &escritos, nullptr) != 0;
  CloseHandle(h);
  REQUIRE(bien);
  REQUIRE(escritos == datos.size());
}

}

TEST_CASE("Preparar calcula la huella de a un tramo por vuelta, se turna entre las subidas y vuelve a empezar si se corta") {
  Carpeta c;
  cliente::MotorDeArchivos motor(opciones(c.ruta));
  const std::size_t mib = cliente::kBytesDeLectura;
  const auto grande = prueba::contenido_de_prueba(3 * mib + 1000, 21);
  const auto chico = prueba::contenido_de_prueba(5000, 22);
  escribir(c.ruta + L"\\grande.bin", grande);
  escribir(c.ruta + L"\\chico.bin", chico);
  const auto id_grande = motor.subir({c.ruta + L"\\grande.bin", 1, "grande.bin", false, std::nullopt, std::nullopt});
  const auto id_chico = motor.subir({c.ruta + L"\\chico.bin", 1, "chico.bin", false, std::nullopt, std::nullopt});
  REQUIRE(id_grande != 0u);
  REQUIRE(id_chico != 0u);
  const auto vista = [&motor](std::uint32_t id) {
    const auto vistas = motor.vistas();
    const auto encontrada = std::find_if(vistas.begin(), vistas.end(),
                                         [id](const cliente::VistaDeArchivo& v) { return v.id == id; });
    REQUIRE(encontrada != vistas.end());
    return *encontrada;
  };
  REQUIRE(motor.por_preparar() == id_grande);
  motor.preparar(id_grande, [] { return true; });
  CHECK(vista(id_grande).fase == cliente::Fase::preparando);
  CHECK(vista(id_grande).hecho == mib);
  REQUIRE(motor.por_preparar() == id_chico);
  motor.preparar(id_chico, [] { return true; });
  CHECK(vista(id_chico).fase == cliente::Fase::en_cola);
  REQUIRE(motor.por_preparar() == id_grande);
  motor.preparar(id_grande, [] { return false; });
  CHECK(vista(id_grande).hecho == 0u);
  CHECK(vista(id_grande).fase == cliente::Fase::preparando);
  int vueltas = 0;
  while (motor.por_preparar() == id_grande) {
    motor.preparar(id_grande, [] { return true; });
    ++vueltas;
    REQUIRE(vueltas <= 10);
  }
  CHECK(vueltas == 4);
  CHECK_FALSE(motor.por_preparar().has_value());
  CHECK(vista(id_grande).fase == cliente::Fase::en_cola);
  motor.conectada(8);
  const auto pedido = buscar<Subir>(marcos_de(producir(motor)));
  REQUIRE(pedido);
  CHECK(pedido->nombre == "grande.bin");
  CHECK(pedido->tamano == grande.size());
  CHECK(pedido->huella == huella_de(grande));
}

TEST_CASE("Una bajada recibe los pedazos en orden, comprueba la huella y recién ahí toma su nombre") {
  Carpeta c;
  cliente::MotorDeArchivos motor(opciones(c.ruta));
  const auto datos = prueba::contenido_de_prueba(150000, 3);
  const Adjunto adjunto = adjunto_de(datos, "foto.png");
  const auto id = motor.bajar({adjunto, 5, std::wstring()});
  REQUIRE(id != 0u);
  REQUIRE(motor.por_preparar() == id);
  motor.preparar(id, [] { return true; });
  motor.conectada(8);
  const auto pedido = buscar<Bajar>(marcos_de(producir(motor)));
  REQUIRE(pedido);
  CHECK(pedido->archivo == adjunto.id);
  CHECK(pedido->desde == 0u);
  const std::wstring final_ = c.ruta + L"\\foto.png";
  CHECK(GetFileAttributesW((final_ + cliente::kExtensionParte).c_str()) != INVALID_FILE_ATTRIBUTES);
  CHECK(GetFileAttributesW(final_.c_str()) == INVALID_FILE_ATTRIBUTES);
  CHECK(motor.recibir(marco_de(BajadaAceptada{pedido->transferencia, adjunto.tamano, adjunto.huella, 0})));
  mandar_pedazos(motor, pedido->transferencia, datos, 0, 120 * 1024);
  const auto parcial = motor.vistas();
  REQUIRE(parcial.size() == 1u);
  CHECK(parcial[0].fase == cliente::Fase::pasando);
  CHECK(parcial[0].hecho == 120u * 1024);
  mandar_pedazos(motor, pedido->transferencia, datos, 120 * 1024, datos.size());
  const auto completa = motor.vistas();
  REQUIRE(completa.size() == 1u);
  CHECK(completa[0].fase == cliente::Fase::lista);
  CHECK(completa[0].ruta == final_);
  CHECK(completa[0].huella == adjunto.huella);
  CHECK_FALSE(completa[0].sin_huella);
  CHECK(leer_todo(final_) == datos);
  CHECK(GetFileAttributesW((final_ + cliente::kExtensionParte).c_str()) == INVALID_FILE_ATTRIBUTES);
}

TEST_CASE("El programa no le cree al servidor: otro tamaño, pedazos sin pedir, fuera de orden, de más o sin confirmar cortan") {
  struct Caso {
    Carpeta c;
    std::vector<std::uint8_t> datos = prueba::contenido_de_prueba(200000, 9);
    Adjunto adjunto = adjunto_de(datos, "video.mp4");
    cliente::MotorDeArchivos motor{opciones(c.ruta)};
    std::uint32_t pedido = 0;
    explicit Caso(std::uint8_t en_vuelo) {
      const auto id = motor.bajar({adjunto, 1, {}});
      motor.preparar(id, [] { return true; });
      motor.conectada(en_vuelo);
      const auto bajar = buscar<Bajar>(marcos_de(producir(motor)));
      REQUIRE(bajar);
      pedido = bajar->transferencia;
    }
    bool aceptar() { return motor.recibir(marco_de(BajadaAceptada{pedido, adjunto.tamano, adjunto.huella, 0})); }
    Pedazo pedazo(std::uint32_t transferencia, std::size_t desde, std::size_t largo) const {
      Pedazo p;
      p.transferencia = transferencia;
      p.desde = desde;
      p.datos.assign(datos.begin() + static_cast<std::ptrdiff_t>(desde),
                     datos.begin() + static_cast<std::ptrdiff_t>(desde + largo));
      return p;
    }
    bool fallo_por_mentira() const {
      const auto v = motor.vistas();
      return v.size() == 1 && v[0].fase == cliente::Fase::fallo && v[0].falla == cliente::Falla::servidor_miente &&
             GetFileAttributesW((v[0].ruta + cliente::kExtensionParte).c_str()) == INVALID_FILE_ATTRIBUTES;
    }
  };

  SUBCASE("otro tamaño") {
    Caso caso(8);
    CHECK_FALSE(
        caso.motor.recibir(marco_de(BajadaAceptada{caso.pedido, caso.adjunto.tamano + 1, caso.adjunto.huella, 0})));
    CHECK(caso.fallo_por_mentira());
  }
  SUBCASE("otra huella") {
    Caso caso(8);
    auto huella = caso.adjunto.huella;
    huella[0] = static_cast<std::uint8_t>(huella[0] ^ 0xFFu);
    CHECK_FALSE(caso.motor.recibir(marco_de(BajadaAceptada{caso.pedido, caso.adjunto.tamano, huella, 0})));
    CHECK(caso.fallo_por_mentira());
  }
  SUBCASE("un pedazo sin pedir") {
    Caso caso(8);
    CHECK(caso.aceptar());
    CHECK_FALSE(caso.motor.recibir(marco_de(caso.pedazo(caso.pedido + 50, 0, kBytesPedazo))));
    CHECK(caso.fallo_por_mentira());
  }
  SUBCASE("fuera de orden") {
    Caso caso(8);
    CHECK(caso.aceptar());
    CHECK_FALSE(caso.motor.recibir(marco_de(caso.pedazo(caso.pedido, kBytesPedazo, kBytesPedazo))));
    CHECK(caso.fallo_por_mentira());
  }
  SUBCASE("más grande de lo que toca") {
    Caso caso(8);
    CHECK(caso.aceptar());
    const Pedazo grande = caso.pedazo(caso.pedido, 0, kBytesPedazo + 1);
    CHECK_FALSE(caso.motor.recibir(pedazo_crudo(grande.transferencia, grande.desde, grande.datos)));
    CHECK(caso.fallo_por_mentira());
  }
  SUBCASE("más pedazos que los permitidos sin confirmar") {
    Caso caso(2);
    CHECK(caso.aceptar());
    CHECK(caso.motor.recibir(marco_de(caso.pedazo(caso.pedido, 0, kBytesPedazo))));
    CHECK(caso.motor.recibir(marco_de(caso.pedazo(caso.pedido, kBytesPedazo, kBytesPedazo))));
    CHECK_FALSE(caso.motor.recibir(marco_de(caso.pedazo(caso.pedido, 2 * kBytesPedazo, kBytesPedazo))));
    CHECK(caso.fallo_por_mentira());
  }
}

TEST_CASE("Una huella que nunca coincide se reintenta una sola vez desde cero y después falla") {
  Carpeta c;
  cliente::MotorDeArchivos motor(opciones(c.ruta));
  const auto datos = prueba::contenido_de_prueba(100000, 4);
  Adjunto adjunto = adjunto_de(datos, "notas.txt");
  adjunto.huella[0] ^= 0xFF;
  const auto id = motor.bajar({adjunto, 2, {}});
  motor.preparar(id, [] { return true; });
  motor.conectada(8);
  const auto primera = buscar<Bajar>(marcos_de(producir(motor)));
  REQUIRE(primera);
  CHECK(motor.recibir(marco_de(BajadaAceptada{primera->transferencia, adjunto.tamano, adjunto.huella, 0})));
  for (std::size_t desde = 0; desde < datos.size(); desde += kBytesPedazo) {
    const std::size_t hasta = std::min(desde + kBytesPedazo, datos.size());
    Pedazo p;
    p.transferencia = primera->transferencia;
    p.desde = desde;
    p.datos.assign(datos.begin() + static_cast<std::ptrdiff_t>(desde), datos.begin() + static_cast<std::ptrdiff_t>(hasta));
    CHECK(motor.recibir(marco_de(p)));
    if (hasta < datos.size()) {
      producir(motor);
    }
  }
  const auto salida = marcos_de(producir(motor));
  std::optional<RecibidoHasta> confirmacion;
  for (const auto& marco : salida) {
    if (marco.tipo == static_cast<std::uint16_t>(RecibidoHasta::kTipo)) {
      const auto recibido = leer_mensaje<RecibidoHasta>(marco.cuerpo);
      if (recibido && recibido->transferencia == primera->transferencia && recibido->hasta == datos.size()) {
        confirmacion = recibido;
      }
    }
  }
  REQUIRE(confirmacion);
  const auto segunda = buscar<Bajar>(salida);
  REQUIRE(segunda);
  CHECK(segunda->desde == 0u);
  CHECK(segunda->transferencia != primera->transferencia);
  const auto vistas = motor.vistas();
  REQUIRE(vistas.size() == 1u);
  CHECK(vistas[0].fase != cliente::Fase::fallo);
  CHECK(motor.recibir(marco_de(BajadaAceptada{segunda->transferencia, adjunto.tamano, adjunto.huella, 0})));
  mandar_pedazos(motor, segunda->transferencia, datos, 0, datos.size());
  const auto vistas_final = motor.vistas();
  REQUIRE(vistas_final.size() == 1u);
  CHECK(vistas_final[0].fase == cliente::Fase::fallo);
  CHECK(vistas_final[0].falla == cliente::Falla::huella_distinta);
  CHECK(GetFileAttributesW((c.ruta + L"\\notas.txt" + cliente::kExtensionParte).c_str()) == INVALID_FILE_ATTRIBUTES);
  CHECK(GetFileAttributesW((c.ruta + L"\\notas.txt").c_str()) == INVALID_FILE_ATTRIBUTES);
  CHECK_FALSE(buscar<Bajar>(marcos_de(producir(motor))));
}

TEST_CASE("Subir calcula la huella antes, manda de a pedazos sin pasar la ventana y se retoma desde lo que dice el servidor") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(300000, 5);
  const std::wstring ruta = c.ruta + L"\\clip.mp4";
  escribir(ruta, datos);
  cliente::MotorDeArchivos motor(opciones(c.ruta));
  const auto id = motor.subir({ruta, 7, "clip.mp4", false, std::nullopt, std::nullopt});
  REQUIRE(motor.por_preparar() == id);
  motor.preparar(id, [] { return true; });
  motor.conectada(2);
  const auto subir = buscar<Subir>(marcos_de(producir(motor)));
  REQUIRE(subir);
  CHECK(subir->huella == huella_de(datos));
  CHECK(subir->tamano == datos.size());
  CHECK(subir->canal == 7u);
  CHECK_FALSE(subir->retomar);
  NumeroDeSubida numero{};
  numero.fill(3);
  CHECK(motor.recibir(marco_de(SubidaAceptada{subir->transferencia, numero, 0})));
  std::vector<std::uint8_t> recibido;
  bool cortado = false;
  for (int vuelta = 0; vuelta < 100 && !cortado; ++vuelta) {
    std::size_t pedazos = 0;
    for (const auto& m : marcos_de(producir(motor))) {
      if (m.tipo != static_cast<std::uint16_t>(Pedazo::kTipo)) {
        continue;
      }
      ++pedazos;
      const auto p = leer_mensaje<Pedazo>(m.cuerpo);
      REQUIRE(p);
      CHECK(p->desde == recibido.size());
      recibido.insert(recibido.end(), p->datos.begin(), p->datos.end());
      if (recibido.size() >= 2 * kBytesPedazo) {
        motor.desconectada();
        motor.conectada(2);
        cortado = true;
        break;
      }
      CHECK(motor.recibir(marco_de(RecibidoHasta{subir->transferencia, recibido.size()})));
    }
    CHECK(pedazos <= 2u);
  }
  const auto otra = buscar<Subir>(marcos_de(producir(motor)));
  REQUIRE(otra);
  REQUIRE(otra->retomar);
  CHECK(*otra->retomar == numero);
  CHECK(motor.recibir(marco_de(SubidaAceptada{otra->transferencia, numero, kBytesPedazo})));
  recibido.resize(kBytesPedazo);
  bool primer_nuevo = true;
  for (int vuelta = 0; vuelta < 100 && recibido.size() < datos.size(); ++vuelta) {
    bool hubo_nuevo = false;
    for (const auto& m : marcos_de(producir(motor))) {
      if (m.tipo != static_cast<std::uint16_t>(Pedazo::kTipo)) {
        continue;
      }
      hubo_nuevo = true;
      const auto p = leer_mensaje<Pedazo>(m.cuerpo);
      REQUIRE(p);
      if (primer_nuevo) {
        CHECK(p->desde == kBytesPedazo);
        primer_nuevo = false;
      }
      recibido.insert(recibido.end(), p->datos.begin(), p->datos.end());
    }
    if (hubo_nuevo) {
      CHECK(motor.recibir(marco_de(RecibidoHasta{otra->transferencia, recibido.size()})));
    }
  }
  CHECK(recibido == datos);
  const auto vistas = motor.vistas();
  REQUIRE(vistas.size() == 1u);
  CHECK(vistas[0].hecho == datos.size());
  IdArchivo archivo{};
  archivo.fill(9);
  CHECK(motor.recibir(marco_de(Terminada{otra->transferencia, archivo})));
  const auto vistas_tras = motor.vistas();
  REQUIRE(vistas_tras.size() == 1u);
  CHECK(vistas_tras[0].fase == cliente::Fase::analizando);
  REQUIRE(vistas_tras[0].archivo);
  CHECK(*vistas_tras[0].archivo == archivo);
  motor.estado_del_servidor({archivo, 7, static_cast<std::uint8_t>(EstadoArchivo::analizado)});
  CHECK(motor.vistas()[0].fase == cliente::Fase::lista);
}

TEST_CASE("Un \"seguí desde\" fuera del archivo, no alineado o sin haberlo pedido es mentira") {
  Carpeta c;
  const std::wstring ruta = c.ruta + L"\\datos.bin";
  escribir(ruta, prueba::contenido_de_prueba(200000, 6));
  const auto preparado = [&ruta](cliente::MotorDeArchivos& motor) -> std::uint32_t {
    const auto id = motor.subir({ruta, 3, "datos.bin", false, std::nullopt, std::nullopt});
    motor.preparar(id, [] { return true; });
    motor.conectada(8);
    const auto pedido = buscar<Subir>(marcos_de(producir(motor)));
    REQUIRE(pedido);
    return pedido->transferencia;
  };
  NumeroDeSubida numero{};
  numero.fill(1);
  for (const std::uint64_t desde : {std::uint64_t{kBytesPedazo + 1}, std::uint64_t{4 * kBytesPedazo},
                                    std::uint64_t{kBytesPedazo}}) {
    CAPTURE(desde);
    cliente::MotorDeArchivos motor(opciones(c.ruta));
    const auto pedido = preparado(motor);
    CHECK_FALSE(motor.recibir(aceptada_cruda(pedido, numero, desde)));
    const auto vistas = motor.vistas();
    REQUIRE(vistas.size() == 1u);
    CHECK(vistas[0].fase == cliente::Fase::fallo);
    CHECK(vistas[0].falla == cliente::Falla::servidor_miente);
  }
  cliente::MotorDeArchivos motor(opciones(c.ruta));
  const auto pedido = preparado(motor);
  CHECK(motor.recibir(marco_de(SubidaAceptada{pedido, numero, 0})));
}

TEST_CASE("Lo que quedó a medias se guarda y se retoma desde el último pedazo entero del .parte") {
  Carpeta c;
  std::wstring ruta;
  const auto datos = prueba::contenido_de_prueba(200000, 8);
  const Adjunto adjunto = adjunto_de(datos, "musica.mp3");
  const ventrik::red::Direccion servidor{0x7F000001, 7700};
  {
    cliente::MotorDeArchivos motor(opciones(c.ruta));
    const auto id = motor.bajar({adjunto, 1, std::wstring()});
    motor.preparar(id, [] { return true; });
    motor.conectada(8);
    const auto pedido = buscar<Bajar>(marcos_de(producir(motor)));
    REQUIRE(pedido);
    CHECK(motor.recibir(marco_de(BajadaAceptada{pedido->transferencia, adjunto.tamano, adjunto.huella, 0})));
    mandar_pedazos(motor, pedido->transferencia, datos, 0, 2 * kBytesPedazo);
    const auto guardadas = motor.a_medias(servidor);
    REQUIRE(guardadas.size() == 1u);
    CHECK_FALSE(guardadas[0].subida);
    CHECK(guardadas[0].archivo == adjunto.id);
    CHECK(guardadas[0].tamano == datos.size());
    ruta = ventrik::a_utf16(guardadas[0].ruta);
  }
  CHECK(ruta == c.ruta + L"\\musica.mp3");
  const HANDLE parte = CreateFileW((ruta + cliente::kExtensionParte).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(parte != INVALID_HANDLE_VALUE);
  CHECK(SetFilePointer(parte, 0, nullptr, FILE_END) != INVALID_SET_FILE_POINTER);
  const std::vector<std::uint8_t> basura(1000, 0xEE);
  DWORD escritos = 0;
  CHECK(WriteFile(parte, basura.data(), static_cast<DWORD>(basura.size()), &escritos, nullptr) != FALSE);
  CloseHandle(parte);
  cliente::MotorDeArchivos motor2(opciones(c.ruta));
  const auto id2 = motor2.bajar({adjunto, 1, ruta});
  motor2.preparar(id2, [] { return true; });
  motor2.conectada(8);
  const auto pedido2 = buscar<Bajar>(marcos_de(producir(motor2)));
  REQUIRE(pedido2);
  CHECK(pedido2->desde == 2 * kBytesPedazo);
  CHECK(motor2.recibir(
      marco_de(BajadaAceptada{pedido2->transferencia, adjunto.tamano, adjunto.huella, 2 * kBytesPedazo})));
  mandar_pedazos(motor2, pedido2->transferencia, datos, 2 * kBytesPedazo, datos.size());
  const auto vistas = motor2.vistas();
  REQUIRE(vistas.size() == 1u);
  CHECK(vistas[0].fase == cliente::Fase::lista);
  CHECK(leer_todo(c.ruta + L"\\musica.mp3") == datos);
}

TEST_CASE("El tope de velocidad de bajada demora las confirmaciones hasta que el cubo se recarga") {
  Carpeta c;
  cliente::MotorDeArchivos motor(opciones(c.ruta));
  const auto datos = prueba::contenido_de_prueba(5 * kBytesPedazo, 2);
  const Adjunto adjunto = adjunto_de(datos, "audio.ogg");
  ventrik::velocidad::Cubo bajada;
  bajada.por_segundo = kBytesPedazo;
  bajada.rafaga = 2 * kBytesPedazo;
  bajada.disponibles = static_cast<double>(kBytesPedazo);
  ventrik::velocidad::Cubo subida;
  const auto id = motor.bajar({adjunto, 1, std::wstring()});
  motor.preparar(id, [] { return true; });
  motor.conectada(8);
  std::vector<std::uint8_t> salida;
  motor.producir(salida, bajada, subida);
  const auto pedido = buscar<Bajar>(marcos_de(salida));
  REQUIRE(pedido);
  CHECK(motor.recibir(marco_de(BajadaAceptada{pedido->transferencia, adjunto.tamano, adjunto.huella, 0})));
  for (std::size_t i = 0; i < 3; ++i) {
    Pedazo p;
    p.transferencia = pedido->transferencia;
    p.desde = i * kBytesPedazo;
    p.datos.assign(datos.begin() + static_cast<std::ptrdiff_t>(i * kBytesPedazo),
                   datos.begin() + static_cast<std::ptrdiff_t>((i + 1) * kBytesPedazo));
    CHECK(motor.recibir(marco_de(p)));
  }
  const auto mayor_confirmado = [](const std::vector<Marco>& marcos) {
    std::uint64_t mayor = 0;
    for (const Marco& marco : marcos) {
      if (marco.tipo != static_cast<std::uint16_t>(RecibidoHasta::kTipo)) {
        continue;
      }
      const auto recibido = leer_mensaje<RecibidoHasta>(marco.cuerpo);
      if (recibido && recibido->hasta > mayor) {
        mayor = recibido->hasta;
      }
    }
    return mayor;
  };
  salida.clear();
  motor.producir(salida, bajada, subida);
  CHECK(mayor_confirmado(marcos_de(salida)) == kBytesPedazo);
  CHECK(motor.espera(bajada, subida) > 0);
  bajada.ultimo = 1000000;
  ventrik::velocidad::recargar(bajada, 2000000);
  salida.clear();
  motor.producir(salida, bajada, subida);
  CHECK(mayor_confirmado(marcos_de(salida)) == 2 * kBytesPedazo);
  ventrik::velocidad::Cubo sin_tope;
  salida.clear();
  motor.producir(salida, sin_tope, subida);
  CHECK(mayor_confirmado(marcos_de(salida)) == 3 * kBytesPedazo);
}

TEST_CASE("Una subida que espera a 7-Zip no se prepara hasta decidirse, y la marca de internet va al .parte antes de renombrar") {
  {
    Carpeta c;
    cliente::MotorDeArchivos motor(opciones(c.ruta));
    const std::wstring ruta = c.ruta + L"\\x.7z";
    escribir(ruta, prueba::contenido_de_prueba(200, 7));
    const auto vista_de = [&motor](std::uint32_t id) {
      const auto vistas = motor.vistas();
      const auto encontrada = std::find_if(vistas.begin(), vistas.end(),
                                           [id](const cliente::VistaDeArchivo& v) { return v.id == id; });
      REQUIRE(encontrada != vistas.end());
      return *encontrada;
    };
    const std::uint32_t espera = motor.subir({ruta, 5, "x.7z", false, std::nullopt, std::nullopt, true});
    REQUIRE(espera != 0u);
    CHECK_FALSE(motor.por_preparar());
    CHECK(motor.hay_trabajo());
    CHECK(vista_de(espera).fase == cliente::Fase::preparando);
    motor.decidir_contrasena(espera, true);
    CHECK(vista_de(espera).fase == cliente::Fase::contrasena);
    CHECK_FALSE(motor.por_preparar());
    const std::uint32_t otra = motor.subir({ruta, 5, "x.7z", false, std::nullopt, std::nullopt, true});
    REQUIRE(otra != 0u);
    motor.decidir_contrasena(otra, false);
    CHECK(motor.por_preparar() == otra);
  }
  const auto bajar_todo = [](cliente::MotorDeArchivos& motor) {
    const auto datos = prueba::contenido_de_prueba(150000, 3);
    const Adjunto adjunto = adjunto_de(datos, "foto.png");
    const std::uint32_t id = motor.bajar({adjunto, 5, std::wstring()});
    REQUIRE(id != 0u);
    REQUIRE(motor.por_preparar() == id);
    motor.preparar(id, [] { return true; });
    motor.conectada(8);
    const auto pedido = buscar<Bajar>(marcos_de(producir(motor)));
    REQUIRE(pedido);
    CHECK(motor.recibir(marco_de(BajadaAceptada{pedido->transferencia, adjunto.tamano, adjunto.huella, 0})));
    mandar_pedazos(motor, pedido->transferencia, datos, 0, datos.size());
    const auto vistas = motor.vistas();
    REQUIRE(vistas.size() == 1u);
    return vistas[0];
  };
  {
    Carpeta c;
    const std::wstring destino = c.ruta + L"\\foto.png";
    std::vector<std::wstring> marcadas;
    bool existia_final = false;
    auto con_marca = opciones(c.ruta);
    con_marca.marcar = [&marcadas, &existia_final, destino](const std::wstring& ruta) {
      marcadas.push_back(ruta);
      existia_final = GetFileAttributesW(destino.c_str()) != INVALID_FILE_ATTRIBUTES;
      return false;
    };
    cliente::MotorDeArchivos motor(con_marca);
    const auto vista = bajar_todo(motor);
    CHECK(vista.fase == cliente::Fase::lista);
    CHECK(vista.sin_marca);
    REQUIRE(marcadas.size() == 1u);
    CHECK(marcadas[0] == destino + cliente::kExtensionParte);
    CHECK_FALSE(existia_final);
    CHECK(GetFileAttributesW(destino.c_str()) != INVALID_FILE_ATTRIBUTES);
  }
  {
    Carpeta c;
    auto se_lo_lleva = opciones(c.ruta);
    se_lo_lleva.marcar = [](const std::wstring& ruta) {
      DeleteFileW(ruta.c_str());
      return false;
    };
    cliente::MotorDeArchivos motor(se_lo_lleva);
    const auto vista = bajar_todo(motor);
    CHECK(vista.fase == cliente::Fase::fallo);
    CHECK(vista.falla == cliente::Falla::windows_lo_bloqueo);
    CHECK(GetFileAttributesW((c.ruta + L"\\foto.png" + cliente::kExtensionParte).c_str()) == INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW((c.ruta + L"\\foto.png").c_str()) == INVALID_FILE_ATTRIBUTES);
  }
}
