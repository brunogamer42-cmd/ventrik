#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include "caminos_de_prueba.h"
#include "cliente_manual.h"
#include "lista_de_nodo_de_prueba.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/intercambio_nodo.h"
#include "common/protocol/pedidos.h"
#include "server/base.h"
#include "server/nodo_del_servidor.h"
#include "servidor_de_prueba.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik;
using namespace ventrik::protocolo;
using ventrik::servidor::Evento;
using ventrik::servidor::fecha_de_nodo;

namespace {

class NodoManual {
 public:
  NodoManual(const red::Direccion& destino, const cifrado::Huella& huella)
      : config_(cifrado::ConfigTls::para_programa()), canal_(red::conectar(destino, 2s)), destino_(destino) {
    REQUIRE(config_);
    REQUIRE(canal_.valido());
    tls_ = std::make_unique<cifrado::SesionTls>(*config_, canal_.get());
    tls_->exigir_huella(huella);
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    for (auto paso = tls_->apreton(); paso != cifrado::Paso::listo; paso = tls_->apreton()) {
      REQUIRE((paso == cifrado::Paso::esperar_lectura || paso == cifrado::Paso::esperar_escritura));
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      red::esperar(canal_, paso == cifrado::Paso::esperar_lectura, paso == cifrado::Paso::esperar_escritura, 100ms);
    }
  }

  const red::Direccion& destino() const { return destino_; }

  void mandar(TipoMensaje tipo, gsl::span<const std::uint8_t> cuerpo) {
    std::vector<std::uint8_t> marco;
    REQUIRE(armar_marco(static_cast<std::uint16_t>(tipo), cuerpo, marco));
    gsl::span<const std::uint8_t> datos(marco);
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    while (!datos.empty() && !cortada_) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      if (paso == cifrado::Paso::cerrado || paso == cifrado::Paso::error) {
        cortada_ = true;
        return;
      }
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        red::esperar(canal_, paso == cifrado::Paso::esperar_lectura, paso != cifrado::Paso::esperar_lectura, 100ms);
      }
    }
  }

  void mandar(const std::vector<MarcoDeNodo>& marcos) {
    for (const auto& marco : marcos) {
      mandar(marco.tipo, marco.cuerpo);
    }
  }

  std::optional<Marco> leer(std::chrono::milliseconds limite) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (!cortada_) {
      gsl::span<const std::uint8_t> pendientes(guardado_);
      if (auto marco = ensamblador_.siguiente(pendientes)) {
        guardado_.erase(guardado_.begin(), guardado_.end() - static_cast<std::ptrdiff_t>(pendientes.size()));
        return marco;
      }
      guardado_.clear();
      std::array<std::uint8_t, 4096> buffer{};
      std::size_t leidos = 0;
      const auto paso = tls_->leer(buffer, leidos);
      if (paso == cifrado::Paso::listo) {
        guardado_.insert(guardado_.end(), buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(leidos));
        continue;
      }
      if (paso == cifrado::Paso::cerrado || paso == cifrado::Paso::error) {
        cortada_ = true;
        break;
      }
      if (std::chrono::steady_clock::now() >= hasta) {
        break;
      }
      red::esperar(canal_, true, paso == cifrado::Paso::esperar_escritura, 50ms);
    }
    return std::nullopt;
  }

  bool cortada(std::chrono::milliseconds limite) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (!cortada_ && std::chrono::steady_clock::now() < hasta) {
      leer(std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now()));
    }
    return cortada_;
  }

 private:
  std::unique_ptr<cifrado::ConfigTls> config_;
  red::Socket canal_;
  red::Direccion destino_;
  std::unique_ptr<cifrado::SesionTls> tls_;
  Ensamblador ensamblador_{kMaximoCuerpoNodo};
  std::vector<std::uint8_t> guardado_;
  bool cortada_ = false;
};

struct Vuelta {
  bool negado = false;
  bool terminado = false;
  bool cortado = false;
  std::optional<std::uint64_t> mascara;
  std::size_t marcos = 0;
};

