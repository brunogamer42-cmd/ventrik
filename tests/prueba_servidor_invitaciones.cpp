#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include <sqlite3.h>

#include "cliente_manual.h"
#include "common/niveles.h"
#include "common/utf.h"
#include "server/base.h"
#include "server/consulta.h"
#include "server/contrasena.h"
#include "server/invitaciones.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using ventrik::servidor::ahora_ms;
using ventrik::servidor::Base;
using ventrik::servidor::Evento;

namespace {

using Manual = ClienteManual;

constexpr ventrik::cifrado::Argon2 kRapido{8 * 1024, 1};
constexpr std::uint64_t kHora = 3600 * 1000;

class Archivo {
 public:
  explicit Archivo(const std::wstring& nombre) {
    std::array<wchar_t, MAX_PATH> carpeta{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
    ruta_ = std::wstring(carpeta.data()) + L"ventrik_invitaciones_" + nombre + L"_" +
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

std::unique_ptr<Base> abrir(const Archivo& archivo) {
  auto base = Base::abrir(archivo.ruta(), "General");
  REQUIRE(base);
  return base;
}

ventrik::servidor::UsuarioGuardado miembro(const std::string& nombre, bool admin) {
  const auto identidad = identidad_de(nombre);
  ventrik::servidor::UsuarioGuardado guardado;
  guardado.clave = identidad->publica();
  guardado.nombre = nombre;
  guardado.admin = admin;
  guardado.creado_ms = guardado.visto_ms = ahora_ms();
  guardado.entradas = 1;
  return guardado;
}

SecretoInvitacion secreto_de(std::uint8_t byte) {
  SecretoInvitacion secreto{};
  secreto.fill(byte);
  return secreto;
}

CodigoCorto codigo_de(int numero) {
  CodigoCorto codigo{'Q', 'Q', 'Q', 'Q', 'Q', 'Q', 'Q', 'Q'};
  codigo[0] = static_cast<std::uint8_t>('A' + numero % 26);
  codigo[1] = static_cast<std::uint8_t>('A' + numero / 26 % 26);
  return codigo;
}

void guardar_invitacion(Base& base, std::uint8_t numero, const OpcionesDeInvitacion& opciones, std::uint64_t cuando) {
  const auto nueva = ventrik::servidor::invitacion_nueva(clave_de_segundo_paso(), secreto_de(numero), codigo_de(numero),
                                                         opciones, miembro("Ana", false).clave, cuando);
  REQUIRE(nueva);
  REQUIRE(base.crear_invitacion(*nueva, cuando));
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

MotivoNegado negado(Manual& quien, TipoMensaje pedido) {
  const auto respuesta = quien.negado_de(pedido);
  REQUIRE(respuesta);
  return respuesta->motivo;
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

bool aparece(const Archivo& archivo, const std::vector<std::uint8_t>& buscado) {
  for (const auto* final : {L"", L"-wal"}) {
    std::ifstream entrada(archivo.ruta() + final, std::ios::binary);
    const std::vector<char> todo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
    if (std::search(todo.begin(), todo.end(), buscado.begin(), buscado.end(),
                    [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; }) != todo.end()) {
      return true;
    }
  }
  return false;
}

bool es_letra_de_codigo(std::uint8_t letra) { return (letra >= 'A' && letra <= 'Z') || (letra >= '2' && letra <= '7'); }

}

TEST_CASE("Invitaciones: el dueño y un admin crean, listan y anulan, los demás no, y ni el secreto ni el código quedan escritos") {
  Archivo archivo(L"permisos");
  abrir(archivo)->guardar_usuario(miembro("Beto", true));
  std::vector<std::vector<std::uint8_t>> escondidos;
  {
    const auto opciones = opciones_con(archivo.ruta());
    ServidorDePrueba servidor(opciones);
    Manual ana(servidor);
    REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
    Manual beto(servidor);
    REQUIRE(beto.presentarse("Beto"));
    Manual carla(servidor);
    REQUIRE(carla.presentarse("Carla"));
    const auto antes = ahora_ms();
    const auto de_ana = crear(ana);
    const auto de_beto = crear(beto, OpcionesDeInvitacion{0, 1, false, false, false});
    CHECK(de_ana.id != de_beto.id);
    CHECK(de_ana.vence_ms >= antes + 604800ull * 1000);
    CHECK(de_beto.vence_ms >= antes + 1800ull * 1000);
    CHECK(de_beto.vence_ms <= ahora_ms() + 1800ull * 1000);
    CHECK(de_ana.secreto != SecretoInvitacion{});
    CHECK(de_ana.secreto != de_beto.secreto);
    CHECK(de_ana.codigo != de_beto.codigo);
    CHECK(std::all_of(de_ana.codigo.begin(), de_ana.codigo.end(), es_letra_de_codigo));
    CHECK(std::all_of(de_beto.codigo.begin(), de_beto.codigo.end(), es_letra_de_codigo));
    for (const auto* creada : {&de_ana, &de_beto}) {
      escondidos.emplace_back(creada->secreto.begin(), creada->secreto.end());
      escondidos.emplace_back(creada->codigo.begin(), creada->codigo.end());
    }
    carla.mandar(CrearInvitacion{});
    carla.mandar(PedirInvitaciones{});
    carla.mandar(AnularInvitacion{de_ana.id});
    for (const auto tipo :
         {TipoMensaje::crear_invitacion, TipoMensaje::pedir_invitaciones, TipoMensaje::anular_invitacion}) {
      CHECK(negado(carla, tipo) == MotivoNegado::sin_permiso);
    }
    CHECK_FALSE(carla.cortada(200ms));
    const auto lista = lista_de(ana);
    CHECK(lista.size() == 2);
    CHECK(la_de(lista, de_ana.id).creador == "Ana");
    CHECK(la_de(lista, de_ana.id).usos_maximos == 0);
    CHECK(la_de(lista, de_beto.id).creador == "Beto");
    CHECK(la_de(lista, de_beto.id).usos_maximos == 1);
    CHECK(la_de(lista, de_beto.id).usos == 0);
    CHECK_FALSE(la_de(lista, de_beto.id).anulada);
    beto.mandar(AnularInvitacion{de_ana.id});
    const auto despues = beto.esperar<ListaDeInvitaciones>();
    REQUIRE(despues);
    CHECK(std::none_of(despues->lista.begin(), despues->lista.end(),
                       [&de_ana](const InvitacionInfo& info) { return info.id == de_ana.id && !info.anulada; }));
    beto.mandar(AnularInvitacion{de_ana.id});
    CHECK(negado(beto, TipoMensaje::anular_invitacion) == MotivoNegado::no_existe);
  }
  CHECK(contar(archivo, "SELECT COUNT(*) FROM seguridad WHERE tipo = 15") == 2);
  CHECK(contar(archivo, "SELECT COUNT(*) FROM seguridad WHERE tipo = 16") == 1);
  for (const auto& escondido : escondidos) {
    CHECK_FALSE(aparece(archivo, escondido));
  }
}

TEST_CASE("Invitaciones: con la opción de invitaciones de un uso no se crean de varios usos ni sin vencimiento") {
  auto opciones = opciones_con();
  ventrik::Seguridad seguridad;
  seguridad.nivel = ventrik::Nivel::personalizado;
  seguridad.opciones[ventrik::Opcion::invitaciones_de_un_uso] = 1;
  opciones.seguridad = seguridad;
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  for (const auto& mala : {OpcionesDeInvitacion{5, 0, false, false, false}, OpcionesDeInvitacion{0, 2, false, false, false},
                           OpcionesDeInvitacion{6, 1, false, false, false}, OpcionesDeInvitacion{6, 0, false, false, true}}) {
    ana.mandar(CrearInvitacion{mala});
    CHECK(negado(ana, TipoMensaje::crear_invitacion) == MotivoNegado::invitacion_invalida);
  }
  CHECK(crear(ana, OpcionesDeInvitacion{0, 1, false, false, false}).id != 0);
  CHECK(crear(ana, OpcionesDeInvitacion{5, 3, false, false, true}).id != 0);
  CHECK_FALSE(ana.cortada(200ms));
}

TEST_CASE("Invitaciones: con cien activas no se crea otra hasta anular una") {
  Archivo archivo(L"cien");
  {
    auto base = abrir(archivo);
    for (int numero = 0; numero < 100; ++numero) {
      guardar_invitacion(*base, static_cast<std::uint8_t>(numero), {}, ahora_ms());
    }
  }
  const auto opciones = opciones_con(archivo.ruta());
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  ana.mandar(CrearInvitacion{});
  CHECK(negado(ana, TipoMensaje::crear_invitacion) == MotivoNegado::demasiadas_invitaciones);
  const auto lista = lista_de(ana);
  REQUIRE(lista.size() == 100);
  ana.mandar(AnularInvitacion{lista.front().id});
  REQUIRE(ana.esperar<ListaDeInvitaciones>());
  CHECK(crear(ana).id != 0);
}

TEST_CASE("Invitaciones: una de un solo uso deja entrar a uno y queda anulada, una de un uso se gasta, y a un miembro viejo no le gasta usos") {
  const auto opciones = opciones_con();
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto una = crear(ana, OpcionesDeInvitacion{5, 0, false, false, true});
  const auto por_letras = crear(ana, OpcionesDeInvitacion{5, 1, false, false, false});
  CHECK(entra(servidor, "Beto", por_enlace(una.secreto)));
  CHECK(motivo(servidor, "Carla", por_enlace(una.secreto)) == MotivoPresentacion::invitacion_gastada);
  CHECK(entra(servidor, "Beto", por_enlace(una.secreto)));
  CHECK(entra(servidor, "Beto", por_codigo(por_letras.codigo)));
  CHECK(entra(servidor, "Dani", por_codigo(por_letras.codigo)));
  CHECK(motivo(servidor, "Eli", por_codigo(por_letras.codigo)) == MotivoPresentacion::invitacion_gastada);
  const auto lista = lista_de(ana);
  CHECK(la_de(lista, una.id).usos == 1);
  CHECK(la_de(lista, una.id).usada_por == "Beto");
  CHECK(la_de(lista, por_letras.id).usos == 1);
  CHECK(la_de(lista, por_letras.id).usada_por == "Dani");
}

TEST_CASE("Invitaciones: dos a la vez sobre el último uso, entra uno y el otro recibe gastada") {
  const auto opciones = opciones_con();
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  for (int vuelta = 0; vuelta < 3; ++vuelta) {
    const auto una = crear(ana, OpcionesDeInvitacion{5, 1, false, false, false});
    Manual primero(servidor);
    Manual segundo(servidor);
    primero.mandar(por_enlace(una.secreto));
    segundo.mandar(por_enlace(una.secreto));
    primero.presentar("Beto" + std::to_string(vuelta));
    segundo.presentar("Carla" + std::to_string(vuelta));
    const auto uno = primero.respuesta();
    const auto otro = segundo.respuesta();
    REQUIRE(uno.has_value() != otro.has_value());
    CHECK((uno ? uno->motivo : otro->motivo) == MotivoPresentacion::invitacion_gastada);
  }
}

TEST_CASE("Invitaciones: una vencida, una anulada y una que no existe no dejan entrar, y al arrancar se borran las viejas") {
  Archivo archivo(L"vencidas");
  {
    auto base = abrir(archivo);
    guardar_invitacion(*base, 1, OpcionesDeInvitacion{0, 0, false, false, false}, ahora_ms() - 2 * kHora);
    guardar_invitacion(*base, 2, OpcionesDeInvitacion{0, 0, false, false, false}, ahora_ms() - 72 * kHora);
  }
  {
    const auto opciones = opciones_con(archivo.ruta());
    ServidorDePrueba servidor(opciones);
    CHECK(motivo(servidor, "Beto", por_enlace(secreto_de(1))) == MotivoPresentacion::invitacion_vencida);
    CHECK(motivo(servidor, "Beto", por_codigo(codigo_de(1))) == MotivoPresentacion::invitacion_vencida);
    CHECK(motivo(servidor, "Beto", por_enlace(secreto_de(2))) == MotivoPresentacion::invitacion_invalida);
    CHECK(motivo(servidor, "Beto", por_enlace(secreto_de(3))) == MotivoPresentacion::invitacion_invalida);
    Manual ana(servidor);
    REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
    const auto anulada = crear(ana);
    ana.mandar(AnularInvitacion{anulada.id});
    REQUIRE(ana.esperar<ListaDeInvitaciones>());
    CHECK(motivo(servidor, "Carla", por_enlace(anulada.secreto)) == MotivoPresentacion::invitacion_gastada);
    CHECK(entra(servidor, "Carla", std::nullopt));
  }
  CHECK(contar(archivo, "SELECT COUNT(*) FROM invitaciones WHERE creada < " + std::to_string(ahora_ms() - 48 * kHora)) ==
        0);
  CHECK(contar(archivo, "SELECT COUNT(*) FROM invitaciones") == 2);
}

TEST_CASE("Invitaciones: la que entra sin contraseña saltea solo la contraseña del servidor, y las otras la piden") {
  auto opciones = opciones_con();
  opciones.poner_contrasena = ventrik::servidor::guardar_contrasena("sésamo", kRapido);
  REQUIRE(opciones.poner_contrasena);
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto libre = crear(ana, OpcionesDeInvitacion{5, 0, true, false, false});
  const auto comun = crear(ana);
  CHECK(entra(servidor, "Beto", por_enlace(libre.secreto)));
  CHECK(motivo(servidor, "Carla", por_enlace(comun.secreto)) == MotivoPresentacion::falta_contrasena);
  CHECK(motivo(servidor, "Carla", std::nullopt) == MotivoPresentacion::falta_contrasena);
  CHECK(entra(servidor, "Dani", por_enlace(comun.secreto), "sésamo"));
  CHECK(motivo(servidor, "Eli", por_enlace(comun.secreto), "otra") == MotivoPresentacion::contrasena_incorrecta);
  const auto lista = lista_de(ana);
  CHECK(la_de(lista, libre.id).usos == 1);
  CHECK(la_de(lista, comun.id).usos == 1);
}

TEST_CASE("Invitaciones: con solo con invitación no entra un nuevo sin invitación, sí con una, y un miembro viejo entra sin ella") {
  Archivo archivo(L"solo");
  {
    auto base = abrir(archivo);
    ConfigDeRed config;
    config.solo_con_invitacion = true;
    REQUIRE(base->guardar_config_de_red(config));
    REQUIRE(base->guardar_usuario(miembro("Beto", false)));
  }
  const auto opciones = opciones_con(archivo.ruta());
  ServidorDePrueba servidor(opciones);
  CHECK(motivo(servidor, "Carla", std::nullopt) == MotivoPresentacion::solo_con_invitacion);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto una = crear(ana);
  CHECK(entra(servidor, "Carla", por_enlace(una.secreto)));
  CHECK(entra(servidor, "Carla", std::nullopt));
  CHECK(entra(servidor, "Beto", std::nullopt));
  CHECK(la_de(lista_de(ana), una.id).usos == 1);
}

TEST_CASE("Invitaciones: un miembro temporal que sale se borra, y uno común queda") {
  Archivo archivo(L"temporal");
  {
    ConfigDeRed config;
    config.solo_con_invitacion = true;
    REQUIRE(abrir(archivo)->guardar_config_de_red(config));
  }
  {
    const auto opciones = opciones_con(archivo.ruta());
    ServidorDePrueba servidor(opciones);
    Manual ana(servidor);
    REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
    const auto temporal = crear(ana, OpcionesDeInvitacion{5, 0, false, true, false});
    const auto comun = crear(ana);
    CHECK(entra(servidor, "Beto", por_enlace(temporal.secreto)));
    CHECK(entra(servidor, "Carla", por_enlace(comun.secreto)));
    REQUIRE(esperar_que([&servidor] { return servidor.cuantos(Evento::salio) >= 2; }));
    CHECK(motivo(servidor, "Beto", std::nullopt) == MotivoPresentacion::solo_con_invitacion);
    CHECK(entra(servidor, "Carla", std::nullopt));
    Manual dani(servidor);
    dani.mandar(por_enlace(temporal.secreto));
    CHECK_FALSE(dani.entrar("Dani"));
  }
  const auto clave = miembro("Dani", false).clave;
  std::string hex;
  for (const auto byte : clave) {
    hex += "0123456789ABCDEF"[byte >> 4];
    hex += "0123456789ABCDEF"[byte & 15];
  }
  CHECK(contar(archivo, "SELECT COUNT(*) FROM usuarios WHERE clave = x'" + hex + "'") == 0);
  CHECK(contar(archivo, "SELECT COUNT(*) FROM usuarios WHERE nombre = 'Carla'") == 1);
}

TEST_CASE("Invitaciones: los códigos equivocados hacen esperar cada vez más a esa IP sin frenar a los del enlace") {
  const auto opciones = opciones_con();
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto una = crear(ana);
  const CodigoCorto malo{'K', 'X', '7', 'M', 'P', '2', 'Q', 'R'};
  const auto primero = rechazo(servidor, "Beto", por_codigo(malo));
  CHECK(primero.motivo == MotivoPresentacion::invitacion_invalida);
  CHECK(primero.espera >= 1);
  const auto enseguida = rechazo(servidor, "Beto", por_codigo(una.codigo));
  CHECK(enseguida.motivo == MotivoPresentacion::esperar);
  CHECK(enseguida.espera >= 1);
  CHECK(entra(servidor, "Carla", por_enlace(una.secreto)));
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  const auto segundo = rechazo(servidor, "Beto", por_codigo(malo));
  CHECK(segundo.motivo == MotivoPresentacion::invitacion_invalida);
  CHECK(segundo.espera >= 2);
  CHECK(entra(servidor, "Dani", por_enlace(una.secreto)));
}

TEST_CASE("Invitaciones: el código de una ya usada o anulada dice gastada y no hace esperar ni suma al tope") {
  auto opciones = opciones_con();
  opciones.espera_tras_fallo = std::chrono::milliseconds(0);
  ServidorDePrueba servidor(opciones);
  Manual ana(servidor);
  REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
  const auto una = crear(ana, OpcionesDeInvitacion{5, 0, false, false, true});
  const auto anulada = crear(ana);
  const auto buena = crear(ana);
  ana.mandar(AnularInvitacion{anulada.id});
  REQUIRE(ana.esperar<ListaDeInvitaciones>());
  CHECK(entra(servidor, "Beto", por_codigo(una.codigo)));
  for (int vuelta = 0; vuelta < 25; ++vuelta) {
    CAPTURE(vuelta);
    const auto usada = rechazo(servidor, "Carla", por_codigo(vuelta % 2 == 0 ? una.codigo : anulada.codigo));
    CHECK(usada.motivo == MotivoPresentacion::invitacion_gastada);
    CHECK(usada.espera == 0);
  }
  CHECK(entra(servidor, "Dani", por_codigo(buena.codigo)));
}

TEST_CASE("Invitaciones: pasado el tope de códigos equivocados por minuto se rechaza todo código, pero no el enlace") {
  Archivo archivo(L"tope");
  auto opciones = opciones_con(archivo.ruta());
  opciones.espera_tras_fallo = std::chrono::milliseconds(0);
  {
    ServidorDePrueba servidor(opciones);
    Manual ana(servidor);
    REQUIRE(ana.presentarse("Ana", opciones.codigo_dueno));
    const auto una = crear(ana);
    for (int numero = 0; numero < 20; ++numero) {
      CAPTURE(numero);
      CHECK(motivo(servidor, "Beto", por_codigo(codigo_de(numero))) == MotivoPresentacion::invitacion_invalida);
    }
    const auto tope = rechazo(servidor, "Beto", por_codigo(una.codigo));
    CHECK(tope.motivo == MotivoPresentacion::esperar);
    CHECK(tope.espera >= 1);
    CHECK(motivo(servidor, "Beto", por_codigo(codigo_de(30))) == MotivoPresentacion::esperar);
    CHECK(entra(servidor, "Carla", por_enlace(una.secreto)));
  }
  CHECK(contar(archivo, "SELECT COUNT(*) FROM seguridad WHERE tipo = 17") == 1);
}
