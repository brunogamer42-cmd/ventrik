#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <windows.h>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/hostear.h"
#include "server/firewall.h"

namespace ventrik::cliente {
constexpr std::size_t kMaximoMisServidores = 32;

struct MiServidorEnDisco {
  std::wstring carpeta;
  std::string nombre;
  std::uint16_t puerto = 0;
  std::optional<cifrado::Huella::Bytes> huella;
  bool exportada = false;
};

class ProcesoDelServidor {
 public:
  static std::optional<ProcesoDelServidor> lanzar(const std::wstring& exe, const std::vector<std::wstring>& argumentos,
                                                  gsl::span<const std::uint8_t> entrada,
                                                  const std::wstring& carpeta = {});
  static std::optional<ProcesoDelServidor> lanzar_con_salida(const std::wstring& exe,
                                                             const std::vector<std::wstring>& argumentos,
                                                             gsl::span<const std::uint8_t> entrada);
  std::optional<protocolo::SalidaServidor> salida() const;
  std::optional<protocolo::SalidaServidor> esperar(std::chrono::milliseconds plazo) const;
  std::optional<std::uint8_t> leer_byte() const;
  bool hay_byte() const;
  void terminar() const;

 private:
  using Manija = std::unique_ptr<std::remove_pointer_t<HANDLE>, decltype(&CloseHandle)>;

  explicit ProcesoDelServidor(HANDLE proceso) : proceso_(proceso, &CloseHandle) {}
  ProcesoDelServidor(HANDLE proceso, HANDLE salida) : proceso_(proceso, &CloseHandle), salida_(salida, &CloseHandle) {}
  static std::optional<ProcesoDelServidor> abrir(const std::wstring& exe, const std::vector<std::wstring>& argumentos,
                                                 gsl::span<const std::uint8_t> entrada, const std::wstring& carpeta,
                                                 bool leer_salida);

  Manija proceso_;
  Manija salida_{nullptr, &CloseHandle};
};

std::wstring exe_del_servidor();
std::wstring carpeta_de_mis_servidores(const std::wstring& carpeta_del_programa, bool propia);
std::vector<MiServidorEnDisco> leer_mis_servidores(const std::wstring& raiz);
std::string nombre_del_dueno(const std::string& guardado, std::string_view generico);
std::wstring carpeta_nueva(const std::wstring& raiz, std::string_view nombre);
void borrar_carpeta_vacia(const std::wstring& carpeta);
bool esta_andando(const std::wstring& carpeta);
bool detener_servidor(const std::wstring& carpeta);
bool pide_arranque(const std::wstring& carpeta);
servidor::EstadoDelFirewall firewall_del_servidor(std::uint16_t puerto, bool publicas);
std::optional<ProcesoDelServidor> pedir_firewall(std::uint16_t puerto, bool publicas);
bool puerto_libre(std::uint16_t puerto);

struct AntivirusParaHostear {
  protocolo::EstadoAntivirus estado = protocolo::EstadoAntivirus::falta;
  std::uint64_t fecha_base_ms = 0;
};

AntivirusParaHostear antivirus_para_hostear();

struct DecisionAlSalir {
  std::vector<std::wstring> detener;
  bool salir = true;
};

DecisionAlSalir decidir_al_salir(const std::vector<MiServidorEnDisco>& andando, int respuesta);
bool salir_con_mis_servidores(const std::wstring& raiz,
                              const std::function<int(const std::vector<MiServidorEnDisco>&)>& preguntar);

}
