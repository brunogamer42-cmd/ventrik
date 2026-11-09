# Pedido: declarar el módulo de archivos ya bajados (bajados.h)

Archivo nuevo: `src/client/bajados.h`. Las funciones se definen en otra corrida, en `src/client/bajados.cpp`. En el contexto están `guardados.h` y `motor_de_archivos.h`, que ya tienen `BajadaRecordada`, `bajada_de`, `recordar_bajada`, `olvidar_bajada`, `VistaDeArchivo::huella`, `VistaDeArchivo::sin_huella`, `Fase::comprobando` y `Falla::cambio_en_la_carpeta` / `no_esta_en_la_carpeta`.

## Por qué

Ventrik recuerda los archivos que bajó (en `programa.dat`). Al volver a entrar a un servidor, antes de mostrar un archivo como "descargado" y antes de abrirlo, calcula la huella SHA-256 del archivo de la carpeta y la compara con la del servidor. Si no se puede leer el archivo (otro programa lo tiene trabado), se guía por nombre y tamaño y avisa. Esa cuenta se hace en un hilo aparte, de baja prioridad, que vive solo mientras tiene trabajo.

## Contenido exacto

Devolvé exactamente esto (mismo orden, mismos nombres):

```cpp
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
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
  bool corriendo_ = false;
  std::atomic<bool> seguir_{true};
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

  std::vector<VistaDeArchivo> vistas_;
  std::vector<std::uint32_t> anotadas_;
  Comprobador comprobador_;
};

}
```

## Qué no hacer

- Nada más que eso: sin funciones definidas (salvo las dos de una línea que ya están), sin comentarios, sin tabulaciones.

## Prueba

`tests/prueba_bajados_tipos.cpp`: arma un `PedidoDeComprobacion`, un `ResultadoDeComprobacion` y un `CambiosDeRecordados` y mira sus valores de fábrica (no llama a ninguna función).