Vuelta intercambiar(NodoManual& nodo, ListaDeNodo& lista, std::chrono::milliseconds limite = 10s) {
  Vuelta vuelta;
  IntercambioDeNodo yo(lista, nodo.destino(), TopesDeIntercambio{});
  nodo.mandar(yo.empezar_llamando(fecha_de_nodo(), std::chrono::steady_clock::now()));
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (!yo.terminado() && !yo.cortado() && std::chrono::steady_clock::now() < hasta) {
    const auto marco = nodo.leer(200ms);
    if (!marco) {
      if (nodo.cortada(0ms)) {
        break;
      }
      continue;
    }
    ++vuelta.marcos;
    if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::directorio_negado)) {
      vuelta.negado = true;
      break;
    }
    if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::nodo_cajones) && !vuelta.mascara) {
      const auto cajones = leer_mensaje<NodoCajones>(marco->cuerpo);
      REQUIRE(cajones);
      vuelta.mascara = cajones->mascara;
    }
    nodo.mandar(yo.recibir(static_cast<TipoMensaje>(marco->tipo), marco->cuerpo, fecha_de_nodo(),
                           std::chrono::steady_clock::now()));
  }
  vuelta.terminado = yo.terminado();
  vuelta.cortado = yo.cortado();
  return vuelta;
}

ListaDeNodo lista_abierta() {
  ListaDeNodo lista;
  lista.topes.por_ip = 1000;
  lista.topes.por_red = 1000;
  lista.topes.pendientes_por_red = 1000;
  lista.topes.comprobaciones_por_red = 1000;
  lista.topes.comprobaciones_por_minuto = 1000;
  return lista;
}

ListaDeNodo lista_con(std::size_t desde, std::size_t hasta, const char* red = "203.0.113.", bool misma_ip = false) {
  auto lista = lista_abierta();
  for (std::size_t i = desde; i < hasta; ++i) {
    const std::string donde = misma_ip ? std::string(red) + "50:" + std::to_string(7700 + i)
                                       : lista_de_nodo_de_prueba::en(red, 10 + static_cast<int>(i));
    const auto ficha = lista_de_nodo_de_prueba::directa(i, donde, fecha_de_nodo());
    REQUIRE(admitir_ficha(lista, ficha, directorio_de_prueba::ip("198.51.100.7:7700"), fecha_de_nodo(),
                          std::chrono::steady_clock::now()) == Admision::nueva);
  }
  comprobar_fichas(lista, [](const FichaFirmada&) { return true; }, std::chrono::steady_clock::now());
  return lista;
}

ventrik::servidor::Opciones opciones_de_nodo() {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = cifrado::CodigoDueno::generar();
  opciones.nombre_de_fabrica = "Casa de Ana";
  opciones.nodo.comprobador = [](const FichaFirmada&) { return true; };
  return opciones;
}

servidor::Opciones abiertas(ventrik::servidor::Opciones opciones) {
  opciones.nodo.a_la_vez_por_ip = 4;
  opciones.nodo.intercambios_por_ip = 1000;
  opciones.nodo.intercambios_por_minuto = 1000;
  return opciones;
}

ConfigDeLista que_aparezca() {
  ConfigDeLista lista;
  lista.aparecer = true;
  lista.oficial = false;
  lista.descripcion = "Sala de prueba";
  return lista;
}

ConfigDeRed red_con_relay() {
  ConfigDeRed red;
  red.usar_relay = true;
  RelayConocido relay = caminos_de_prueba::relay_de_prueba();
  relay.camino = caminos_de_prueba::camino_ip("203.0.113.9:7703");
  red.relays = {relay};
  return red;
}

class Base {
 public:
  Base(const wchar_t* nombre, const ConfigDeRed& red, const ConfigDeLista& lista = que_aparezca()) {
    std::array<wchar_t, MAX_PATH> carpeta{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
    archivo = std::wstring(carpeta.data()) + L"ventrik_servidor_nodo_" + nombre + L"_" +
              std::to_wstring(GetCurrentProcessId()) + L".db";
    borrar();
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(red));
    REQUIRE(base->guardar_config_de_lista(lista));
  }
  ~Base() { borrar(); }
  Base(const Base&) = delete;
  Base& operator=(const Base&) = delete;
  ventrik::servidor::Opciones en(ventrik::servidor::Opciones opciones) const {
    opciones.archivo_base = archivo;
    return opciones;
  }
  std::wstring archivo;

