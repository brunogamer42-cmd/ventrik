#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <imgui.h>

#include "client/guardados.h"
#include "client/motor_de_archivos.h"
#include "client/puente_voz.h"
#include "client/sala.h"
#include "client/ui/piezas.h"
#include "client/ui/protegido.h"
#include "client/ui/qr.h"
#include "common/cifrado/secreto.h"
#include "common/texto.h"
#include "common/textos.h"

namespace ventrik::ui {
constexpr std::size_t kMuestrasDelGrafico = 12;
constexpr std::uint32_t kSegundosPorMuestra = 5;
constexpr std::size_t kTopeCaras = 2048;
constexpr std::size_t kTopeFechas = 512;
constexpr std::size_t kTopeAvisosDeSeguridad = 100;
constexpr std::size_t kTopeComprobados = 4096;

struct Muestra {
  std::uint32_t ping = 0;
  std::uint32_t perdidos = 0;
  std::uint32_t recibidos = 0;
};

struct Alturas {
  std::uint32_t canal = 0;
  float ancho = 0;
  bool al_final = false;
  std::vector<std::uint64_t> ids;
  std::vector<std::uint32_t> dias;
  std::vector<float> textos;
  std::vector<float> desde;
  std::vector<bool> nuevo_dia;
  std::vector<std::string> horas;
};

struct Cara {
  std::string iniciales;
  ImU32 color = 0;
};

struct TextoGuardado {
  std::size_t idioma = SIZE_MAX;
  std::uint64_t dato = UINT64_MAX;
  std::string nombre;
  std::string texto;
};

struct TextosGuardados {
  TextoGuardado conectados;
  TextoGuardado ping;
  TextoGuardado perdidos;
  TextoGuardado tecla;
  TextoGuardado subtitulo;
  TextoGuardado pista;
  TextoGuardado sin_voz;
  TextoGuardado volumen_microfono;
  TextoGuardado volumen_salida;
  TextoGuardado ping_corto;
  TextoGuardado volver;
  TextoGuardado silenciado;
  std::deque<TextoGuardado> etapas;
};

enum class Dialogo { ninguno, crear_texto, crear_voz, cambiar, borrar, admin, liberar, quitar_segundo_paso, segundo_paso };

struct DatosDiagnostico {
  bool voz_lista = false;
  std::uint32_t ping_voz = 0;
  double procesador = 0;
  std::uint64_t ram_bytes = 0;
  std::uint32_t colchon_ms = 0;
  std::uint32_t recortes = 0;
  std::uint32_t salida_ms = 0;
};

struct PantallaServidor {
  Idioma idioma{};
  ImTextureID logo{};
  std::string direccion;
  bool por_relay = false;
  std::string nombre_servidor;
  bool calidad_alta = true;
  bool hay_audio = true;
  std::uint8_t tecla = 0;
  bool eligiendo_tecla = false;
  bool por_voz = false;
  int sensibilidad = 0;
  bool ajustando = false;
  std::uint32_t ultima_voz = 0;
  std::uint8_t silencio = 0;
  bool microfono_antes = false;
  int volumen_microfono = 100;
  int volumen_salida = 100;
  bool transmitiendo = false;
  std::uint8_t susurrando = 0;
  std::array<std::string, protocolo::kLugaresDeSusurro> susurros;
  std::string te_susurra;
  cliente::Hablando hablando{};
  std::vector<cliente::PersonaGuardada> personas;
  std::uint32_t persona = 0;
  ImVec2 donde_persona{};
  cliente::AvisosDelServidor avisos;
  bool abrir_avisos = false;
  int nivel = 0;
  std::deque<Muestra> grafico;
  Campo buscar{};
  std::vector<char> mensaje = std::vector<char>(kMaximoBytesChat + 1);
  std::set<std::uint32_t> plegados;
  bool enfocar_mensaje = false;
  Alturas alturas;
  DatosDiagnostico diagnostico;
  Dialogo dialogo = Dialogo::ninguno;
  bool abrir_dialogo = false;
  std::uint32_t id_dialogo = 0;
  Campo nombre_dialogo{};
  int marca_dialogo = 0;
  std::string error_dialogo;
  bool enfocar_dialogo = false;
  Qr qr;
  cifrado::Secreto letras_segundo_paso;
  std::vector<std::string> seguridad;
  TextosGuardados textos;
  std::map<std::string, Cara, std::less<>> caras;
  std::map<std::uint32_t, std::string> fechas;
  std::uint64_t minuto = UINT64_MAX;
  std::uint32_t hoy = 0;
  std::uint32_t ayer = 0;
  std::vector<cliente::VistaDeArchivo> archivos;
  std::vector<cliente::VistaDeArchivo> recordados;
  std::set<protocolo::IdArchivo> comprobados;
  std::uint64_t tamano_maximo = 0;
  std::wstring por_abrir;
  bool por_abrir_sin_marca = false;
  bool por_abrir_sin_huella = false;
  bool por_abrir_cambio = false;
  DialogoProtegido protegido;
};

enum class Boton : std::uint8_t { ninguno, descargar, cancelar, mostrar, quitar };

struct Tarjeta {
  std::string detalle;
  ImU32 color = color::apagado;
  std::optional<float> avance;
  Boton boton = Boton::ninguno;
  std::wstring ruta;
  bool sin_marca = false;
  bool sin_huella = false;
};

struct PedidoServidor {
  bool desconectar = false;
  bool elegir_tecla = false;
  std::optional<bool> por_voz;
  std::optional<int> sensibilidad;
  std::optional<std::uint8_t> silencio;
  std::optional<int> volumen_microfono;
  std::optional<int> volumen_salida;
  std::optional<cliente::PersonaGuardada> persona;
  std::optional<cliente::AvisosDelServidor> avisos;
  std::vector<std::uint32_t> leidos;
  bool guardar = false;
  bool ajustes = false;
  bool configurar = false;
  bool invitar = false;
  std::vector<cliente::Orden> ordenes;
  bool elegir_archivo = false;
  std::optional<std::pair<protocolo::Adjunto, std::uint32_t>> bajar;
  std::optional<std::uint32_t> cancelar;
  std::optional<std::wstring> mostrar;
  std::optional<std::wstring> abrir;
  bool abrir_sin_huella = false;
  std::vector<protocolo::Adjunto> comprobar;
};

std::string nombre_tecla(Idioma idioma, std::uint8_t tecla);
std::string lista_de_nombres(Idioma idioma, const std::vector<std::string>& nombres);
std::string a_quien(Idioma idioma, const cliente::Susurro& susurro);
PedidoServidor dibujar_servidor(PantallaServidor& pantalla, cliente::Sala& sala);
Tarjeta tarjeta_de(Idioma idioma, const protocolo::Adjunto* adjunto, const cliente::VistaDeArchivo* vista);
std::string cortar_al_medio(std::string_view texto, float ancho, Letra letra, float tamano);
void mostrar_segundo_paso(PantallaServidor& pantalla, std::string_view cuenta, gsl::span<const std::uint8_t> secreto);
void olvidar_segundo_paso(PantallaServidor& pantalla);
void soltar_lejanos(PantallaServidor& pantalla);

}
