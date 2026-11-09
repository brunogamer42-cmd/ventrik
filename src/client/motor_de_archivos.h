#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "client/guardados.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"
#include "common/protocol/marcos.h"
#include "common/protocol/transferencias.h"
#include "common/velocidad.h"

namespace ventrik::cliente {
constexpr std::size_t kMaximoTransferencias = 64;
constexpr std::size_t kMaximoTerminadas = 64;
constexpr std::size_t kMaximoCancelados = 16;
constexpr std::size_t kSubidasALaVez = 1;
constexpr std::size_t kBajadasALaVez = 2;
constexpr std::uint64_t kLibreMinimo = 1ull << 30;
constexpr std::size_t kBytesDeLectura = 1 << 20;
constexpr std::uint64_t kMirarElDiscoCada = 1ull << 20;
constexpr std::size_t kSalidaMaxima = 2 * (protocolo::kBytesPedazo + 64);

enum class Fase : std::uint8_t { en_cola, preparando, contrasena, pasando, analizando, lista, fallo, comprobando };

enum class Falla : std::uint8_t {
  ninguna,
  rechazada,
  servidor_miente,
  huella_distinta,
  sin_espacio,
  disco,
  nombre_invalido,
  windows_lo_bloqueo,
  cambio_en_la_carpeta,
  no_esta_en_la_carpeta
};

struct VistaDeArchivo {
  std::uint32_t id = 0;
  bool subida = false;
  std::uint32_t canal = 0;
  std::optional<protocolo::IdArchivo> archivo;
  std::string nombre;
  std::uint64_t tamano = 0;
  std::uint64_t hecho = 0;
  Fase fase = Fase::en_cola;
  Falla falla = Falla::ninguna;
  protocolo::MotivoNegado motivo = protocolo::MotivoNegado::sin_permiso;
  std::uint8_t estado = 0;
  std::wstring ruta;
  bool sin_marca = false;
  protocolo::HuellaArchivo huella{};
  bool sin_huella = false;
};

struct PedidoDeSubida {
  std::wstring ruta;
  std::uint32_t canal = 0;
  std::string nombre;
  bool pide_contrasena = false;
  std::optional<protocolo::NumeroDeSubida> retomar;
  std::optional<protocolo::HuellaArchivo> huella;
  bool preguntar = false;
};

struct PedidoDeBajada {
  protocolo::Adjunto adjunto;
  std::uint32_t canal = 0;
  std::wstring ruta;
};

struct OpcionesMotor {
  std::wstring carpeta;
  std::uint64_t tamano_maximo = protocolo::kMaximoTamanoArchivo;
  std::function<std::uint64_t(const std::wstring&)> espacio_libre;
  std::function<bool(const std::wstring&)> marcar;
};

enum class Paso : std::uint8_t { preparar, contrasena, por_pedir, pidio, pasando, esperando_fin, hecho };

enum class PasoDeSuma : std::uint8_t { listo, falta, cortado };

struct Transferencia {
  std::uint32_t id = 0;
  bool subida = false;
  std::optional<protocolo::BaseDeVirus> base;
  std::uint32_t version_de_base = 0;
  std::uint32_t canal = 0;
  std::string nombre;
  std::uint64_t tamano = 0;
  protocolo::HuellaArchivo huella{};
  std::optional<protocolo::HuellaArchivo> huella_vieja;
  std::optional<protocolo::IdArchivo> archivo;
  std::optional<protocolo::NumeroDeSubida> numero;
  bool con_contrasena = false;
  std::wstring ruta;
  antivirus::Manija manija;
  SumaSha256 suma;
  std::vector<std::uint8_t> en_memoria;
  Paso paso = Paso::preparar;
  Fase fase = Fase::en_cola;
  Falla falla = Falla::ninguna;
  protocolo::MotivoNegado motivo = protocolo::MotivoNegado::sin_permiso;
  std::uint8_t estado = 0;
  std::uint32_t pedido = 0;
  std::uint64_t hecho = 0;
  std::uint64_t enviado = 0;
  std::uint64_t confirmado = 0;
  std::uint64_t proximo_control = 0;
  bool reintentada = false;
  bool sin_marca = false;
};

class MotorDeArchivos {
 public:
  explicit MotorDeArchivos(OpcionesMotor opciones);
  MotorDeArchivos(const MotorDeArchivos&) = delete;
  MotorDeArchivos& operator=(const MotorDeArchivos&) = delete;