 private:
  void borrar() const {
    for (const auto* final : {L"", L"-wal", L"-shm"}) {
      DeleteFileW((archivo + final).c_str());
    }
  }
};

bool niega(const ServidorDePrueba& servidor) {
  NodoManual nodo(servidor.direccion(), servidor.huella());
  auto lista = lista_abierta();
  return intercambiar(nodo, lista).negado;
}

RelayConocido puerta_a(std::uint16_t puerto, const cifrado::Huella::Bytes& huella) {
  RelayConocido puerta;
  const std::string texto = "127.0.0.1:" + std::to_string(puerto);
  puerta.camino = caminos_de_prueba::camino_ip(texto.c_str());
  puerta.huella = huella;
  return puerta;
}

}

TEST_CASE("ServidorNodoTresNodosEn127QuedanIguales") {
  auto id_a = identidad_nueva();
  auto id_b = identidad_nueva();
  auto id_c = identidad_nueva();
  const std::array<std::uint16_t, 3> puertos{puerto_libre(), puerto_libre(), puerto_libre()};
  const std::array<cifrado::Huella::Bytes, 3> huellas{id_a.huella().bytes(), id_b.huella().bytes(),
                                                      id_c.huella().bytes()};
  Base base_a(L"a", ConfigDeRed{});
  Base base_b(L"b", ConfigDeRed{});
  Base base_c(L"c", ConfigDeRed{});
  auto opciones = [&](const Base& base, std::size_t cual) {
    auto elegidas = base.en(abiertas(opciones_de_nodo()));
    elegidas.nodo.cada = 300ms;
    elegidas.nodo.puertas = {puerta_a(puertos[(cual + 1) % 3], huellas[(cual + 1) % 3])};
    return elegidas;
  };
  ServidorDePrueba a(opciones(base_a, 0), &id_a, {kLocal, puertos[0]});
  ServidorDePrueba b(opciones(base_b, 1), &id_b, {kLocal, puertos[1]});
  ServidorDePrueba c(opciones(base_c, 2), &id_c, {kLocal, puertos[2]});
  const std::array<const ServidorDePrueba*, 3> servidores{&a, &b, &c};
#ifdef VENTRIK_CLASICA
  for (const auto* servidor : servidores) {
    CHECK(niega(*servidor));
  }
#else
  for (std::size_t i = 0; i < 3; ++i) {
    NodoManual nodo(servidores[i]->direccion(), servidores[i]->huella());
    auto semilla = lista_con(2 * i, 2 * i + 2);
    const auto vuelta = intercambiar(nodo, semilla);
    CHECK_FALSE(vuelta.negado);
    CHECK_FALSE(vuelta.cortado);
  }
  for (const auto* servidor : servidores) {
    CHECK(esperar_que(
        [&] {
          NodoManual nodo(servidor->direccion(), servidor->huella());
          auto vacia = lista_abierta();
          const auto vuelta = intercambiar(nodo, vacia);
          return !vuelta.negado && vuelta.terminado && vacia.fichas.size() == 6;
        },
        30s));
  }
#endif
}

TEST_CASE("ServidorNodoFichasEnMasaDesdeUnaIpChocanConElTope") {
  Base base(L"masa", ConfigDeRed{});
  ServidorDePrueba servidor(base.en(abiertas(opciones_de_nodo())));
  if (niega(servidor)) {
    CHECK(base.en(opciones_de_nodo()).clasica);
    return;
  }
  {
    NodoManual nodo(servidor.direccion(), servidor.huella());
    auto masa = lista_con(0, 20, "203.0.113.", true);
    CHECK_FALSE(intercambiar(nodo, masa).negado);
  }
  std::size_t recibidas = 0;
  CHECK(esperar_que(
      [&] {
        NodoManual nodo(servidor.direccion(), servidor.huella());
        auto vacia = lista_abierta();
        intercambiar(nodo, vacia);
        recibidas = vacia.fichas.size();
        return recibidas > 0;
      },
      15s));
  CHECK(recibidas >= 1);
  CHECK(recibidas <= 4);
}

