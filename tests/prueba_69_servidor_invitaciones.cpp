#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include <sqlite3.h>

#include "cliente_manual.h"
#include "common/utf.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using ventrik::servidor::Evento;

namespace {

using Manual = ClienteManual;

class Archivo {
 public:
  explicit Archivo(const std::wstring& nombre) {
    std::array<wchar_t, MAX_PATH> carpeta{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
    ruta_ = std::wstring(carpeta.data()) + L"ventrik_69_invitaciones_" + nombre + L"_" +
            std::to_wstring(GetCurrentProcessId()) + L".db";
    borrar();
  }
  ~Archivo() { borrar(); }
  Archivo(const Archivo&) = delete;
  Archivo& operator=(const Archivo&) = delete;
  const std::wstring& ruta() const { return ruta_; }

 private:
  void borrar() const {
    for (const auto* final : {L"", L"-wal", L"-shm"}) {
      DeleteFileW((ruta_ + final).c_str());
    }
  }
  std::wstring ruta_;
};

ventrik::servidor::Opciones opciones_con(const std::wstring& archivo = {}) {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.identidades_nuevas_por_ip = 100;
  opciones.proteccion.rafaga_por_ip = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.archivo_base = archivo;
  return opciones;
}

CodigoCorto codigo_de(int numero) {
  CodigoCorto codigo{'Q', 'Q', 'Q', 'Q', 'Q', 'Q', 'Q', 'Q'};
  codigo[0] = static_cast<std::uint8_t>('A' + numero % 26);
  codigo[1] = static_cast<std::uint8_t>('A' + numero / 26 % 26);
  return codigo;
}

UsarInvitacion por_enlace(const SecretoInvitacion& secreto) {
  UsarInvitacion invitacion;
  invitacion.secreto = secreto;
  return invitacion;
}

UsarInvitacion por_codigo(const CodigoCorto& codigo) {
  UsarInvitacion invitacion;
  invitacion.clase = ClaseDeInvitacion::codigo_corto;
  invitacion.codigo = codigo;
  return invitacion;
}

InvitacionCreada crear(Manual& quien, const OpcionesDeInvitacion& opciones = {}) {
  quien.mandar(CrearInvitacion{opciones});
  auto creada = quien.esperar<InvitacionCreada>();
  REQUIRE(creada);
  return *creada;
}

std::vector<InvitacionInfo> lista_de(Manual& quien) {
  quien.mandar(PedirInvitaciones{});
  const auto lista = quien.esperar<ListaDeInvitaciones>();
  REQUIRE(lista);
  return lista->lista;
}

InvitacionInfo la_de(const std::vector<InvitacionInfo>& lista, std::uint32_t id) {
  const auto encontrada =
      std::find_if(lista.begin(), lista.end(), [id](const InvitacionInfo& info) { return info.id == id; });
  REQUIRE(encontrada != lista.end());
  return *encontrada;
}

bool entra(const ServidorDePrueba& servidor, const std::string& nombre, const std::optional<UsarInvitacion>& invitacion,
           const std::string& contrasena = {}) {
  Manual cliente(servidor);
  if (invitacion) {
    cliente.mandar(*invitacion);
  }
  return !cliente.entrar(nombre, contrasena);
}

PresentacionRechazada rechazo(const ServidorDePrueba& servidor, const std::string& nombre,
                              const std::optional<UsarInvitacion>& invitacion, const std::string& contrasena = {}) {
  Manual cliente(servidor);
  if (invitacion) {
    cliente.mandar(*invitacion);
  }
  const auto respuesta = cliente.entrar(nombre, contrasena);
  REQUIRE(respuesta);
  return *respuesta;
}

MotivoPresentacion motivo(const ServidorDePrueba& servidor, const std::string& nombre,
                          const std::optional<UsarInvitacion>& invitacion, const std::string& contrasena = {}) {
  return rechazo(servidor, nombre, invitacion, contrasena).motivo;
}

int contar(const Archivo& archivo, const std::string& sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo.ruta()).c_str(), &base, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK);
  sqlite3_stmt* consulta = nullptr;
  const bool lista = sqlite3_prepare_v2(base, sql.c_str(), -1, &consulta, nullptr) == SQLITE_OK;
  const int total = lista && sqlite3_step(consulta) == SQLITE_ROW ? sqlite3_column_int(consulta, 0) : -1;
  sqlite3_finalize(consulta);
  sqlite3_close(base);
  return total;
}

ventrik::red::Direccion ip_de_prueba(unsigned n) { return {0x7F000000u | (69u << 16) | (n << 8) | 1u, 0}; }

std::unique_ptr<Manual> desde(const ServidorDePrueba& servidor, unsigned n) {
  const auto origen = ip_de_prueba(n);
  return std::make_unique<Manual>(servidor,
                                  ventrik::red::conectar(servidor.direccion(), std::chrono::seconds(2), nullptr, &origen));
}

std::optional<PresentacionRechazada> con_invitacion_desde(const ServidorDePrueba& servidor, unsigned n,
                                                          const std::string& nombre, const UsarInvitacion& invitacion) {
  const auto cliente = desde(servidor, n);
  cliente->mandar(invitacion);
  return cliente->entrar(nombre);
}

}

