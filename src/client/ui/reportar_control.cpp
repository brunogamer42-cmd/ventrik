#include "client/ui/reportar.h"
#include <chrono>
#include <utility>
#include <imgui.h>
#include "client/cierre.h"
#include "client/registro_del_programa.h"
#include "common/textos.h"

namespace ventrik::ui {

namespace {

void avisar(PantallaReportar& p, Clave c) {
  p.aviso = std::string(texto(p.idioma, c));
}

}

Reportar::Reportar(std::wstring carpeta, std::function<void()> avisar)
    : carpeta_(std::move(carpeta))
    , marca_(carpeta_)
    , buzon_(std::move(avisar))
    , reportes_(cliente::cargar_reportes(carpeta_))
    , plan_{} {
  plan_.proximo = std::chrono::steady_clock::now() + cliente::kPrimerEnvio;
  cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::arranco);
  const auto& anterior = marca_.anterior();
  const auto* ant = anterior ? &anterior.value() : nullptr;
  if (ant && ant->como != cliente::ComoSeCerro::bien) {
    cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::cierre_anterior,
      static_cast<std::uint32_t>(ant->como), ant->codigo);
  }
  ofrecer_ = ant && ant->como != cliente::ComoSeCerro::bien;
}

Reportar::~Reportar() {
  buzon_.parar();
}

void Reportar::abrir(Idioma idioma, bool por_el_cierre, std::vector<std::string> privadas) {
  abierta_ = true;
  ofrecer_ = false;
  pantalla_.idioma = idioma;
  pantalla_.vista = VistaDeReportar::nuevo;
  pantalla_.ver_previa = false;
  pantalla_.previa.clear();
  pantalla_.aviso.clear();
  if (por_el_cierre) {
    pantalla_.tipo = protocolo::TipoDeReporte::algo_anda_mal;
    pantalla_.despues_de_un_cierre = true;
  }
  const std::vector<cliente::EventoAnotado> ninguno;
  const auto& anterior = marca_.anterior();
  const auto& anteriores = anterior ? anterior->eventos : ninguno;
  datos_ = cliente::datos_tecnicos(cliente::registro_para_reporte(anteriores,
    cliente::registro_del_programa().copia(), idioma, privadas));
}

void Reportar::dibujar() {
  PedidoReportar pedido;
  if (pantalla_.vista == VistaDeReportar::nuevo) {
    pedido = dibujar_reportar(pantalla_);
  } else {
    pedido = dibujar_mios(pantalla_);
  }

  if (pedido.ver_previa) {
    pantalla_.ver_previa = !pantalla_.ver_previa;
    if (pantalla_.ver_previa) {
      armar_previa();
    } else {
      pantalla_.previa.clear();
    }
  }

  if (pedido.copiar) {
    if (datos_) {
      const auto f = formulario_de(pantalla_);
      if (const auto rep = cliente::armar_reporte(f, *datos_, pantalla_.idioma, cliente::Secreto{})) {
        ImGui::SetClipboardText(cliente::texto_para_github(*rep, pantalla_.idioma).c_str());
        avisar(pantalla_, Clave::reportar_aviso_copiado);
      } else {
        avisar(pantalla_, Clave::reportar_aviso_vacio);
      }
    } else {
      avisar(pantalla_, Clave::reportar_aviso_vacio);
    }
  }

  if (pedido.enviar) {
    enviar();
  }

  if (pedido.mios) {
    pantalla_.vista = VistaDeReportar::mios;
    pantalla_.mios = reportes_;
    consultar_ = true;
    pantalla_.consultando = true;
    pantalla_.sin_respuesta = false;
  }

  if (pedido.volver_a_nuevo) {
    pantalla_.vista = VistaDeReportar::nuevo;
  }

  if (pedido.cerrar) {
    abierta_ = false;
  }
}

void Reportar::armar_previa() {
  if (!datos_) {
    pantalla_.ver_previa = false;
    avisar(pantalla_, Clave::reportar_aviso_vacio);
    return;
  }
  const auto f = formulario_de(pantalla_);
  if (const auto rep = cliente::armar_reporte(f, *datos_, pantalla_.idioma, cliente::Secreto{})) {
    pantalla_.previa = cliente::vista_previa(*rep, pantalla_.idioma);
  } else {
    pantalla_.ver_previa = false;
    avisar(pantalla_, Clave::reportar_aviso_vacio);
  }
}

}
