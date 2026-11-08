#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "common/cifrado/secreto.h"

namespace ventrik::antivirus {
struct CerrarManija {
  void operator()(void* manija) const;
};

using Manija = std::unique_ptr<void, CerrarManija>;

struct PedidoDeCaja {
  std::wstring programa;
  std::vector<std::wstring> argumentos;
  std::wstring carpeta_de_trabajo;
  std::wstring carpeta_escribible;
  std::uint64_t techo_de_memoria = 0;
  std::chrono::milliseconds tiempo_maximo{60000};
  bool prioridad_baja = true;
  bool con_internet = false;
  cifrado::Secreto entrada;
  std::size_t maximo_salida = 4 * 1024 * 1024;
  std::size_t maximo_errores = 64 * 1024;
  std::function<bool()> seguir;
};

enum class FinDeCaja : std::uint8_t {
  termino,
  tiempo,
  memoria,
  se_cayo,
  sin_caja,
  no_arranco,
  salida_demasiado_larga,
  cancelado
};

struct ResultadoDeCaja {
  FinDeCaja fin = FinDeCaja::no_arranco;
  std::uint32_t codigo = 0;
  std::string salida;
  std::string errores;
};

std::wstring argumento_con_comillas(const std::wstring& argumento);

ResultadoDeCaja correr_en_caja(const PedidoDeCaja& pedido, const std::atomic<bool>* cancelar = nullptr);

bool se_puede_armar_la_caja();

bool como_la_caja(const std::function<bool()>& hacer);

std::wstring nombre_al_azar(const std::wstring& prefijo);

std::mutex& candado_para_crear_procesos();

class CandadoDeProcesos {
 public:
  CandadoDeProcesos();
  ~CandadoDeProcesos();
  CandadoDeProcesos(const CandadoDeProcesos&) = delete;
  CandadoDeProcesos& operator=(const CandadoDeProcesos&) = delete;

 private:
  int prioridad_ = 0;
  bool cambiada_ = false;
  std::unique_lock<std::mutex> candado_;
};

unsigned long bandera_de_solo_escritura(unsigned long version_mayor);

bool restringe_solo_la_escritura(void* token);

bool permitir_lectura_a_los_paquetes(const std::wstring& carpeta);

}