TEST_CASE("ServidorNodoTercerIntercambioDesdeUnaIpNoPasa") {
  Base base(L"tercero", ConfigDeRed{});
  ServidorDePrueba servidor(base.en(opciones_de_nodo()));
  if (base.en(opciones_de_nodo()).clasica) {
    CHECK(niega(servidor));
    return;
  }
  CHECK_FALSE(niega(servidor));
  CHECK_FALSE(niega(servidor));
  CHECK(niega(servidor));
  CHECK(servidor.cuantos(Evento::bloqueada) == 0);
}

TEST_CASE("ServidorNodoClasicaNoEsNodo") {
  Base base(L"clasica", ConfigDeRed{});
  auto opciones = base.en(opciones_de_nodo());
  opciones.clasica = true;
  ServidorDePrueba servidor(opciones);
  CHECK(niega(servidor));
  CHECK(niega(servidor));
  CHECK(niega(servidor));
}

TEST_CASE("ServidorNodoServidorPorRelayNoEsNodo") {
  Base base(L"relay", red_con_relay());
  ServidorDePrueba servidor(base.en(abiertas(opciones_de_nodo())));
  CHECK(niega(servidor));
}

TEST_CASE("ServidorNodoRelayMarcadoSinRelaysEsNodoComoApagado") {
  ConfigDeRed red;
  red.usar_relay = true;
  Base base(L"marcado", red);
  ServidorDePrueba servidor(base.en(abiertas(opciones_de_nodo())));
  CHECK(niega(servidor) == base.en(opciones_de_nodo()).clasica);
}

TEST_CASE("ServidorNodoAlPrenderElRelayDejaDeSerNodo") {
  Base base(L"prender", ConfigDeRed{});
  auto opciones = base.en(abiertas(opciones_de_nodo()));
  if (opciones.clasica) {
    return;
  }
  ServidorDePrueba servidor(opciones);
  NodoManual nodo(servidor.direccion(), servidor.huella());
  auto lista = lista_con(0, 3);
  IntercambioDeNodo yo(lista, nodo.destino(), TopesDeIntercambio{});
  nodo.mandar(yo.empezar_llamando(fecha_de_nodo(), std::chrono::steady_clock::now()));
  const auto primero = nodo.leer(5s);
  REQUIRE(primero);
  REQUIRE(primero->tipo == static_cast<std::uint16_t>(TipoMensaje::nodo_cajones));
  ClienteManual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  duena.mandar(CambiarConfigDeRed{red_con_relay()});
  CHECK(nodo.cortada(5s));
  CHECK(niega(servidor));
}

TEST_CASE("ServidorNodoSaludoDeNodoNoCuentaComoFalla") {
  auto opciones = opciones_de_nodo();
  opciones.proteccion.fallas_para_bloquear = 3;
  ServidorDePrueba servidor(opciones);
  for (int i = 0; i < 6; ++i) {
    CHECK(niega(servidor));
  }
  Base base(L"saludo", ConfigDeRed{});
  auto como_nodo = base.en(opciones_de_nodo());
  como_nodo.proteccion.fallas_para_bloquear = 3;
  ServidorDePrueba nodo(como_nodo);
  for (int i = 0; i < 6; ++i) {
    niega(nodo);
  }
  CHECK(servidor.cuantos(Evento::bloqueada) == 0);
  CHECK(nodo.cuantos(Evento::bloqueada) == 0);
  ClienteManual ana(servidor);
  CHECK(ana.presentarse("Ana", opciones.codigo_dueno));
  ClienteManual beto(nodo);
  CHECK(beto.presentarse("Ana", como_nodo.codigo_dueno));
}

