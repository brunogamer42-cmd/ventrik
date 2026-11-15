#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "client/comprimidos.h"
#include "client/conexion.h"
#include "client/motor_de_archivos.h"
#include "common/antivirus/antivirus.h"
#include "common/cifrado/huella.h"
#include "common/cifrado/secreto.h"
#include "common/red/red.h"
#include "common/tipos_de_archivo.h"

namespace ventrik::cliente {
constexpr std::chrono::milliseconds kPublicarProgresoCada{250};
constexpr std::chrono::milliseconds kEsperaDelPase{10000};
constexpr std::chrono::minutes kTiempoParaLaBase{30};
constexpr std::uint64_t kBytesCabeceraArchivo = 4096;

struct OpcionesHilo {
  red::Direccion destino;
  cifrado::Huella huella{cifrado::Huella::Bytes{}};
  std::optional<protocolo::Camino> relay;
  OpcionesMotor motor;
  std::uint32_t bajada_por_segundo = 0;
  std::uint32_t subida_por_segundo = 0;
  std::chrono::milliseconds espera_minima{5000};
  std::chrono::milliseconds espera_maxima{30000};
  std::chrono::milliseconds tiempo_para_conectar{5000};
  std::chrono::milliseconds tiempo_para_saludar{10000};
  std::function<void()> al_haber_novedades;
  std::function<bool()> en_la_voz;
  antivirus::Opciones antivirus;
  OpcionesDeComprimido comprimidos;
  bool freshclam = true;
};

struct PideContrasena {
  std::uint32_t id = 0;
  std::string nombre;
  std::uint64_t tamano = 0;
  std::uint32_t canal = 0;
  bool rechaza = false;
  bool falta_base = false;
};

struct EtapaDeRevision {
  std::uint32_t id = 0;
  Etapa etapa = Etapa::abriendo;
};

struct FinDeRevision {
  std::uint32_t id = 0;
  Motivo motivo = Motivo::no_se_pudo;
};

struct NovedadesDeArchivos {
  bool pedir_pase = false;
  std::optional<std::vector<VistaDeArchivo>> vistas;
  std::vector<PideContrasena> pide_contrasena;
  std::vector<EtapaDeRevision> etapas;
  std::vector<FinDeRevision> fin_protegido;
  std::uint32_t bajadas_listas = 0;
  std::optional<std::vector<TransferenciaGuardada>> a_medias;
};

struct OrdenSubir {
  std::wstring ruta;
  std::uint32_t canal = 0;
};

struct OrdenBajar {
  protocolo::Adjunto adjunto;
  std::uint32_t canal = 0;
};

struct OrdenCancelar {
  std::uint32_t id = 0;
};

struct OrdenContrasena {
  std::uint32_t id = 0;
  cifrado::Secreto secreto;
};

using OrdenDeArchivos = std::variant<OrdenSubir, OrdenBajar, OrdenCancelar, OrdenContrasena, TransferenciaGuardada,
                                     protocolo::EstadoDeArchivo>;

struct BaseDelServidor {
  bool bien = false;
  std::array<std::optional<std::vector<std::uint8_t>>, 3> datos;
};

struct BajadaDeBase {
  std::array<std::uint32_t, 3> ids{};
  std::chrono::steady_clock::time_point hasta{};
};

class HiloDeArchivos {
 public:
  explicit HiloDeArchivos(OpcionesHilo opciones);
  ~HiloDeArchivos();
  HiloDeArchivos(const HiloDeArchivos&) = delete;
  HiloDeArchivos& operator=(const HiloDeArchivos&) = delete;