  std::uint32_t subir(PedidoDeSubida pedido);
  std::uint32_t bajar(PedidoDeBajada pedido);
  std::uint32_t bajar_base(protocolo::BaseDeVirus cual, std::uint32_t version_que_tengo);
  void cancelar(std::uint32_t id);
  void con_contrasena(std::uint32_t id, antivirus::Manija trabado, std::uint64_t tamano);
  void decidir_contrasena(std::uint32_t id, bool pide);
  void cambiar(const OpcionesMotor& opciones);

  std::optional<std::uint32_t> por_preparar() const;
  void preparar(std::uint32_t id, const std::function<bool()>& seguir);

  void conectada(std::uint8_t pedazos_en_vuelo);
  void desconectada();
  bool recibir(const protocolo::Marco& marco);
  void producir(std::vector<std::uint8_t>& salida, velocidad::Cubo& bajada, velocidad::Cubo& subida);
  velocidad::Microsegundos espera(const velocidad::Cubo& bajada, const velocidad::Cubo& subida) const;
  void estado_del_servidor(const protocolo::EstadoDeArchivo& estado);

  bool necesita_conexion() const;
  bool hay_trabajo() const;
  std::uint64_t cambios() const { return cambios_; }
  std::uint64_t progreso() const { return progreso_; }
  std::uint32_t bajadas_listas() const { return bajadas_listas_; }
  std::vector<VistaDeArchivo> vistas() const;
  std::vector<TransferenciaGuardada> a_medias(const red::Direccion& servidor) const;
  const Transferencia* buscar(std::uint32_t id) const;
  std::vector<std::uint8_t> tomar_datos(std::uint32_t id);

 private:
  Transferencia* por_pedido(std::uint32_t pedido);
  Transferencia* nueva();
  std::size_t vivas() const;
  void preparar_subida(Transferencia& subida, const std::function<bool()>& seguir);
  void preparar_bajada(Transferencia& bajada, const std::function<bool()>& seguir);
  PasoDeSuma rehacer_huella(Transferencia& transferencia, std::uint64_t hasta, const std::function<bool()>& seguir);
  std::uint64_t espacio_libre() const;
  bool mentira(Transferencia* transferencia);
  bool fue_cancelado(std::uint32_t pedido) const;
  void cortar(Transferencia& transferencia);
  bool recibir_pedazo(protocolo::Pedazo& pedazo);
  void terminar_bajada(Transferencia& bajada);
  void fallar(Transferencia& transferencia, Falla falla);
  void soltar(Transferencia& transferencia, bool borrar_parte);
  void volver_a_pedir();
  void podar();
  void pedir(std::vector<std::uint8_t>& salida);
  void confirmar(std::vector<std::uint8_t>& salida, velocidad::Cubo& bajada);
  void mandar(std::vector<std::uint8_t>& salida, velocidad::Cubo& subida);

  OpcionesMotor opciones_;
  std::map<std::uint32_t, Transferencia> transferencias_;
  std::vector<std::uint8_t> lectura_;
  std::vector<std::uint8_t> lectura_de_huella_;
  std::uint64_t desde_lectura_ = 0;
  std::uint32_t leida_de_ = 0;
  std::uint32_t preparado_ = 0;
  std::uint32_t ultimo_id_ = 0;
  std::uint32_t ultimo_pedido_ = 0;
  std::uint8_t en_vuelo_ = 1;
  bool conectada_ = false;
  std::vector<std::uint32_t> por_cancelar_;
  std::vector<std::pair<std::uint32_t, std::uint64_t>> por_confirmar_;
  std::deque<std::uint32_t> cancelados_;
  std::uint64_t cambios_ = 0;
  std::uint64_t progreso_ = 0;
  std::uint32_t bajadas_listas_ = 0;
};

}