TEST_CASE("ServidorNodoNodoLlenoNoFrenaEntradaDeUsuarios") {
  Base base(L"lleno", ConfigDeRed{});
  auto opciones = base.en(opciones_de_nodo());
  opciones.nodo.a_la_vez_por_ip = 10;
  opciones.nodo.intercambios_por_ip = 1000;
  opciones.nodo.intercambios_por_minuto = 1000;
  opciones.conexiones_maximas = 1;
  ServidorDePrueba servidor(opciones);
  if (opciones.clasica) {
    CHECK(niega(servidor));
    return;
  }
  std::vector<std::unique_ptr<NodoManual>> abiertos;
  auto lista = lista_con(0, 3);
  std::vector<std::unique_ptr<IntercambioDeNodo>> intercambios;
  for (int i = 0; i < 4; ++i) {
    abiertos.push_back(std::make_unique<NodoManual>(servidor.direccion(), servidor.huella()));
    intercambios.push_back(std::make_unique<IntercambioDeNodo>(lista, servidor.direccion(), TopesDeIntercambio{}));
    abiertos.back()->mandar(
        intercambios.back()->empezar_llamando(fecha_de_nodo(), std::chrono::steady_clock::now()));
    const auto primero = abiertos.back()->leer(5s);
    REQUIRE(primero);
    CHECK(primero->tipo == static_cast<std::uint16_t>(TipoMensaje::nodo_cajones));
  }
  CHECK(niega(servidor));
  ClienteManual ana(servidor);
  CHECK(ana.presentarse("Ana", opciones.codigo_dueno));
  CHECK(servidor.cuantos(Evento::bloqueada) == 0);
}

TEST_CASE("ServidorNodoConRelayNoConectaDirectoANodosDeLaLibreta") {
  red::Socket escucha;
  red::Socket udp;
  const std::uint16_t puerto = red::escuchar_con_udp({kLocal, 0}, escucha, udp);
  REQUIRE(puerto != 0);
  cifrado::Huella::Bytes ajena{};
  ajena.fill(0x42);
  {
    Base base(L"con_relay", red_con_relay());
    auto opciones = base.en(opciones_de_nodo());
    opciones.nodo.cada = 100ms;
    opciones.nodo.puertas = {puerta_a(puerto, ajena)};
    ServidorDePrueba servidor(opciones);
    CHECK(red::esperar(escucha, true, false, 1500ms) == red::Espera::tiempo_vencido);
  }
  Base base(L"sin_relay", ConfigDeRed{});
  auto opciones = base.en(opciones_de_nodo());
  opciones.nodo.cada = 100ms;
  opciones.nodo.puertas = {puerta_a(puerto, ajena)};
  ServidorDePrueba servidor(opciones);
  const auto llego = red::esperar(escucha, true, false, 3000ms);
  CHECK(llego == (opciones.clasica ? red::Espera::tiempo_vencido : red::Espera::lista));
}

TEST_CASE("ServidorNodoMascaraMentirosaChocaConLaSubidaTotal") {
  Base base(L"mascara", ConfigDeRed{});
  auto opciones = base.en(opciones_de_nodo());
  opciones.nodo.subida_por_minuto = 64;
  ServidorDePrueba servidor(opciones);
  if (opciones.clasica) {
    CHECK(niega(servidor));
    return;
  }
  NodoManual nodo(servidor.direccion(), servidor.huella());
  NodoHola hola;
  hola.ahora = fecha_de_nodo();
  hola.fichas = 64;
  for (std::size_t i = 0; i < hola.resumenes.size(); ++i) {
    hola.resumenes[i] = 0x1234567890ull + i;
  }
  Escritor escritor;
  escribir(escritor, hola);
  REQUIRE(escritor.ok());
  nodo.mandar(TipoMensaje::nodo_hola, escritor.datos());
  const auto primero = nodo.leer(5s);
  REQUIRE(primero);
  REQUIRE(primero->tipo == static_cast<std::uint16_t>(TipoMensaje::nodo_cajones));
  const auto cajones = leer_mensaje<NodoCajones>(primero->cuerpo);
  REQUIRE(cajones);
  CHECK(cajones->mascara != 0);
  for (std::size_t cajon = 0; cajon < kCajonesDeNodo; ++cajon) {
    if ((cajones->mascara >> cajon) & 1u) {
      Escritor indice;
      escribir(indice, NodoIndice{static_cast<std::uint8_t>(cajon), {}});
      REQUIRE(indice.ok());
      nodo.mandar(TipoMensaje::nodo_indice, indice.datos());
    }
  }
  std::size_t recibidos = 0;
  const auto hasta = std::chrono::steady_clock::now() + 5s;
  while (std::chrono::steady_clock::now() < hasta && nodo.leer(100ms)) {
    ++recibidos;
  }
  CHECK(nodo.cortada(5s));
  CHECK(recibidos < 8);
  CHECK(servidor.cuantos(Evento::bloqueada) == 0);
}
