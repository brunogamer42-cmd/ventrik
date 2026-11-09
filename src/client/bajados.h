#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "client/guardados.h"
#include "client/motor_de_archivos.h"
#include "common/protocol/pedidos.h"

namespace ventrik::cliente {
enum class Comprobado : std::uint8_t { coincide, distinto, no_esta, solo_nombre_y_tamano, cortado };

enum class AlAbrir : std::uint8_t { abrir, preguntar_sin_huella, avisar_cambio };

struct PedidoDeComprobacion {
  protocolo::IdArchivo archivo{};
  std::string nombre;
  std::uint64_t tamano = 0;
  protocolo::HuellaArchivo huella{};
  std::wstring ruta;
  std::wstring carpeta;
  bool para_abrir = false;
  bool sin_huella_aceptado = false;
};

struct ResultadoDeComprobacion {
  PedidoDeComprobacion pedido;
  Comprobado resultado = Comprobado::no_esta;
  std::wstring ruta;
  bool sin_marca = false;
};

struct CambiosDeRecordados {
  bool vistas = false;
  bool guardar = false;
  std::vector<ResultadoDeComprobacion> para_abrir;
};

Comprobado comprobar_archivo(const std::wstring& ruta, std::uint64_t tamano, const protocolo::HuellaArchivo& huella,
                             const std::function<bool()>& seguir);
std::vector<std::wstring> rutas_posibles(const std::wstring& carpeta, std::string_view nombre);
bool tiene_marca_de_internet(const std::wstring& ruta);
ResultadoDeComprobacion comprobar(const PedidoDeComprobacion& pedido, const std::function<bool()>& seguir);
AlAbrir al_abrir(const ResultadoDeComprobacion& resultado);

class Comprobador {
 public:
  explicit Comprobador(std::function<void()> al_terminar);
  ~Comprobador();
  Comprobador(const Comprobador&) = delete;
  Comprobador& operator=(const Comprobador&) = delete;

  void pedir(PedidoDeComprobacion pedido);
  std::vector<ResultadoDeComprobacion> tomar();
  bool ocupado() const;

 private:
  void correr();

  std::function<void()> al_terminar_;
  mutable std::mutex candado_;
  std::deque<PedidoDeComprobacion> pendientes_;
  std::vector<ResultadoDeComprobacion> listos_;
  std::optional<PedidoDeComprobacion> en_curso_;
  bool corriendo_ = false;
  std::atomic<bool> seguir_{true};
  std::atomic<bool> para_abrir_esperando_{false};
  std::thread hilo_;
};

class Recordados {
 public:
  explicit Recordados(std::function<void()> al_terminar);

  bool comprobar(const protocolo::Adjunto& adjunto, const Guardados& guardados, const ServidorGuardado& servidor,
                 const std::wstring& carpeta);
  bool abrir(const std::wstring& ruta, bool sin_huella_aceptado, const std::vector<VistaDeArchivo>& del_motor);
  CambiosDeRecordados anotar(const std::vector<VistaDeArchivo>& del_motor, Guardados& guardados,
                             const ServidorGuardado& servidor);
  CambiosDeRecordados tomar(Guardados& guardados, const ServidorGuardado& servidor);
  const std::vector<VistaDeArchivo>& vistas() const { return vistas_; }
  bool ocupado() const { return comprobador_.ocupado(); }

 private:
  void poner(VistaDeArchivo vista);
  std::vector<protocolo::IdArchivo> pisadas_por(const VistaDeArchivo& vista);

  std::vector<VistaDeArchivo> vistas_;
  std::vector<std::uint32_t> anotadas_;
  bool guardar_pendiente_ = false;
  Comprobador comprobador_;
};

}
