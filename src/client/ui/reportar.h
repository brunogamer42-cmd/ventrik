#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "client/cierre.h"
#include "client/envio_de_reportes.h"
#include "client/reportes.h"
#include "client/reportes_guardados.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_reportes.h"
#include "common/textos.h"

namespace ventrik::ui {

enum class VistaDeReportar : std::uint8_t { nuevo, mios };

struct PantallaReportar {
  Idioma idioma;
  VistaDeReportar vista = VistaDeReportar::nuevo;
  protocolo::TipoDeReporte tipo = protocolo::TipoDeReporte::algo_anda_mal;
  std::array<char, cliente::kMaximoQuePaso + 1> que_paso{};
  std::array<char, cliente::kMaximoHaciendo + 1> haciendo{};
  cliente::Frecuencia frecuencia = cliente::Frecuencia::a_veces;
  bool datos = true;
  bool despues_de_un_cierre = false;
  std::array<char, protocolo::kMaximoBytesContacto + 1> contacto{};
  bool ver_previa = false;
  std::string previa;
  std::string aviso;
  std::vector<cliente::ReporteGuardado> mios;
  bool consultando = false;
  bool sin_respuesta = false;
};

struct PedidoReportar {
  bool cerrar = false;
  bool enviar = false;
  bool copiar = false;
  bool ver_previa = false;
  bool cambio = false;
  bool mios = false;
  bool volver_a_nuevo = false;
};

PedidoReportar dibujar_reportar(PantallaReportar& pantalla);
PedidoReportar dibujar_mios(PantallaReportar& pantalla);
cliente::FormularioDeReporte formulario_de(const PantallaReportar& pantalla);

class Reportar {
 public:
  Reportar(std::wstring carpeta, std::function<void()> avisar);
  ~Reportar();
  Reportar(const Reportar&) = delete;
  Reportar& operator=(const Reportar&) = delete;

  bool abierta() const { return abierta_; }
  bool ofrecer() const { return ofrecer_; }
  void abrir(Idioma idioma, bool por_el_cierre, std::vector<std::string> privadas);
  void olvidar_el_cierre() { ofrecer_ = false; }
  void dibujar();
  bool atender(const std::vector<protocolo::RelayConocido>& directorios);
  void cerrar_bien() { marca_.cerrar_bien(); }
  void parar() { buzon_.parar(); }
  const PantallaReportar& pantalla() const { return pantalla_; }

 private:
  void enviar();
  void armar_previa();

  std::wstring carpeta_;
  cliente::MarcaDeCierre marca_;
  cliente::BuzonEnCurso buzon_;
  std::vector<cliente::ReporteGuardado> reportes_;
  cliente::PlanDeEnvios plan_;
  PantallaReportar pantalla_;
  std::optional<protocolo::DatosTecnicos> datos_;
  std::optional<std::size_t> enviando_;
  bool abierta_ = false;
  bool ofrecer_ = false;
  bool consultar_ = false;
};

}