  void subir(std::wstring ruta, std::uint32_t canal);
  void bajar(const protocolo::Adjunto& adjunto, std::uint32_t canal);
  void retomar(const std::vector<TransferenciaGuardada>& a_medias);
  void cancelar(std::uint32_t id);
  void contrasena(std::uint32_t id, cifrado::Secreto secreto);
  void dejar_de_revisar(std::uint32_t id);
  void pase(const protocolo::Pase32& pase);
  void politica(const protocolo::PoliticaDeArchivos& politica);
  void estado_de_archivo(const protocolo::EstadoDeArchivo& estado);
  void ajustes(std::wstring carpeta, std::uint32_t bajada_por_segundo, std::uint32_t subida_por_segundo);
  NovedadesDeArchivos tomar();
  std::vector<TransferenciaGuardada> parar();
  bool corriendo() const;
  std::uint32_t despertares() const { return despertares_.load(std::memory_order_relaxed); }

 private:
  void ordenar(OrdenDeArchivos orden);
  void correr();
  bool aplicar_ordenes();
  void aplicar(OrdenDeArchivos& orden);
  void publicar(bool forzar);
  tipos::Contrasena contrasena_de(const std::wstring& ruta);
  void pedir_contrasena(std::uint32_t id);
  void lanzar_aparte();
  void recoger_aparte();
  void preguntar(std::uint32_t id, const std::wstring& ruta);
  void revisar(std::uint32_t id, const std::wstring& ruta, const cifrado::Secreto& secreto);
  bool conseguir_base();
  bool bajar_base_del_servidor();
  void empezar_bajada_de_base(const std::array<std::uint32_t, 3>& versiones);
  void seguir_bajada_de_base();
  void paso_de_red(std::chrono::milliseconds tope = std::chrono::milliseconds(60000));
  bool conectar(const protocolo::Pase32& pase);
  void cerrar_conexion(bool reintentar_mas_tarde);
  bool escribir_salida(bool& quiere_escribir);
  bool leer_entrada(bool& llego);
  void esperar(std::chrono::milliseconds tiempo, bool con_conexion, bool para_escribir);
  void avisar();

  OpcionesHilo opciones_;
  MotorDeArchivos motor_;
  red::Despertador despertador_;
  red::Despertador cancelar_;
  mutable std::mutex candado_;
  std::deque<OrdenDeArchivos> ordenes_;
  NovedadesDeArchivos novedades_;
  std::optional<protocolo::Pase32> pase_;
  std::optional<protocolo::PoliticaDeArchivos> politica_;
  OpcionesMotor motor_pedido_;
  std::optional<OpcionesMotor> motor_nuevo_;
  std::optional<std::pair<std::uint32_t, std::uint32_t>> velocidades_;
  bool terminar_ = false;
  bool corriendo_ = false;
  std::atomic<bool> seguir_{true};
  std::atomic<bool> cancelar_revision_{false};
  std::atomic<std::uint32_t> cortar_{0};
  std::unique_ptr<ConexionAbierta> conexion_;
  std::vector<std::uint8_t> salida_;
  velocidad::Cubo cubo_bajada_;
  velocidad::Cubo cubo_subida_;
  std::chrono::steady_clock::time_point reintentar_desde_{};
  std::chrono::steady_clock::time_point pase_pedido_{};
  bool pase_pendiente_ = false;
  std::chrono::steady_clock::time_point publicado_{};
  std::uint64_t cambios_publicados_ = UINT64_MAX;
  std::uint64_t progreso_publicado_ = UINT64_MAX;
  std::uint32_t listas_publicadas_ = 0;
  std::atomic<std::uint32_t> despertares_{0};
  std::condition_variable base_lista_;
  std::deque<std::pair<std::uint32_t, std::wstring>> por_preguntar_;
  std::deque<OrdenContrasena> por_revisar_;
  std::uint32_t revisando_ = 0;
  bool aparte_ocupado_ = false;
  std::vector<std::pair<std::uint32_t, bool>> preguntas_;
  std::optional<std::pair<std::uint32_t, Revisado>> revisado_;
  std::optional<std::array<std::uint32_t, 3>> base_pedida_;
  std::optional<BaseDelServidor> base_del_servidor_;
  std::optional<BajadaDeBase> bajada_de_base_;
  std::thread hilo_;
  std::thread aparte_;
};

}