TEST_CASE("Filtro69S04 invitaciones: los codigos equivocados bloquean esa IP con la proteccion de siempre y otra IP entra con su codigo") {
  auto opciones = opciones_con();
  opciones.proteccion.fallas_para_bloquear = 3;
  opciones.espera_tras_fallo = std::chrono::milliseconds(0);
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto una = crear(ana);
  for (int numero = 0; numero < 3; ++numero) {
    CAPTURE(numero);
    const auto respuesta = con_invitacion_desde(servidor, 1, "Beto", por_codigo(codigo_de(numero)));
    REQUIRE(respuesta);
    CHECK(respuesta->motivo == MotivoPresentacion::invitacion_invalida);
  }
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
  CHECK_FALSE(con_invitacion_desde(servidor, 2, "Carla", por_codigo(una.codigo)));
}

TEST_CASE("Filtro69S04 invitaciones: pasado el tope general de codigos equivocados todo codigo espera, el enlace no, y se anota una vez") {
  Archivo archivo(L"tope");
  auto opciones = opciones_con(archivo.ruta());
  opciones.espera_tras_fallo = std::chrono::milliseconds(0);
  opciones.codigos_malos_por_minuto = 4;
  {
    ServidorDePrueba servidor(opciones);
    Manual ana(servidor);
    REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
    const auto una = crear(ana);
    for (unsigned n = 0; n < 4; ++n) {
      CAPTURE(n);
      const auto respuesta = con_invitacion_desde(servidor, 10 + n, "Beto", por_codigo(codigo_de(static_cast<int>(n))));
      REQUIRE(respuesta);
      CHECK(respuesta->motivo == MotivoPresentacion::invitacion_invalida);
    }
    const auto tope = con_invitacion_desde(servidor, 20, "Beto", por_codigo(una.codigo));
    REQUIRE(tope);
    CHECK(tope->motivo == MotivoPresentacion::esperar);
    CHECK(tope->espera >= 1);
    const auto otro = con_invitacion_desde(servidor, 21, "Beto", por_codigo(codigo_de(30)));
    REQUIRE(otro);
    CHECK(otro->motivo == MotivoPresentacion::esperar);
    CHECK(entra(servidor, "Carla", por_enlace(una.secreto)));
  }
  CHECK(contar(archivo, "SELECT COUNT(*) FROM seguridad WHERE tipo = 17") == 1);
}

TEST_CASE("Filtro69S04 invitaciones: una rafaga de codigos equivocados a la vez no pasa del tope general") {
  auto opciones = opciones_con();
  opciones.espera_tras_fallo = std::chrono::milliseconds(0);
  opciones.codigos_malos_por_minuto = 4;
  ServidorDePrueba servidor(opciones);
  std::vector<std::unique_ptr<Manual>> clientes;
  for (unsigned n = 0; n < 10; ++n) {
    clientes.push_back(desde(servidor, 30 + n));
  }
  for (std::size_t n = 0; n < clientes.size(); ++n) {
    clientes[n]->mandar(por_codigo(codigo_de(static_cast<int>(n))));
    clientes[n]->presentar("Intruso" + std::to_string(n));
  }
  int invalidas = 0;
  int esperar = 0;
  for (const auto& cliente : clientes) {
    const auto respuesta = cliente->respuesta();
    REQUIRE(respuesta);
    invalidas += respuesta->motivo == MotivoPresentacion::invitacion_invalida ? 1 : 0;
    esperar += respuesta->motivo == MotivoPresentacion::esperar ? 1 : 0;
  }
  CHECK(invalidas == 4);
  CHECK(esperar == 6);
}


TEST_CASE("Filtro69S09 invitaciones: si la entrada falla despues de usar la invitacion, el uso se devuelve") {
  auto opciones = opciones_con();
  opciones.identidades_nuevas_por_ip = 1;
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto una = crear(ana, OpcionesDeInvitacion{5, 0, false, false, true});
  const auto por_letras = crear(ana, OpcionesDeInvitacion{5, 1, false, false, false});
  CHECK(entra(servidor, "Beto", std::nullopt));
  CHECK(motivo(servidor, "Carla", por_enlace(una.secreto)) == MotivoPresentacion::demasiadas);
  CHECK(motivo(servidor, "Carla", por_codigo(por_letras.codigo)) == MotivoPresentacion::demasiadas);
  CHECK_FALSE(con_invitacion_desde(servidor, 50, "Dani", por_enlace(una.secreto)));
  CHECK_FALSE(con_invitacion_desde(servidor, 51, "Eli", por_codigo(por_letras.codigo)));
  const auto gastada = con_invitacion_desde(servidor, 52, "Fede", por_enlace(una.secreto));
  REQUIRE(gastada);
  CHECK(gastada->motivo == MotivoPresentacion::invitacion_gastada);
  const auto lista = lista_de(ana);
  CHECK(la_de(lista, una.id).usos == 1);
  CHECK(la_de(lista, una.id).usada_por == "Dani");
  CHECK(la_de(lista, por_letras.id).usos == 1);
  CHECK(la_de(lista, por_letras.id).usada_por == "Eli");
}
