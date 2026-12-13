#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "client/lista_de_directorios.h"
#include "client/probar_desde_internet.h"
#include "client/ui/piezas.h"
#include "client/ui/invitar.h"
#include "common/carpeta_de_archivos.h"
#include "common/cifrado/secreto.h"
#include "common/niveles.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/pedidos.h"
#include "common/textos.h"
#include "server/firewall.h"

namespace ventrik::cliente {
struct MiServidorEnDisco;
}

namespace ventrik::ui {
enum class Paso : std::uint8_t { nombre, conexion, capacidad, seguridad, chat, pantallas, revisar, invitar };
constexpr std::size_t kPasos = 8;
constexpr std::size_t kFilasDelRegistro = 100;

struct AdminDelServidor {
  std::string nombre;
  std::string identidad;
};

struct EntradaDelRegistro {
  std::string cuando;
  std::string que;
};

enum class PideContrasena : std::uint8_t { ninguna, arranque, exportar, importar, cambiar_clave };

struct DialogoDeServidor {
  PideContrasena cual = PideContrasena::ninguna;
  bool abrir = false;
  bool con_arranque = false;
  bool andando = false;
  std::string error;
  Campo contrasena{};
  Campo repetir{};
  Campo arranque{};
};

struct Contrasenas {
  PideContrasena cual = PideContrasena::ninguna;
  cifrado::Secreto contrasena;
  cifrado::Secreto arranque;
};

struct RedDelPaso {
  protocolo::ConfigDeRed config;
  Campo puerto{};
  std::vector<red::Placa> placas;
  servidor::EstadoDelFirewall firewall = servidor::EstadoDelFirewall::no_se_sabe;
  servidor::TipoDeRed tipo = servidor::TipoDeRed::no_se_sabe;
  bool sin_upnp = false;
  bool puerto_ocupado = false;
  bool probando = false;
  std::optional<cliente::PruebaDesdeInternet> prueba;
  bool hay_directorio = false;
  bool por_directorio = false;
};

struct ListaDelPaso {
  protocolo::ConfigDeLista config;
  std::array<char, 421> descripcion{};
  std::array<Campo, 3> etiquetas{};
  Campo ciudad{};
  std::array<char, 901> reglas{};
  Campo enlace{};
  std::vector<std::string> paises;
  std::vector<std::string> codigos;
  std::vector<protocolo::EstadoEnDirectorio> estados;
  std::optional<protocolo::RelayConocido> por_agregar;
  std::string problema;
  std::string error;
};

struct CambioDeRed {
  bool cambio = false;
  bool probar = false;
};

struct PantallaHostear {
  Idioma idioma{};
  bool configurando = false;
  bool en_esta_pc = true;
  bool existe = false;
  bool con_contrasena = false;
  bool xp = false;
  bool limitado = false;
  Paso paso = Paso::nombre;
  Paso dibujado = Paso::invitar;
  Campo nombre{};
  Campo contrasena{};
  Campo arranque{};
  Campo repetir{};
  Seguridad seguridad;
  bool ver_opciones = false;
  std::string huella;
  bool huella_copiada = false;
  bool exportada = false;
  std::string aviso;
  bool aviso_es_error = false;
  std::string error;
  std::vector<AdminDelServidor> admins;
  std::vector<EntradaDelRegistro> registro;
  bool ocupado = false;
  bool cargando = false;
  DialogoDeServidor dialogo;
  protocolo::ConfigDeArchivos archivos;
  bool cargando_archivos = false;
  std::string carpeta;
  RevisionDeCarpeta revision;
  std::optional<protocolo::EstadoAntivirus> antivirus;
  std::uint64_t fecha_base_ms = 0;
  std::string version_antivirus;
  bool clamav_viejo = false;
  bool solo_con_invitacion = false;
  RedDelPaso red;
  ListaDelPaso lista;
  PantallaInvitar invitar;
};

struct Creacion {
  std::string nombre;
  cifrado::Secreto contrasena;
  cifrado::Secreto arranque;
  Seguridad seguridad;
  protocolo::ConfigDeArchivos archivos;
  std::string carpeta_archivos;
  bool solo_con_invitacion = false;
  protocolo::ConfigDeRed red;
  protocolo::ConfigDeLista lista;
};

struct PedidoHostear {
  bool cerrar = false;
  std::optional<Creacion> crear;
  std::optional<std::string> nombre;
  std::optional<cifrado::Secreto> contrasena;
  std::optional<Seguridad> seguridad;
  bool exportar = false;
  bool importar = false;
  bool cambiar_clave = false;
  std::optional<std::size_t> sacar_admin;
  std::optional<Contrasenas> contrasenas;
  std::optional<protocolo::ConfigDeArchivos> archivos;
  bool elegir_carpeta = false;
  bool probar = false;
  bool pedir_ip = false;
  std::optional<protocolo::ConfigDeRed> red;
  std::optional<protocolo::ConfigDeLista> lista;
  PedidoInvitar invitar;
};

PantallaHostear asistente(Idioma idioma);
PantallaHostear configuracion(Idioma idioma, std::string_view nombre, bool en_esta_pc);
void borrar_contrasenas(PantallaHostear& pantalla);
void borrar_contrasenas(DialogoDeServidor& dialogo);
void pedir_contrasenas(DialogoDeServidor& dialogo, PideContrasena cual, bool con_arranque, bool andando = false);
inline bool upnp_en_la_prueba(const protocolo::ConfigDeRed& config, bool sin_upnp) { return config.upnp && !config.usar_relay && !sin_upnp; }
inline std::optional<cliente::PedidoDePrueba> pedido_de_prueba(const RedDelPaso& paso, const cliente::Guardados& guardados,
                                                               const std::optional<protocolo::RelayConocido>& oficial,
                                                               std::uint16_t puerto) {
  const auto destino = cliente::destino_de_prueba(paso.config.relays, guardados, oficial);
  if (!destino.destino || (destino.por_directorio && puerto == 0)) return std::nullopt;
  cliente::PedidoDePrueba pedido;
  pedido.relay = *destino.destino;
  pedido.por_directorio = destino.por_directorio;
  pedido.puerto = puerto;
  pedido.upnp = !destino.por_directorio && upnp_en_la_prueba(paso.config, paso.sin_upnp);
  pedido.publicas = paso.config.abrir_en_redes_publicas;
  return pedido;
}
std::optional<Contrasenas> dibujar_dialogo(Idioma idioma, DialogoDeServidor& dialogo);
PedidoHostear dibujar_hostear(PantallaHostear& pantalla);
std::string resumen_de_archivos(Idioma idioma, const Seguridad& seguridad, const protocolo::ConfigDeArchivos& archivos,
                                bool largo);
std::string pregunta_al_salir(Idioma idioma, const std::vector<cliente::MiServidorEnDisco>& andando);

void poner_red(RedDelPaso& red, const protocolo::ConfigDeRed& config);
std::string ip_local(const RedDelPaso& red);
std::string resumen_de_red(Idioma idioma, const RedDelPaso& red, bool largo);
float dibujar_puerto_y_placa(Idioma idioma, RedDelPaso& red, bool configurando, CambioDeRed& cambio, float x, float y,
                             float ancho);
float dibujar_desde_internet(Idioma idioma, RedDelPaso& red, CambioDeRed& cambio,
                             std::optional<std::pair<ImVec2, ImVec2>>& caja, float x, float y, float ancho);
void poner_lista(ListaDelPaso& lista, const protocolo::ConfigDeLista& config);
std::optional<protocolo::ConfigDeLista> candidato_de_lista(const ListaDelPaso& lista);
std::optional<Clave> problema_de_agregar(const ListaDelPaso& lista, const protocolo::RelayConocido& nuevo);
std::optional<protocolo::RelayConocido> directorio_de_enlace(std::string_view texto);
std::string texto_de_estado(Idioma idioma, const protocolo::EstadoEnDirectorio& estado);
float dibujar_lista_publica(Idioma idioma, ListaDelPaso& lista, bool& cambio, float x, float y, float ancho);
float dibujar_filas_de_directorios(Idioma idioma, ListaDelPaso& lista, bool relay_en_uso, bool configurando,
                                   bool& cambio, float x, float y, float ancho);
float dibujar_directorios_de_lista(Idioma idioma, ListaDelPaso& lista, bool relay_en_uso, bool configurando,
                                   bool& cambio, float x, float y, float ancho);

}
